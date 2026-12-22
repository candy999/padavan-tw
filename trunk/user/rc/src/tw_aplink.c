/*
 * padavan-tw：AP 模式的無線中繼防迴圈
 *
 * 問題：AP 模式把有線（LAN＋WAN）全部放進 br0，無線中繼（ApCli）原本也一定放進 br0，而且 AP 模式不開 STP。
 *   先設過中繼、再切到 AP 模式並接上網路線時，有線和中繼常常是同一台上層路由器，
 *   廣播封包會一直繞（二層迴圈），裝置拿不到 IP、一直重連（2026-11-16 恩山 thread-8483322）。
 *
 * 做法：AP 模式下 ApCli 先不放進 br0，watchdog 約每 10 秒檢查一次：
 *   - 從有線埠送 3 個小廣播封包（EtherType 0x88B5，IEEE 保留給自訂用途），在 ApCli 上聽 0.7 秒。
 *     收得到 → 有線和中繼是同一個網路 → 不放進 br0（已經放了就拿掉）；
 *     連續 2 次收不到 → 是不同的網路，或根本沒接有線上層（無線橋接的正常用法）→ 放進 br0。
 *   - 2.4G 與 5G 都開中繼、連到同一台上層也會成環：5G 優先，2.4G 收到 5G 送的探測就不放。
 * 不用 STP：上層可能不轉送 BPDU（本韌體的 Wi-Fi 介面預設就擋，見 tw_wifibpdu.c），看不到迴圈。
 *
 * nvram tw_apcli_guard：0＝關閉（照原本，一律放進 br0）；其他或空白＝開啟（預設）
 * nvram tw_apcli_loop（暫存，給後台看）：bit0＝2.4G、bit1＝5G 因為會成環而沒放進 br0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <dirent.h>
#include <poll.h>
#include <time.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <net/if.h>
#include <arpa/inet.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <linux/filter.h>

#ifndef TW_APLINK_TEST
#include "rc.h"
#endif

#define TWA_ETHERTYPE	0x88B5
#define TWA_MAGIC	"TWLOOP1"	/* 含結尾 0 共 8 bytes */
#define TWA_FRAME_LEN	60
#define TWA_SENDS	3
#define TWA_GAP_MS	150
#define TWA_LISTEN_MS	700
#define TWA_CLEAN_NEED	2	/* 連續幾次收不到才放進 br0 */
#define TWA_MAX_TX	8

/* 探測封包 14 之後：magic[8]、id[8]、寄件介面編號 1 byte（0xff＝有線，其他＝ApCli 順位） */
#define TWA_OFF_ID	(14 + 8)
#define TWA_OFF_SRC	(14 + 16)
#define TWA_SRC_WIRED	0xff

static unsigned char twa_id[8];

static long
twa_now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static void
twa_init_id(void)
{
	FILE *fp = fopen("/dev/urandom", "r");

	if (!fp || fread(twa_id, 1, sizeof(twa_id), fp) != sizeof(twa_id)) {
		long v = twa_now_ms() ^ ((long)getpid() << 16);

		memcpy(twa_id, &v, sizeof(v));
	}
	if (fp)
		fclose(fp);
	twa_id[0] |= 1;		/* 不會是全 0，全 0 當作還沒產生 */
}

/* 綁在介面上的原始 socket。rx：只收探測封包（BPF 在核心先濾掉其他封包）。
 * 要用 ETH_P_ALL：介面在 br0 裡時，封包在橋接之前只會交給 ETH_P_ALL 的監聽者 */
static int
twa_open(const char *ifname, int rx, unsigned char *mac)
{
	static struct sock_filter code[] = {
		BPF_STMT(BPF_LD | BPF_H | BPF_ABS, 12),
		BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, TWA_ETHERTYPE, 0, 1),
		BPF_STMT(BPF_RET | BPF_K, 128),
		BPF_STMT(BPF_RET | BPF_K, 0),
	};
	struct sock_fprog prog = { .len = 4, .filter = code };
	struct sockaddr_ll sll;
	struct ifreq ifr;
	int fd;

	fd = socket(AF_PACKET, SOCK_RAW, 0);	/* 0：綁定前不收任何封包 */
	if (fd < 0)
		return -1;

	memset(&ifr, 0, sizeof(ifr));
	snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", ifname);
	if (mac) {
		if (ioctl(fd, SIOCGIFHWADDR, &ifr) < 0)
			goto fail;
		memcpy(mac, ifr.ifr_hwaddr.sa_data, 6);
	}
	if (ioctl(fd, SIOCGIFINDEX, &ifr) < 0)
		goto fail;
	if (rx && setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, &prog, sizeof(prog)) < 0)
		goto fail;

	memset(&sll, 0, sizeof(sll));
	sll.sll_family = AF_PACKET;
	sll.sll_ifindex = ifr.ifr_ifindex;
	sll.sll_protocol = rx ? htons(ETH_P_ALL) : 0;
	if (bind(fd, (struct sockaddr *)&sll, sizeof(sll)) < 0)
		goto fail;
	return fd;
fail:
	close(fd);
	return -1;
}

static void
twa_send(int fd, const unsigned char *mac, int src)
{
	unsigned char f[TWA_FRAME_LEN];

	memset(f, 0, sizeof(f));
	memset(f, 0xff, 6);
	memcpy(f + 6, mac, 6);
	f[12] = TWA_ETHERTYPE >> 8;
	f[13] = TWA_ETHERTYPE & 0xff;
	memcpy(f + 14, TWA_MAGIC, 8);
	memcpy(f + TWA_OFF_ID, twa_id, sizeof(twa_id));
	f[TWA_OFF_SRC] = src;
	if (send(fd, f, sizeof(f), MSG_DONTWAIT) < 0)
		return;		/* 介面沒起來等：下一輪再試 */
}

/*
 * 送探測並收聽。
 * tx[]／ntx：有線介面。ap[]／nap：ApCli，依優先順序（NULL＝沒在用）。
 * 回傳 seen[i]：bit7＝收到有線送的；bit j＝收到 ap[j] 送的
 * 回傳 0 正常；-1 有 ApCli 開不起來（這輪不下結論）
 */
static int
twa_probe(char tx[][IFNAMSIZ], int ntx, const char *ap[], int nap, unsigned char *seen)
{
	int txfd[TWA_MAX_TX], apfd[2], i, sent = 0, ret = 0;
	unsigned char txmac[TWA_MAX_TX][6], apmac[2][6];
	long t0, now;

	if (!twa_id[0])
		twa_init_id();

	for (i = 0; i < nap; i++) {
		seen[i] = 0;
		apfd[i] = ap[i] ? twa_open(ap[i], 1, apmac[i]) : -1;
		if (ap[i] && apfd[i] < 0)
			ret = -1;
	}
	for (i = 0; i < ntx; i++)
		txfd[i] = twa_open(tx[i], 0, txmac[i]);

	t0 = twa_now_ms();
	while (ret == 0 && (now = twa_now_ms()) - t0 < TWA_LISTEN_MS) {
		struct pollfd pfd[2];
		int n = 0, map[2], wait_ms;

		if (sent < TWA_SENDS && now - t0 >= (long)sent * TWA_GAP_MS) {
			for (i = 0; i < ntx; i++)
				if (txfd[i] >= 0)
					twa_send(txfd[i], txmac[i], TWA_SRC_WIRED);
			for (i = 0; i < nap; i++)
				if (apfd[i] >= 0)
					twa_send(apfd[i], apmac[i], i);
			sent++;
		}

		for (i = 0; i < nap; i++)
			if (apfd[i] >= 0) {
				pfd[n].fd = apfd[i];
				pfd[n].events = POLLIN;
				map[n++] = i;
			}
		wait_ms = (sent < TWA_SENDS) ? 30 : (int)(TWA_LISTEN_MS - (now - t0));
		if (wait_ms < 1)
			wait_ms = 1;
		if (poll(pfd, n, wait_ms) <= 0)
			continue;	/* 逾時或被訊號中斷：看時間決定要不要結束 */

		for (i = 0; i < n; i++) {
			unsigned char b[128];
			struct sockaddr_ll from;
			socklen_t fl = sizeof(from);
			int k, len;

			if (!(pfd[i].revents & (POLLIN | POLLERR)))
				continue;
			/* 迴圈時封包很多，一次最多讀 32 個，時間到就結束 */
			for (k = 0; k < 32; k++) {
				len = recvfrom(pfd[i].fd, b, sizeof(b), MSG_DONTWAIT, (struct sockaddr *)&from, &fl);
				if (len < 0)
					break;
				if (from.sll_pkttype == PACKET_OUTGOING || len <= TWA_OFF_SRC)
					continue;
				if (memcmp(b + 14, TWA_MAGIC, 8) || memcmp(b + TWA_OFF_ID, twa_id, sizeof(twa_id)))
					continue;
				if (b[TWA_OFF_SRC] == TWA_SRC_WIRED)
					seen[map[i]] |= 0x80;
				else if (b[TWA_OFF_SRC] < 2)
					seen[map[i]] |= 1 << b[TWA_OFF_SRC];
			}
		}
	}

	for (i = 0; i < nap; i++)
		if (apfd[i] >= 0)
			close(apfd[i]);
	for (i = 0; i < ntx; i++)
		if (txfd[i] >= 0)
			close(txfd[i]);
	return ret;
}

#ifndef TW_APLINK_TEST

#define TWA_RT		0	/* bit0：2.4G */
#define TWA_WL		1	/* bit1：5G */

static int twa_clean[2];
static int twa_blocked[2];

static int
tw_apcli_guard(void)
{
	return !nvram_match("tw_apcli_guard", "0");
}

/* start_wifi_apcli_wl/rt()：現在要不要直接放進 br0 */
int
tw_apcli_bridge_now(int is_wisp)
{
	if (get_ap_mode())
		return !tw_apcli_guard();	/* 先不放，等 tw_apcli_check() 確認不會成環 */
	return !is_wisp;
}

static int
twa_is_bridged(const char *ifname)
{
	char path[64];

	snprintf(path, sizeof(path), "/sys/class/net/%s/brport", ifname);
	return access(path, F_OK) == 0;
}

/* br0 裡的有線介面 */
static int
twa_wired_ports(char tx[][IFNAMSIZ])
{
	DIR *d = opendir("/sys/class/net/" IFNAME_BR "/brif");
	struct dirent *e;
	int n = 0;

	if (!d)
		return 0;
	while ((e = readdir(d)) != NULL && n < TWA_MAX_TX) {
		if (e->d_name[0] == '.' || strncmp(e->d_name, "ra", 2) == 0 ||
		    strncmp(e->d_name, "apcli", 5) == 0 || strncmp(e->d_name, "wds", 3) == 0)
			continue;
		snprintf(tx[n++], IFNAMSIZ, "%s", e->d_name);
	}
	closedir(d);
	return n;
}

/* watchdog 每輪（約 10 秒）呼叫。沒開中繼或沒連上時幾乎不花時間 */
void
tw_apcli_check(void)
{
	static const struct { const char *ifname; const char *desc; int band; } port[2] = {
#if BOARD_HAS_5G_RADIO
		{ IFNAME_5G_APCLI, "5G", TWA_WL },
#else
		{ NULL, NULL, TWA_WL },
#endif
#if !defined(USE_RT3352_MII)
		{ IFNAME_2G_APCLI, "2.4G", TWA_RT },
#else
		{ NULL, NULL, TWA_RT },
#endif
	};
	const char *ap[2] = { NULL, NULL };
	char tx[TWA_MAX_TX][IFNAMSIZ];
	unsigned char seen[2];
	int i, ntx, mask, any = 0, added = 0;

	if (!get_ap_mode() || !tw_apcli_guard())
		return;

	for (i = 0; i < 2; i++) {
		int m = nvram_wlan_get_int(port[i].band, "mode_x");

		if (port[i].ifname && (m == 3 || m == 4) && is_interface_up(port[i].ifname)) {
			if (get_apcli_connected(port[i].ifname)) {
				ap[i] = port[i].ifname;
				any = 1;
				continue;
			}
		} else
			twa_blocked[i] = 0;	/* 中繼關掉了 */
		twa_clean[i] = 0;
	}

	if (any) {
		ntx = twa_wired_ports(tx);
		if (twa_probe(tx, ntx, ap, 2, seen) < 0)
			return;

		for (i = 0; i < 2; i++) {
			int loop;

			if (!ap[i])
				continue;
			loop = (seen[i] & 0x80) != 0;
			if (i == 1 && ap[0] && !twa_blocked[0] && (seen[1] & 0x01))
				loop = 1;	/* 5G 中繼已經接到同一個上層 */

			if (loop) {
				twa_clean[i] = 0;
				if (twa_is_bridged(ap[i]))
					br_add_del_if(IFNAME_BR, ap[i], 0);
				if (!twa_blocked[i])
					logmessage("AP mode", "%s repeater and %s reach the same network: repeater kept out of %s to avoid a loop",
						port[i].desc, (seen[i] & 0x80) ? "the network cable" : "the 5G repeater", IFNAME_BR);
				twa_blocked[i] = 1;
			} else if (++twa_clean[i] >= TWA_CLEAN_NEED) {
				twa_clean[i] = TWA_CLEAN_NEED;
				twa_blocked[i] = 0;
				if (!twa_is_bridged(ap[i])) {
					br_add_del_if(IFNAME_BR, ap[i], 1);
					logmessage("AP mode", "%s repeater added to %s", port[i].desc, IFNAME_BR);
					added = 1;
				}
			}
		}
	}

	mask = (twa_blocked[1] ? 1 : 0) | (twa_blocked[0] ? 2 : 0);
	if (nvram_get_int("tw_apcli_loop") != mask)
		nvram_set_int_temp("tw_apcli_loop", mask);

	/* 上層剛接通：請 DHCP 用戶端馬上要 IP，不等下一次重試 */
	if (added)
		kill_pidfile_s("/var/run/udhcpc_lan.pid", SIGUSR1);
}

#endif /* !TW_APLINK_TEST */
