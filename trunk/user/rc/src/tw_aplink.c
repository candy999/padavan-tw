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
 * nvram tw_uplink：both＝有線為主、Wi-Fi 備援；wire＝只用有線；wifi＝只用 Wi-Fi（空白＝沒用新頁面設定過）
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
#include "switch.h"
#include <tw_ap.h>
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
			if (twa_clean[i] >= TWA_CLEAN_NEED && !twa_is_bridged(ap[i]))
				twa_clean[i] = 0;	/* 剛插上網路線、被 tw_apcli_cable_up() 拿掉：重新確認 */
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

/*
 * AP 模式精簡（docs/MULTI-AP.md 第 6 節）：AP 只負責有線交換與 Wi-Fi，上網、DNS、統計、分享都交給主路由器。
 * 回傳 1＝非必要的背景程式一律不啟動（設定保留，改回主路由器就恢復）。
 * 要在 AP 模式用 USB 硬碟、印表機或自己裝的服務：nvram set tw_ap_lean=0; nvram commit; reboot
 */
int
tw_ap_lean(void)
{
	return get_ap_mode() && !nvram_match("tw_ap_lean", "0");
}

/*
 * 上層 Wi-Fi 斷了就自己重新搜尋（watchdog 每輪約 10 秒呼叫，主路由器與 AP 模式都要）
 *
 * 上層換頻道（自動選頻、避讓雷達）或重開時，中繼會斷線。驅動裡「斷線後重新掃描」的程式只有開 MAC Repeater
 * 時才會跑（mt7915 的 RTMPRepeaterReconnectionCheck()），我們沒開，所以斷了就一直斷著。
 * 做法：斷線約 20 秒後請驅動重新掃描一次（所有頻道），接回去時自己的 AP 會跟著上層的頻道。
 * 掃描時自己的 AP 會離開頻道幾秒，所以一直找不到時越找越慢：20 秒→每 30 秒（5 次）→每分鐘（10 次）→每 5 分鐘；
 * 另一個頻段或網路線還通著時不急，直接用每 5 分鐘。
 */
void
tw_apcli_keep(void)
{
	static int down[2], next[2], tries[2], hold;
	const char *ifn[2] = { IFNAME_2G_APCLI, NULL };
	int i, on[2] = { 0, 0 }, conn[2] = { 0, 0 };

#if BOARD_HAS_5G_RADIO
	ifn[1] = IFNAME_5G_APCLI;
#endif
	for (i = 0; i < 2; i++) {
		int m = nvram_wlan_get_int(i, "mode_x");

		if (!ifn[i] || (m != 3 && m != 4) || !nvram_wlan_get_int(i, "sta_auto") ||
		    !nvram_wlan_get_int(i, "radio_x") || !nvram_wlan_get(i, "sta_ssid")[0] || !is_interface_up(ifn[i])) {
			down[i] = next[i] = tries[i] = 0;
			continue;
		}
		on[i] = 1;
		conn[i] = get_apcli_connected(ifn[i]);
	}
	/*
	 * 一次只找一個頻段，5G 先：兩個頻段同一顆晶片，一邊重新搜尋會把另一邊剛連好的打斷。
	 * 5G 掃完全部頻道（含要先聽的 DFS）約 25 秒，所以每次間隔至少 40 秒，不然會打斷自己（CR6608 實測 2026-12-22）
	 */
	if (hold > 0)
		hold--;
	for (i = 1; i >= 0; i--) {
		int other;

		if (!on[i])
			continue;
		if (conn[i]) {
			if (tries[i])
				logmessage("Uplink", "%s: connected to %s again", i ? "5G" : "2.4G", nvram_wlan_get(i, "sta_ssid"));
			down[i] = next[i] = tries[i] = 0;
			continue;
		}
		if (!next[i])
			next[i] = 2;
		if (++down[i] < next[i] || hold > 0)
			continue;
		other = conn[!i];
		if (!other && get_ap_mode() && nvram_match("tw_uplink", "both")) {
			unsigned int link = 0;
			if (phy_status_port_link_lan_all(&link) == 0 && link)
				other = 1;
			if (phy_status_port_link_wan_all(&link) == 0 && link)
				other = 1;
		}
		tries[i]++;
		next[i] = down[i] + ((other && tries[i] > 2) || tries[i] > 15 ? 30 : tries[i] > 5 ? 6 : 4);
		hold = 4;
		if (tries[i] == 1)
			logmessage("Uplink", "%s: lost %s, searching all channels", i ? "5G" : "2.4G", nvram_wlan_get(i, "sta_ssid"));
		reconnect_apcli(ifn[i], 0);
	}
}

/*
 * AP 模式有孔剛接上網路線（detect_link 呼叫，另一個行程）：先把中繼移出 br0，不等下一輪檢查。
 * 這條線如果通往同一個上層，兩條一起在 br0 裡就會成環；確認不會之後 tw_apcli_check() 約 20 秒再放回來
 */
void
tw_apcli_cable_up(void)
{
	const char *ifn[2] = { IFNAME_2G_APCLI, NULL };
	int i;

	if (!get_ap_mode() || !tw_apcli_guard())
		return;
#if BOARD_HAS_5G_RADIO
	ifn[1] = IFNAME_5G_APCLI;
#endif
	for (i = 0; i < 2; i++)
		if (ifn[i] && twa_is_bridged(ifn[i])) {
			br_add_del_if(IFNAME_BR, ifn[i], 0);
			logmessage("AP mode", "cable plugged in: %s repeater taken out of %s until checked", i ? "5G" : "2.4G", IFNAME_BR);
		}
}

/*
 * 切換角色後連不到主路由器就自動還原（docs/MULTI-AP.md 第 2 節）
 * httpd 套用時把原本的值存成 twp_<名稱>、tw_ap_try=1（tw_api_ap.c）。需要重開的切換：開機後 5 分鐘內要連到；
 * 不用重開的（只換上層 Wi-Fi）：tw_ap_try_until（暫存，開機秒數）之前要連到
 */
void
tw_ap_try_check(void)
{
	static const char *keys[] = { TW_AP_TRY_KEYS, NULL };
	const char *gw;
	char name[64];
	long until;
	int i;

	if (!nvram_match("tw_ap_try", "1"))
		return;
	until = nvram_get_int("tw_ap_try_until");
	if (nvram_match("tw_ap_try_boot", "1"))
		return;		/* 已經送出重開，等新的一次開機再看 */

	if (!get_ap_mode())
		goto done;
	/* 剛套用：無線要先重新啟動、連上，太早檢查會把舊的連線當成成功 */
	if (until && uptime() < until - 300 + 40)
		return;
	gw = nvram_safe_get("lan_gateway_t");
	if (is_valid_ipv4(gw) && strcmp(gw, nvram_safe_get("lan_ipaddr")) != 0 &&
	    doSystem("ping -c 1 -W 1 %s >/dev/null 2>&1", gw) == 0) {
		logmessage("AP mode", "main router %s reachable, keeping the new settings", gw);
		goto done;
	}
	if (uptime() < (until ? until : 300))
		return;

	logmessage("AP mode", "main router not reachable, going back to the previous settings");
	for (i = 0; keys[i]; i++) {
		snprintf(name, sizeof(name), "twp_%s", keys[i]);
		nvram_set(keys[i], nvram_safe_get(name));
	}
	nvram_set("tw_ap_reverted", "1");
	for (i = 0; keys[i]; i++) {
		snprintf(name, sizeof(name), "twp_%s", keys[i]);
		nvram_unset(name);
	}
	nvram_unset("tw_ap_try");
	nvram_commit();
	sys_exit();
	return;
done:
	for (i = 0; keys[i]; i++) {
		snprintf(name, sizeof(name), "twp_%s", keys[i]);
		nvram_unset(name);
	}
	nvram_unset("tw_ap_try");
	nvram_commit();
}

#endif /* !TW_APLINK_TEST */
