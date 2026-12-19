/*
 * padavan-tw：LAN 卡死自我修復（tw_lan_wd）
 *
 * 為什麼要有這個：2026-12-17 CR6608 開硬體 NAT 時 eth2 關掉再打開，有線、Wi-Fi 對路由器的單播全斷
 * （ping、ssh、後台都不通），但廣播還會通（ARP 會回、手機拿得到 DHCP）。核心沒當、tw-wdt 照常餵狗，
 * 硬體看門狗不會動作，要有人到現場斷電。這裡讓 rc watchdog 自己認出「LAN 收得到廣播、收不到單播」，
 * 先試溫和的恢復，不行才重開機，人不在現場也能恢復。
 *
 * 判斷（約每 30 秒一輪，rc watchdog 每 10 秒叫一次、每 3 次做一輪）：
 *   1. 候選裝置：ARP 表裡掛在 br0、位址完整，而且網橋的 MAC 表（brforward）裡有它的裝置，最多 8 台。
 *      「在場」＝網橋最近 30 秒內收過它送的任何一個框（廣播也算）。這是送探測之前讀的，不會被探測的回應影響。
 *   2. 對每台送「單播」ARP 要求與 ICMP echo（各 2 次），最多等 1.5 秒。回應一定是對路由器的單播，
 *      走的正是會壞掉的那條路（交換器 → GMAC1 → PPE → CPU；Wi-Fi 的 IP 封包也會繞進 PPE）。
 *   3. 這一輪的結果：
 *      - 有任何一台回了（ARP 或 ICMP）            → 正常，所有計數歸零
 *      - 沒有任何一台回，而且至少一台「在場」      → 故障一輪
 *      - 沒有任何一台回，也沒有任何一台在場        → 不算（裝置都關機／離開了，不是卡死）
 *   所以 LAN 上完全沒有裝置、或裝置都關機時不會誤判：關機的裝置不會送任何框，網橋的 MAC 表不會更新，不算在場。
 *
 * 處理（規則 A：完全收不到單播）：
 *   連續 3 輪故障（約 90 秒）   → 溫和恢復：hw_nat 卸載再照設定載入（PPE 整個重新初始化、Wi-Fi 重新註冊、SQM 重新套用）
 *   之後再連續 4 輪故障（約 2 分鐘）→ 重開機（正常關機流程 sys_exit；卡在關機流程的話還有 tw-wdt 硬體看門狗）
 *   重開機的限制：開機未滿 15 分鐘不重開；連續重開次數（nvram tw_lan_wd_rb，重開前寫入）到 2 次就不再重開，
 *   只記錄（每小時一筆）；任何一輪「正常」就把次數清回 0。所以就算真的誤判，最多重開 2 次就停手。
 *
 * 規則 B（只有 IP 單播不通）：Wi-Fi 裝置的 ARP 回應不經過 PPE，硬體 NAT 的 Wi-Fi 卸載壞掉時 ARP 會回、IP 不會。
 *   曾經回過 ICMP 的裝置這一輪有回 ARP（人還在），但整輪沒有任何 ICMP 回應，連續 6 輪（約 3 分鐘）
 *   → 只做溫和恢復，不重開機（裝置自己開了防火牆也會這樣），一小時最多一次，做完把「回過 ICMP」的記錄清掉重新累積。
 *
 * nvram tw_lan_wd：0＝關閉；1＝只做溫和恢復，不重開機；2 或沒設定＝溫和恢復不行就重開機（預設）。
 * 開機未滿 5 分鐘、刷機中（/tmp/.tw-flashing）不檢查。每個動作都寫系統記錄（「LAN 自我修復」），
 * 重開機前另外記一行到 /etc/storage/tw-diag/lanwd.log。
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <arpa/inet.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <net/if_arp.h>

#include "rc.h"

#define TWL_LOG			"LAN 自我修復"
#define TWL_FLASHING		"/tmp/.tw-flashing"	/* 同 tw_wdt.c */
#define TWL_DIAG_DIR		"/etc/storage/tw-diag"
#define TWL_DIAG_LOG		TWL_DIAG_DIR "/lanwd.log"
#define TWL_DIAG_MAX		16384
#define TWL_NV_REBOOTS		"tw_lan_wd_rb"

#define TWL_CHECK_TICKS		3	/* watchdog 約 10 秒一輪 → 約 30 秒檢查一次 */
#define TWL_BOOT_GRACE		300	/* 開機這麼久之後才開始檢查（秒） */
#define TWL_MAX_HOSTS		8
#define TWL_PRESENT_CS		3000	/* 網橋多久內收過它的框才算在場（1/100 秒） */
#define TWL_KNOWN_CS		30000	/* 超過這麼久沒看到的裝置不探測（1/100 秒） */
#define TWL_WAIT_MS		1500	/* 一輪最多等這麼久 */
#define TWL_RESEND_MS		600
#define TWL_FAIL_SOFT		3	/* 連續幾輪故障做溫和恢復 */
#define TWL_FAIL_HARD		4	/* 溫和恢復後再連續幾輪故障就重開機 */
#define TWL_REBOOT_UPTIME	900	/* 開機未滿這麼久不重開（秒） */
#define TWL_REBOOT_MAX		2	/* 連續重開上限 */
#define TWL_IPDEAF_ROUNDS	6	/* 規則 B：連續幾輪 */
#define TWL_SOFT_COOL		3600	/* 規則 B 的溫和恢復間隔（秒） */
#define TWL_NAG_SEC		3600	/* 放棄重開後多久記錄一次（秒） */
#define TWL_PINGABLE		16

struct twl_host {
	struct in_addr ip;
	unsigned char mac[ETH_ALEN];
	unsigned int age;	/* 網橋上次收到它的框距今（1/100 秒） */
	int got_arp, got_icmp;
};

/* /sys/class/net/br0/brforward 的格式（核心 struct __fdb_entry） */
struct twl_fdb {
	unsigned char mac[ETH_ALEN];
	unsigned char port_no;
	unsigned char is_local;
	unsigned int age;
	unsigned char port_hi;
	unsigned char pad0;
	unsigned short unused;
};

static int twl_tick;
static int twl_stage;		/* 0＝正常；1＝已做溫和恢復，觀察中；2＝該重開但不能重開，只記錄 */
static int twl_fail;		/* 連續故障輪數（「不算」的輪不動它） */
static int twl_ipdeaf;		/* 規則 B 的連續輪數 */
static long twl_soft_at;	/* 上次溫和恢復的時間（uptime 秒） */
static long twl_nag_at;
static int twl_rebooting;	/* 已經送出重開機，關機流程進行中 */
static unsigned short twl_seq;
static unsigned char twl_pingable[TWL_PINGABLE][ETH_ALEN];	/* 回過 ICMP 的裝置 */
static int twl_pingable_n;

static int
twl_mode(void)
{
	char *v = nvram_safe_get("tw_lan_wd");
	int m;

	if (!*v)
		return 2;
	m = atoi(v);
	return (m < 0 || m > 2) ? 2 : m;
}

static int
twl_is_pingable(const unsigned char *mac)
{
	int i;

	for (i = 0; i < twl_pingable_n; i++)
		if (memcmp(twl_pingable[i], mac, ETH_ALEN) == 0)
			return 1;
	return 0;
}

static void
twl_set_pingable(const unsigned char *mac)
{
	if (twl_is_pingable(mac))
		return;
	if (twl_pingable_n >= TWL_PINGABLE) {	/* 滿了：丟掉最舊的 */
		memmove(twl_pingable[0], twl_pingable[1], (TWL_PINGABLE - 1) * ETH_ALEN);
		twl_pingable_n = TWL_PINGABLE - 1;
	}
	memcpy(twl_pingable[twl_pingable_n++], mac, ETH_ALEN);
}

/* 網橋 MAC 表裡這個 MAC 的年齡（1/100 秒）；沒有、或是本機的位址回傳 -1 */
static long
twl_fdb_age(const struct twl_fdb *fdb, int n, const unsigned char *mac)
{
	int i;

	for (i = 0; i < n; i++)
		if (!fdb[i].is_local && memcmp(fdb[i].mac, mac, ETH_ALEN) == 0)
			return (long)fdb[i].age;
	return -1;
}

static int
twl_read_fdb(struct twl_fdb *fdb, int max)
{
	int fd, n = 0;
	ssize_t r;

	fd = open("/sys/class/net/" IFNAME_BR "/brforward", O_RDONLY);
	if (fd < 0)
		return -1;
	while (n < max) {
		r = read(fd, &fdb[n], (max - n) * sizeof(fdb[0]));
		if (r < (ssize_t)sizeof(fdb[0]))
			break;
		n += r / sizeof(fdb[0]);
	}
	close(fd);
	return n;
}

/* 從 ARP 表與網橋 MAC 表挑要探測的裝置：在場的優先，其次是 5 分鐘內看過的 */
static int
twl_collect(struct twl_host *hosts, int max)
{
	static struct twl_fdb fdb[1024];
	char line[160], ip[32], mac[32], dev[IFNAMSIZ + 1];
	unsigned int hwtype, flags, m[ETH_ALEN];
	struct twl_host all[48];
	int nfdb, nall = 0, n = 0, i, k, pass;
	long age;
	FILE *fp;

	nfdb = twl_read_fdb(fdb, 1024);
	if (nfdb <= 0)
		return 0;
	fp = fopen("/proc/net/arp", "r");
	if (!fp)
		return 0;
	if (!fgets(line, sizeof(line), fp)) {	/* 標題列 */
		fclose(fp);
		return 0;
	}
	while (nall < 48 && fgets(line, sizeof(line), fp)) {
		if (sscanf(line, "%31s 0x%x 0x%x %31s %*s %16s", ip, &hwtype, &flags, mac, dev) != 5)
			continue;
		if (strcmp(dev, IFNAME_BR) != 0 || !(flags & 0x2))
			continue;
		if (sscanf(mac, "%x:%x:%x:%x:%x:%x", &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) != 6)
			continue;
		memset(&all[nall], 0, sizeof(all[0]));
		for (k = 0; k < ETH_ALEN; k++)
			all[nall].mac[k] = (unsigned char)m[k];
		if (!inet_aton(ip, &all[nall].ip))
			continue;
		age = twl_fdb_age(fdb, nfdb, all[nall].mac);
		if (age < 0 || age > TWL_KNOWN_CS)
			continue;
		all[nall].age = (unsigned int)age;
		nall++;
	}
	fclose(fp);

	for (pass = 0; pass < 2 && n < max; pass++) {
		for (i = 0; i < nall && n < max; i++) {
			int present = (all[i].age <= TWL_PRESENT_CS);

			if ((pass == 0) == present)
				hosts[n++] = all[i];
		}
	}
	return n;
}

static unsigned short
twl_cksum(const void *data, int len)
{
	const unsigned short *p = data;
	unsigned long sum = 0;

	for (; len > 1; len -= 2)
		sum += *p++;
	if (len == 1)
		sum += *(const unsigned char *)p;
	sum = (sum >> 16) + (sum & 0xffff);
	sum += (sum >> 16);
	return (unsigned short)~sum;
}

static long
twl_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

struct twl_arp {	/* 乙太網路／IPv4 的 ARP 內容（不含乙太標頭） */
	unsigned short htype, ptype;
	unsigned char hlen, plen;
	unsigned short op;
	unsigned char sha[ETH_ALEN], spa[4], tha[ETH_ALEN], tpa[4];
} __attribute__((packed));

static void
twl_send(int afd, int ifd, int ifindex, const unsigned char *my_mac, struct in_addr my_ip,
	 struct twl_host *h, unsigned short id)
{
	struct sockaddr_ll sll;
	struct sockaddr_in sin;
	struct twl_arp arp;
	struct {
		struct icmphdr hdr;
		char data[16];
	} echo;

	if (afd >= 0 && !h->got_arp) {
		memset(&arp, 0, sizeof(arp));
		arp.htype = htons(ARPHRD_ETHER);
		arp.ptype = htons(ETH_P_IP);
		arp.hlen = ETH_ALEN;
		arp.plen = 4;
		arp.op = htons(ARPOP_REQUEST);
		memcpy(arp.sha, my_mac, ETH_ALEN);
		memcpy(arp.spa, &my_ip, 4);
		memcpy(arp.tha, h->mac, ETH_ALEN);
		memcpy(arp.tpa, &h->ip, 4);
		memset(&sll, 0, sizeof(sll));
		sll.sll_family = AF_PACKET;
		sll.sll_protocol = htons(ETH_P_ARP);
		sll.sll_ifindex = ifindex;
		sll.sll_halen = ETH_ALEN;
		memcpy(sll.sll_addr, h->mac, ETH_ALEN);	/* 單播，只問它 */
		sendto(afd, &arp, sizeof(arp), MSG_DONTWAIT, (struct sockaddr *)&sll, sizeof(sll));
	}
	if (ifd >= 0 && !h->got_icmp) {
		memset(&echo, 0, sizeof(echo));
		echo.hdr.type = ICMP_ECHO;
		echo.hdr.un.echo.id = id;
		echo.hdr.un.echo.sequence = htons(++twl_seq);
		memcpy(echo.data, "tw-lan-wd probe", 16);
		echo.hdr.checksum = twl_cksum(&echo, sizeof(echo));
		memset(&sin, 0, sizeof(sin));
		sin.sin_family = AF_INET;
		sin.sin_addr = h->ip;
		sendto(ifd, &echo, sizeof(echo), MSG_DONTWAIT, (struct sockaddr *)&sin, sizeof(sin));
	}
}

/* 探測一輪。回傳 0；拿不到 br0 的位址或開不了 socket 回傳 -1（這一輪不算） */
static int
twl_probe(struct twl_host *hosts, int n)
{
	struct sockaddr_ll sll;
	struct ifreq ifr;
	struct pollfd pfd[2];
	unsigned char my_mac[ETH_ALEN], buf[256];
	struct in_addr my_ip;
	unsigned short id = htons((unsigned short)(getpid() & 0xffff));
	int afd = -1, ifd = -1, ifindex, i, resent = 0, s;
	long t0, now;

	s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0)
		return -1;
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, IFNAME_BR, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFHWADDR, &ifr) < 0) {
		close(s);
		return -1;
	}
	memcpy(my_mac, ifr.ifr_hwaddr.sa_data, ETH_ALEN);
	if (ioctl(s, SIOCGIFADDR, &ifr) < 0) {
		close(s);
		return -1;
	}
	my_ip = ((struct sockaddr_in *)&ifr.ifr_addr)->sin_addr;
	if (ioctl(s, SIOCGIFFLAGS, &ifr) < 0 || !(ifr.ifr_flags & IFF_UP)) {
		close(s);
		return -1;
	}
	close(s);
	ifindex = if_nametoindex(IFNAME_BR);
	if (ifindex <= 0 || my_ip.s_addr == 0)
		return -1;

	afd = socket(AF_PACKET, SOCK_DGRAM, htons(ETH_P_ARP));
	if (afd >= 0) {
		memset(&sll, 0, sizeof(sll));
		sll.sll_family = AF_PACKET;
		sll.sll_protocol = htons(ETH_P_ARP);
		sll.sll_ifindex = ifindex;
		if (bind(afd, (struct sockaddr *)&sll, sizeof(sll)) < 0) {
			close(afd);
			afd = -1;
		}
	}
	ifd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
	if (ifd >= 0)
		setsockopt(ifd, SOL_SOCKET, SO_BINDTODEVICE, IFNAME_BR, strlen(IFNAME_BR) + 1);
	if (afd < 0 && ifd < 0)
		return -1;
	if (afd >= 0)
		fcntl(afd, F_SETFD, FD_CLOEXEC);
	if (ifd >= 0)
		fcntl(ifd, F_SETFD, FD_CLOEXEC);

	for (i = 0; i < n; i++)
		twl_send(afd, ifd, ifindex, my_mac, my_ip, &hosts[i], id);

	t0 = twl_ms();
	for (;;) {
		int all_arp = 1, left;

		now = twl_ms();
		if (now - t0 >= TWL_WAIT_MS)
			break;
		for (i = 0; i < n; i++)
			if (!hosts[i].got_arp)
				all_arp = 0;
		if (all_arp && now - t0 >= 300)	/* 都回了，再多等一下收 ICMP 就好 */
			break;
		if (!resent && now - t0 >= TWL_RESEND_MS) {
			resent = 1;
			for (i = 0; i < n; i++)
				twl_send(afd, ifd, ifindex, my_mac, my_ip, &hosts[i], id);
		}
		left = TWL_WAIT_MS - (int)(now - t0);
		if (left > 100)
			left = 100;
		pfd[0].fd = afd;
		pfd[0].events = POLLIN;
		pfd[0].revents = 0;
		pfd[1].fd = ifd;
		pfd[1].events = POLLIN;
		pfd[1].revents = 0;
		if (poll(pfd, 2, left) <= 0)
			continue;

		if (afd >= 0 && (pfd[0].revents & POLLIN)) {
			struct sockaddr_ll from;
			socklen_t flen = sizeof(from);
			struct twl_arp *a = (struct twl_arp *)buf;
			ssize_t r = recvfrom(afd, buf, sizeof(buf), MSG_DONTWAIT, (struct sockaddr *)&from, &flen);

			/* 只認「單播給本機」的 ARP 回應 */
			if (r >= (ssize_t)sizeof(*a) && from.sll_pkttype == PACKET_HOST && a->op == htons(ARPOP_REPLY)) {
				for (i = 0; i < n; i++)
					if (memcmp(a->sha, hosts[i].mac, ETH_ALEN) == 0)
						hosts[i].got_arp = 1;
			}
		}
		if (ifd >= 0 && (pfd[1].revents & POLLIN)) {
			struct sockaddr_in from;
			socklen_t flen = sizeof(from);
			ssize_t r = recvfrom(ifd, buf, sizeof(buf), MSG_DONTWAIT, (struct sockaddr *)&from, &flen);
			struct iphdr *iph = (struct iphdr *)buf;
			int hl = (r >= (ssize_t)sizeof(*iph)) ? iph->ihl * 4 : 0;

			if (hl >= (int)sizeof(*iph) && r >= hl + (ssize_t)sizeof(struct icmphdr)) {
				struct icmphdr *ih = (struct icmphdr *)(buf + hl);

				if (ih->type == ICMP_ECHOREPLY && ih->un.echo.id == id) {
					for (i = 0; i < n; i++)
						if (hosts[i].ip.s_addr == from.sin_addr.s_addr)
							hosts[i].got_icmp = 1;
				}
			}
		}
	}
	if (afd >= 0)
		close(afd);
	if (ifd >= 0)
		close(ifd);
	return 0;
}

static unsigned long
twl_read_ulong(const char *path)
{
	FILE *fp = fopen(path, "r");
	unsigned long v = 0;

	if (fp) {
		if (fscanf(fp, "%lu", &v) != 1)
			v = 0;
		fclose(fp);
	}
	return v;
}

/* 重開機前留一行狀態，重開後還看得到（/etc/storage 會在關機流程存回 Flash） */
static void
twl_diag(const char *what, int present, int probed)
{
	struct stat st;
	time_t now = time(NULL);
	char ts[32];
	FILE *fp;

	mkdir(TWL_DIAG_DIR, 0755);
	if (stat(TWL_DIAG_LOG, &st) == 0 && st.st_size > TWL_DIAG_MAX)
		unlink(TWL_DIAG_LOG);
	fp = fopen(TWL_DIAG_LOG, "a");
	if (!fp)
		return;
	strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", localtime(&now));
	fprintf(fp, "%s up=%ld %s probed=%d present=%d hw_nat=%d ppe_down=%lu fe_down=%lu fe_reinit=%lu eth2_rx=%lu br0_rx=%lu\n",
		ts, uptime(), what, probed, present, is_module_loaded("hw_nat"),
		twl_read_ulong("/sys/module/hw_nat/parameters/tw_ppe_down"),
		twl_read_ulong("/sys/module/hw_nat/parameters/tw_fe_down_cnt"),
		twl_read_ulong("/sys/module/hw_nat/parameters/tw_fe_reinit_cnt"),
		twl_read_ulong("/sys/class/net/" IFNAME_MAC "/statistics/rx_packets"),
		twl_read_ulong("/sys/class/net/" IFNAME_BR "/statistics/rx_packets"));
	fclose(fp);
}

/* 溫和恢復：硬體 NAT 卸載再照設定載入。hw_nat 重新載入時 PPE 的暫存器與表格整個重新初始化 */
static void
twl_soft_recover(const char *why)
{
#if defined (USE_HW_NAT)
	if (is_module_loaded("hw_nat")) {
		logmessage(TWL_LOG, "%s，先重新載入硬體 NAT 試著恢復", why);
		module_smart_unload("hw_nat", 0);
		sleep(1);
		reload_nat_modules();
		if (access("/usr/bin/tw-sqm", X_OK) == 0)
			doSystem("/usr/bin/tw-sqm start");	/* hw_nat 的參數回到預設值，SQM 要重新套用 */
		logmessage(TWL_LOG, "硬體 NAT 重新載入%s", is_module_loaded("hw_nat") ? "完成" : "後沒有載入（照設定是關的，或載入失敗）");
		return;
	}
#endif
	logmessage(TWL_LOG, "%s；硬體 NAT 沒有載入，沒有可以先重設的東西", why);
}

void
tw_lan_wd_check(void)
{
	struct twl_host hosts[TWL_MAX_HOSTS];
	int mode, n, i, answered = 0, icmp_any = 0, present = 0, arp_pingable = 0;
	long now;

	if (++twl_tick < TWL_CHECK_TICKS)
		return;
	/* padavan-tw：自動超頻校準中網路本來就會斷斷續續，不做自我修復（也不重開機） */
	if (tw_oc_cal_mode())
		return;
	twl_tick = 0;

	if (twl_rebooting)
		return;
	mode = twl_mode();
	now = uptime();
	if (mode == 0 || now < TWL_BOOT_GRACE || access(TWL_FLASHING, F_OK) == 0) {
		twl_stage = 0;
		twl_fail = 0;
		twl_ipdeaf = 0;
		return;
	}

	memset(hosts, 0, sizeof(hosts));
	n = twl_collect(hosts, TWL_MAX_HOSTS);
	if (n <= 0)
		return;		/* LAN 上沒有可以探測的裝置：不算 */
	if (twl_probe(hosts, n) < 0)
		return;		/* br0 還沒好（重新設定中）：不算 */

	for (i = 0; i < n; i++) {
		if (hosts[i].got_arp || hosts[i].got_icmp)
			answered++;
		else if (hosts[i].age <= TWL_PRESENT_CS)
			present++;	/* 在場卻沒回 */
		if (hosts[i].got_icmp) {
			icmp_any++;
			twl_set_pingable(hosts[i].mac);
		} else if (hosts[i].got_arp && twl_is_pingable(hosts[i].mac))
			arp_pingable++;
	}

	/* ---- 規則 B：ARP 有回、IP 不通（只做溫和恢復） ---- */
	if (icmp_any)
		twl_ipdeaf = 0;
	else if (arp_pingable && ++twl_ipdeaf >= TWL_IPDEAF_ROUNDS) {
		twl_ipdeaf = 0;
		if (twl_soft_at == 0 || now - twl_soft_at >= TWL_SOFT_COOL) {
			twl_soft_at = now;
			twl_pingable_n = 0;
			twl_soft_recover("區網裝置的 ARP 有回應、但 IP 封包（ping）連續 3 分鐘都收不到");
		}
	}

	/* ---- 規則 A：完全收不到單播 ---- */
	if (answered) {
		if (twl_stage)
			logmessage(TWL_LOG, "區網已恢復正常（%d 台裝置有回應）", answered);
		twl_stage = 0;
		twl_fail = 0;
		if (nvram_get_int(TWL_NV_REBOOTS) != 0) {	/* 重開後確認正常，重開次數清掉 */
			nvram_set_int(TWL_NV_REBOOTS, 0);
			nvram_commit();
		}
		return;
	}
	if (!present)
		return;		/* 沒有人回，但也沒有人在場：裝置都離開了，不算 */

	twl_fail++;
	if (twl_stage == 0) {
		if (twl_fail < TWL_FAIL_SOFT)
			return;
		twl_fail = 0;
		twl_stage = 1;
		twl_soft_at = now;
		twl_diag("soft", present, n);
		twl_soft_recover("區網收得到廣播、收不到單播（在場的裝置連續 3 次都沒有回應）");
		return;
	}
	if (twl_stage == 1 && twl_fail < TWL_FAIL_HARD)
		return;

	/* 溫和恢復沒有用 */
	if (mode >= 2 && now >= TWL_REBOOT_UPTIME && nvram_get_int(TWL_NV_REBOOTS) < TWL_REBOOT_MAX) {
		int cnt = nvram_get_int(TWL_NV_REBOOTS) + 1;

		logmessage(TWL_LOG, "重新載入硬體 NAT 後區網仍然收不到單播（在場 %d 台都沒有回應），重新開機（連續第 %d 次，上限 %d 次）",
			   present, cnt, TWL_REBOOT_MAX);
		twl_diag("reboot", present, n);
		nvram_set_int(TWL_NV_REBOOTS, cnt);
		nvram_commit();
		twl_rebooting = 1;	/* 關機流程進行中，不再重複觸發 */
		sys_exit();
		return;
	}
	if (twl_stage != 2 || now - twl_nag_at >= TWL_NAG_SEC) {
		twl_nag_at = now;
		logmessage(TWL_LOG, "區網仍然收不到單播（在場 %d 台都沒有回應），但不重新開機：%s", present,
			   mode < 2 ? "設定為只做溫和恢復（tw_lan_wd=1）" :
			   now < TWL_REBOOT_UPTIME ? "開機還不到 15 分鐘" : "已經連續重開到上限，等恢復正常後才會再動作");
	}
	twl_stage = 2;
	twl_fail = 0;
}
