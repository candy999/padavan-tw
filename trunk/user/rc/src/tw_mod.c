/*
 * padavan-tw：中華電信 MOD 機上盒自動設定（tw_mod_auto）
 *
 * 中華電信光世代的上網（PPPoE）和 MOD 走同一條線；MOD 機上盒要直接向中華電信取得位址，
 * 所以要把它接的 LAN 孔在交換器上橋接到 WAN（wan_stb_x）。使用者通常不知道接在哪個孔（機身沒有標號），
 * 這裡讓路由器自己處理：
 *   1. 認出機上盒：監聽區網（br0）的 DHCP 要位址封包；Vendor Class（option 60）以「CHT-」開頭的就是 MOD 機上盒
 *      （2026-11-20 實測 CHT-VSM-505）。記下它的 MAC（nvram tw_mod_mac，最多 4 台）
 *   2. 找孔：查交換器的 MAC 表（switch dump），看那個 MAC 在哪個 LAN 孔——機上盒一直在發封包（就算只是找閘道），
 *      交換器一定記得它在哪，不用等它重新要位址
 *   3. 每 30 秒追蹤記得的機上盒：
 *      - 還沒有 MOD 孔、看到它在某個孔（例如路由器重開、機上盒沒重開）→ 設成 MOD 孔
 *      - 它換到別的孔 → MOD 孔跟著搬
 *      - MOD 孔上出現別的裝置、機上盒 10 分鐘以上沒出現在那個孔 → 取消 MOD 孔
 *        （機上盒只是關機、孔上沒有別的裝置就不動）
 *      - 那個孔上還有別的裝置（機上盒接在另一台 AP、分享器或交換器後面）→ 不設。設了會把整條線接到 WAN，
 *        後面的 AP 和裝置全部離開區網（2026-12-25 用小米 Mini 接在 CR6608 後面時發現）
 *      每個動作要連續兩次（間隔 30 秒）看到才做，做完冷卻 2 分鐘；每次都寫系統記錄
 *   4. 5.10 的 MT7621 機型（有 /usr/bin/tw-modbr）改用「只轉送機上盒」：不用把整個孔改成 MOD 專用，
 *      認出機上盒之後，路由器只把它的封包橋接到 WAN。插哪個孔、接在交換器或另一台 AP 後面都可以，外線也不用重連。
 *      已經設好 MOD 專用孔、機上盒也在那個孔上的不動；它換了孔、或專用孔改接別的裝置，才取消專用孔改成這個做法。
 *      有設 WAN VLAN（vlan_filter）時不用，照舊走專用孔
 * 使用者在後台手動改成「沒有接 MOD」時，後台會清掉記得的機上盒（不再自動設回來）。AP 模式不動作。
 * 交換器埠號與 LAN 孔的對應依機型（核心設定 CONFIG_RAETH_ESW_PORT_LANn，cflags.mk 傳進來）。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <syslog.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <linux/filter.h>

#include "rc.h"
#include "switch.h"

#if defined (USE_MTK_GSW)

#if defined (TW_ESW_PORT_LAN1) && defined (TW_ESW_PORT_LAN2) && defined (TW_ESW_PORT_LAN3) && defined (TW_ESW_PORT_LAN4)
#define TWMOD_ARL	1
#endif

#define TWMOD_SOFT_BIN	"/usr/bin/tw-modbr"
#define TWMOD_PORTS	4		/* wan_stb_x 1～4 對應 LAN1～LAN4 */
#define TWMOD_MAXMAC	4
#define TWMOD_ABSENT	600		/* MOD 孔上有別的裝置、機上盒這麼久沒出現就取消 */
#define TWMOD_COOL	120		/* 改過交換器之後這段時間不再動作（MAC 表要時間更新） */
#define TWMOD_STALE	15		/* 機上盒同時在兩個孔時，比最新的舊 30 秒以上的就是換孔前留下的 */
#define TWMOD_FRESH	89		/* MAC 表的 age 從 149 開始、每 2 秒減 1：大於等於 89 ＝ 2 分鐘內出現過 */

static int twmod_fd = -1;
static int twmod_tick;
static time_t twmod_cool_until, twmod_on_mod_at;
static int twmod_pend_act, twmod_pend_port;	/* 等第二次確認的動作 */

static char twmod_soft_key[96];		/* 目前套用的機上盒與群播設定；空字串＝沒有套用 */

/* 這台能不能「只轉送機上盒」（tw-modbr）。結果不會變，只問一次 */
static int
twmod_soft_ok(void)
{
	static int ok = -1;

	if (ok < 0)
		ok = (access(TWMOD_SOFT_BIN, X_OK) == 0 && system(TWMOD_SOFT_BIN " ok") == 0);
	return ok && nvram_get_int("vlan_filter") != 1;
}

/* on＝1：讓轉送規則跟記得的機上盒一致（沒變、規則也還在就什麼都不做）；on＝0：拿掉 */
static void
twmod_soft_sync(int on)
{
	static int tick;
	char key[96], cmd[160];

	key[0] = 0;
	if (on && *nvram_safe_get("tw_mod_mac"))
		snprintf(key, sizeof(key), "%s|%d|%d", nvram_safe_get("tw_mod_mac"),
			nvram_get_int("mr_enable_x"), nvram_get_int("udpxy_enable_x"));
	if (strcmp(key, twmod_soft_key) == 0) {
		if (!key[0] || ++tick < 6)
			return;
		tick = 0;		/* 每分鐘看一次規則還在不在 */
		if (system(TWMOD_SOFT_BIN " check") == 0)
			return;
	}
	tick = 0;
	if (!key[0]) {
		system(TWMOD_SOFT_BIN " off");
		twmod_soft_key[0] = 0;
		nvram_set_temp("tw_mod_soft", "1");
		logmessage("MOD", "%s", "停止轉送 MOD 機上盒");
		return;
	}
	snprintf(cmd, sizeof(cmd), TWMOD_SOFT_BIN " on %s", nvram_safe_get("tw_mod_mac"));
	if (system(cmd) == 0) {
		strcpy(twmod_soft_key, key);
		nvram_set_temp("tw_mod_soft", "2");
		logmessage("MOD", "%s", "開始轉送 MOD 機上盒：插哪個 LAN 孔、接在交換器後面都可以");
	} else {
		twmod_soft_key[0] = 0;	/* 10 秒後再試 */
	}
}

static int
twmod_enabled(void)
{
	return nvram_get_int("tw_mod_auto") == 1 && !get_ap_mode();
}

/*
 * 只收送到本機、UDP 目的埠 67（DHCP 伺服器）的封包。
 *
 * 用 AF_INET 的 raw socket，不用 AF_PACKET（2026-12-24 改）：AF_PACKET 綁在 br0、協定 ETH_P_IP 時，
 * 每一個從 br0 進來的 IPv4 封包都會同時交給這個 socket 和 IP 層。核心交給 IP 層的那份因為「有別人也拿著」
 * 要先複製 skb；之後 NAT 要改標頭，又得把整個封包的資料複製一份。過濾器把封包丟掉也省不了這些成本。
 * 小米 Mini（5.10、不加速、有線）實測：有這個 socket 時 83 Mbps／CPU 90～96%，關掉後 91 Mbps（線路上限）／CPU 55～61%；
 * 上傳、Wi-Fi 進來的流量、路由器自己收的 DNS 查詢都受影響，4.4 與 5.10 都一樣（SFE、硬體 NAT 接手的連線不經過這裡）。
 * raw socket 只會拿到「送到本機的 UDP」的副本（DHCP 廣播與續約都算），轉送的封包完全不經過它。
 * 收到的資料從 IP 標頭開始（沒有乙太網路標頭），機上盒的 MAC 從 DHCP 的 chaddr 取。
 */
static int
twmod_open(void)
{
	/* 從 IP 標頭算起：不是分段、目的埠 67 才收 */
	struct sock_filter code[] = {
		{ 0x28, 0, 0, 0x00000006 },	/* ldh [6]：旗標與分段位移 */
		{ 0x45, 4, 0, 0x00001fff },	/* 是分段（位移不為 0）→ 不收 */
		{ 0xb1, 0, 0, 0x00000000 },	/* ldxb 4*([0]&0xf)：IP 標頭長度 */
		{ 0x48, 0, 0, 0x00000002 },	/* ldh [x+2]：UDP 目的埠 */
		{ 0x15, 0, 1, 0x00000043 },	/* 67 才收 */
		{ 0x06, 0, 0, 0x00040000 },
		{ 0x06, 0, 0, 0x00000000 },
	};
	struct sock_fprog prog = { sizeof(code) / sizeof(code[0]), code };
	int fd;

	fd = socket(AF_INET, SOCK_RAW, IPPROTO_UDP);
	if (fd < 0)
		return -1;
	if (setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, &prog, sizeof(prog)) < 0 ||
	    setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, IFNAME_BR, strlen(IFNAME_BR) + 1) < 0) {
		close(fd);
		return -1;
	}
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	return fd;
}

static void
twmod_close(void)
{
	if (twmod_fd >= 0)
		close(twmod_fd);
	twmod_fd = -1;
}

/* DHCP DISCOVER／REQUEST 而且 option 60 以 CHT- 開頭：回傳 1，並帶出 MAC 與 Vendor Class。p 從 IP 標頭開始 */
static int
twmod_parse(const unsigned char *p, int len, unsigned char *mac, char *vendor, size_t vlen)
{
	int ihl, i, is_req = 0;
	const unsigned char *d, *o, *end;
	char vc[48] = {0};

	if (len < 20 + 8 + 240)
		return 0;
	ihl = (p[0] & 0x0f) * 4;
	if (ihl < 20)
		return 0;
	d = p + ihl + 8;			/* BOOTP */
	end = p + len;
	if (d + 240 > end || d[0] != 1)		/* op = BOOTREQUEST */
		return 0;
	if (d[236] != 0x63 || d[237] != 0x82 || d[238] != 0x53 || d[239] != 0x63)
		return 0;
	for (o = d + 240; o < end && *o != 0xff; ) {
		if (*o == 0) { o++; continue; }
		if (o + 2 > end || o + 2 + o[1] > end)
			break;
		if (o[0] == 53 && o[1] >= 1 && (o[2] == 1 || o[2] == 3))
			is_req = 1;
		if (o[0] == 60) {
			int n = o[1] < (int)sizeof(vc) - 1 ? o[1] : (int)sizeof(vc) - 1;
			memcpy(vc, o + 2, n);
			vc[n] = 0;
		}
		o += 2 + o[1];
	}
	if (!is_req || strncmp(vc, "CHT-", 4) != 0)
		return 0;
	for (i = 0; vc[i]; i++)
		if ((unsigned char)vc[i] < 0x20 || (unsigned char)vc[i] > 0x7e)
			vc[i] = '?';
	memcpy(mac, d + 28, 6);
	snprintf(vendor, vlen, "%s", vc);
	return 1;
}

/* 記得的機上盒 MAC：nvram tw_mod_mac，小寫 12 位十六進位、空白分隔 */
static int
twmod_known(const char *mac12)
{
	char list[64], *p, *save = NULL;

	snprintf(list, sizeof(list), "%s", nvram_safe_get("tw_mod_mac"));
	for (p = strtok_r(list, " ", &save); p; p = strtok_r(NULL, " ", &save))
		if (strcasecmp(p, mac12) == 0)
			return 1;
	return 0;
}

static void
twmod_remember(const char *mac12)
{
	char list[64], out[64], *p, *save = NULL;
	int n = 1;

	if (twmod_known(mac12))
		return;
	snprintf(out, sizeof(out), "%s", mac12);
	snprintf(list, sizeof(list), "%s", nvram_safe_get("tw_mod_mac"));
	for (p = strtok_r(list, " ", &save); p && n < TWMOD_MAXMAC; p = strtok_r(NULL, " ", &save), n++) {
		strncat(out, " ", sizeof(out) - strlen(out) - 1);
		strncat(out, p, sizeof(out) - strlen(out) - 1);
	}
	nvram_set("tw_mod_mac", out);
}

static void
twmod_set(int port, const char *msg)
{
	logmessage("MOD", "%s", msg);
	nvram_set_int("wan_stb_x", port);
	nvram_set_int("wan_stb_iso", 1);
	nvram_set("tw_mod_auto_last", msg);
	nvram_commit();
	notify_rc(RCN_RESTART_SWITCH_VLAN);
	twmod_cool_until = time(NULL) + TWMOD_COOL;
	twmod_on_mod_at = time(NULL);
	twmod_pend_act = 0;
}

#if defined (TWMOD_ARL)
static int twmod_shared_port;	/* 已經提醒過「機上盒後面還有別的裝置」的孔 */

/* 交換器埠號 → LAN 孔（1～4），不是 LAN 孔回 0 */
static int
twmod_gsw_to_lan(int gsw)
{
	if (gsw == TW_ESW_PORT_LAN1) return 1;
	if (gsw == TW_ESW_PORT_LAN2) return 2;
	if (gsw == TW_ESW_PORT_LAN3) return 3;
	if (gsw == TW_ESW_PORT_LAN4) return 4;
	return 0;
}

/*
 * 讀交換器 MAC 表（switch dump）：
 *   *stb_ports：記得的機上盒出現在哪些 LAN 孔（位元 n = LANn）。剛換孔時舊孔的紀錄還會留 5 分鐘，
 *     只留比較新的那個（差 30 秒以上），不然要等舊的過期才會跟著改；這段時間插進舊孔的電腦會上不了網（2026-12-25 實測）
 *   *shared：2 分鐘內有「不是記得的機上盒」出現過的 LAN 孔（位元 n = LANn）；剛拔掉的舊裝置過 2 分鐘就不算
 *   *other_on：LAN 孔 other_port 上有沒有「不是記得的機上盒」的裝置；只有一台時 other_mac 是它的 MAC，不只一台時是空字串
 * 一行的格式：「138:   ---1 ----    0     2  145  58c41e734d7b     -     -」（埠 0～7 各一個字元）
 */
static int
twmod_read_arl(unsigned int *stb_ports, unsigned int *shared, int other_port, int *other_on, char *other_mac)
{
	FILE *fp;
	char line[160], g1[8], g2[8], mac[16], pm[9], *c;
	int fid, vid, age, i, lan, best = 0, stb_age[TWMOD_PORTS + 1] = {0};

	*stb_ports = 0;
	*shared = 0;
	*other_on = 0;
	fp = popen("/sbin/switch dump 2>/dev/null", "r");
	if (!fp)
		return -1;
	while (fgets(line, sizeof(line), fp)) {
		c = strchr(line, ':');
		if (!c || sscanf(c + 1, "%7s %7s %d %d %d %15s", g1, g2, &fid, &vid, &age, mac) != 6)
			continue;
		if (strlen(g1) != 4 || strlen(g2) != 4 || strlen(mac) != 12)
			continue;
		snprintf(pm, sizeof(pm), "%s%s", g1, g2);
		for (i = 0; i < 8; i++) {
			if (pm[i] != '1')
				continue;
			lan = twmod_gsw_to_lan(i);
			if (!lan)
				continue;
			if (twmod_known(mac)) {
				*stb_ports |= 1u << lan;
				if (age > stb_age[lan])
					stb_age[lan] = age;
				if (age > best)
					best = age;
				continue;
			}
			if (age >= TWMOD_FRESH)
				*shared |= 1u << lan;
			if (lan == other_port) {
				if (*other_on == 0 || strcasecmp(other_mac, mac) == 0)
					strcpy(other_mac, mac);
				else
					other_mac[0] = 0;	/* 不只一台 */
				*other_on = 1;
			}
		}
	}
	pclose(fp);
	for (i = 1; i <= TWMOD_PORTS; i++)
		if (stb_age[i] < best - TWMOD_STALE)
			*stb_ports &= ~(1u << i);
	return 0;
}

/* 同一個動作要連續兩次（間隔 30 秒）看到才做 */
static int
twmod_confirm(int act, int port)
{
	if (twmod_pend_act == act && twmod_pend_port == port)
		return 1;
	twmod_pend_act = act;
	twmod_pend_port = port;
	return 0;
}

/* 只出現在一個孔：回傳孔號；沒有或不只一個：0 */
static int
twmod_single(unsigned int ports)
{
	int i, found = 0;

	for (i = 1; i <= TWMOD_PORTS; i++) {
		if (ports & (1u << i)) {
			if (found)
				return 0;
			found = i;
		}
	}
	return found;
}

/* 機上盒接在 LANn，但同一個孔還有別的裝置：不能設成 MOD 孔。提醒一次，換孔或別的裝置離開後才會再提醒 */
static int
twmod_is_shared(int port, unsigned int shared)
{
	char msg[240];

	if (!(shared & (1u << port))) {
		twmod_shared_port = 0;
		return 0;
	}
	twmod_pend_act = 0;
	if (twmod_shared_port != port) {
		twmod_shared_port = port;
		snprintf(msg, sizeof(msg), "MOD 機上盒接在 LAN%d 後面的另一台 AP、分享器或交換器上，沒有自動設定；請把機上盒直接接到這台的 LAN 孔", port);
		logmessage("MOD", "%s", msg);
		nvram_set("tw_mod_auto_last", msg);
	}
	return 1;
}
#endif

/* watchdog 每 10 秒呼叫一次 */
void
tw_mod_check(void)
{
	unsigned char buf[1600], mac[6];
	char vendor[48], mac12[16];
	int n, cur, soft;
#if defined (TWMOD_ARL)
	char msg[200], other_mac[16] = {0};
	unsigned int ports = 0, shared = 0;
	int other_on = 0, stb;
	time_t now;
#endif

	if (!twmod_enabled()) {
		if (twmod_fd >= 0)
			twmod_close();
		if (twmod_soft_key[0])
			twmod_soft_sync(0);
		return;
	}
	soft = twmod_soft_ok();
	if (!*nvram_safe_get("tw_mod_soft"))
		nvram_set_temp("tw_mod_soft", soft ? "1" : "0");	/* 後台依這個顯示：0 不支援、1 支援、2 轉送中 */
	cur = nvram_get_int("wan_stb_x");
	if (cur < 0 || cur > TWMOD_PORTS)
		return;		/* 原始頁面設了兩個以上的孔：不動 */

	/* 1. 聽區網的 DHCP，認出新的機上盒並記住。已經有 MOD 孔也要聽：舊版韌體或手動留下的 MOD 孔
	 *    可能不是機上盒現在接的孔（12/16 CR6608 從舊版 padavan 刷過來，MOD 孔是空著的 LAN3、機上盒在 LAN1），
	 *    只在沒有 MOD 孔時聽，就永遠認不出來。接在 MOD 孔上的機上盒直接通到 WAN，它的 DHCP 不會進 br0 */
	{
		if (twmod_fd < 0)
			twmod_fd = twmod_open();
		while (twmod_fd >= 0 && (n = recv(twmod_fd, buf, sizeof(buf), 0)) > 0) {
			if (!twmod_parse(buf, n, mac, vendor, sizeof(vendor)))
				continue;
			snprintf(mac12, sizeof(mac12), "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
			if (!twmod_known(mac12)) {
				twmod_remember(mac12);
				nvram_commit();
				logmessage("MOD", "認出中華電信 MOD 機上盒（%s，%02X:%02X:%02X:%02X:%02X:%02X）%s", vendor,
					mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], soft && cur == 0 ? "" : "，找它接在哪個孔");
				twmod_tick = 2;		/* 下一次就查 MAC 表 */
			}
		}
	}

	/* WAN 孔沒插線（例如這台用 LAN 孔接在主路由器後面當交換器用）：機上盒要走的是主路由器，
	 * 在這裡設專用孔或轉送會把它送進沒接線的 WAN。已經在用的不動，WAN 線暫時鬆脫不會來回切 */
	if (cur == 0 && !nvram_get_int("link_wan") && !twmod_soft_key[0])
		return;

	/* 沒有 MOD 專用孔：只轉送機上盒就好。有專用孔時不能同時開（電視群播會從 WAN 再送進區網） */
	if (soft && cur == 0) {
		twmod_soft_sync(1);
		return;
	}
	if (twmod_soft_key[0])
		twmod_soft_sync(0);

#if defined (TWMOD_ARL)
	/* 2. 每 30 秒查 MAC 表，追蹤記得的機上盒 */
	if ((cur == 0 && !*nvram_safe_get("tw_mod_mac")) || ++twmod_tick < 3)
		return;
	twmod_tick = 0;
	now = time(NULL);
	if (now < twmod_cool_until)
		return;
	if (twmod_read_arl(&ports, &shared, cur, &other_on, other_mac) != 0)
		return;
	/* 已經有 MOD 孔、但還沒記住機上盒（例如手動設的、或舊版韌體設的）：孔上只有一台裝置就記成機上盒 */
	if (cur && !*nvram_safe_get("tw_mod_mac")) {
		if (other_on && other_mac[0]) {
			twmod_remember(other_mac);
			nvram_commit();
			logmessage("MOD", "記住 LAN%d（MOD 專用孔）上的機上盒，之後換孔、路由器重開會自動跟著", cur);
		}
		return;
	}
	stb = twmod_single(ports);
	if (!twmod_on_mod_at)
		twmod_on_mod_at = now;		/* 開機後先給 10 分鐘 */

	if (cur == 0) {
		if (stb && !twmod_is_shared(stb, shared)) {
			if (twmod_confirm(1, stb)) {
				snprintf(msg, sizeof(msg), "MOD 機上盒接在 LAN%d，自動設為 MOD 專用孔", stb);
				twmod_set(stb, msg);
			}
		} else {
			twmod_pend_act = 0;
		}
		return;
	}

	if (ports & (1u << cur)) {
		twmod_on_mod_at = now;		/* 機上盒在 MOD 孔上：正常 */
		twmod_pend_act = 0;
		return;
	}
	if (soft && ports) {
		/* 不在專用孔上（換了孔，或接到交換器後面、同時出現在別的孔）：改用只轉送機上盒 */
		if (twmod_confirm(2, 0))
			twmod_set(0, "MOD 機上盒不在專用孔上，改成只轉送機上盒：插哪個 LAN 孔、接在交換器後面都可以");
		return;
	}
	if (stb && stb != cur && !twmod_is_shared(stb, shared)) {
		if (twmod_confirm(2, stb)) {
			snprintf(msg, sizeof(msg), "MOD 機上盒從 LAN%d 換到 LAN%d，MOD 專用孔跟著改", cur, stb);
			twmod_set(stb, msg);
		}
		return;
	}
	if (other_on && now - twmod_on_mod_at >= TWMOD_ABSENT) {
		if (twmod_confirm(3, cur)) {
			snprintf(msg, sizeof(msg), "LAN%d 接了其他裝置、機上盒超過 10 分鐘沒出現在這個孔，取消 MOD 專用孔", cur);
			twmod_set(0, msg);
		}
		return;
	}
	twmod_pend_act = 0;
#endif
}

#else

void
tw_mod_check(void)
{
}

#endif
