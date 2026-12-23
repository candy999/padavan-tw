/*
 * padavan-tw：斷線自動處理（docs/WAN-BACKUP.md）
 *
 *   tw-wanbk               背景程式（watchdog 依 nvram tw_bk_enable 啟動；關掉時自己收尾並結束）
 *   tw-wanbk status-json   頁面的狀態（/tw_api.asp?q=wanbk）
 *   tw-wanbk api-set 檔案  頁面的設定（httpd 把 POST 的欄位寫成 名稱=內容，一行一個）
 *
 * 何時做什麼由 tw_wanbk_core.h 決定，這裡負責真的去做。要花時間的動作都放子行程：修網路線一個、找手機一個，
 * 兩邊不會互相等。改 WAN 一律用 notify_rc 交給 PID 1，跟使用者改設定排同一隊。
 *
 * 上網改走手機：暫存變數 tw_bk_if＝中繼介面，get_apcli_wisp_ifname() 與 reset_wan_vars() 看到它就把 WAN 當成
 * 「Wi-Fi 上網、自動取得 IP」。使用者存的上網方式、mode_x、sta_ssid 都不改，停電重開就回到原本的設定。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <ctype.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <net/if.h>
#include <arpa/inet.h>

#include <ralink_priv.h>
#include <iwlib.h>
#include <tw_ssurv.h>

#include "rc.h"
#include "switch.h"
#include "tw_wanbk_core.h"

#define LOG		"斷線處理"
#define PID_FILE	"/var/run/tw-wanbk.pid"
#define F_STATE		"/tmp/tw-wanbk.st"
#define F_REQ		"/tmp/tw-wanbk.req"
#define F_REQ2		"/tmp/tw-wanbk.req2"
#define F_PHONE		"/tmp/tw-wanbk.phone"
#define F_PROBE		"/tmp/tw-wanbk.probe"
#define F_ONU		"/tmp/tw-wanbk.onu"
#define F_PPP		"/tmp/tw-wanbk.ppp"
#define F_DHCP		"/tmp/tw-wanbk.dhcp"
#define F_IPUP		"/tmp/tw-wanbk.ipup"
#define F_DHCPS		"/tmp/tw-wanbk.dhcps"
#define F_PPPD		"/tmp/tw-bk-pppd"	/* 用別的名字執行，killall pppd 才不會殺到測試用的這個 */
#define PPP_UNIT	8
#define PPP_IF		"ppp8"
#define MAXP		8
#define NHOST		6
#define PROBE_METRIC	100
#define PHONE_METRIC	101

enum { K_NONE, K_FIND, K_TEST, K_PORT, K_PROBE, K_ONU, K_ONUTEST };
enum { J_OK, J_NONE = 10, J_JOIN, J_FAIL, J_SKIP, J_NET, J_SUBNET };

/* 給頁面看的即時狀態：背景程式每秒寫一次 F_STATE，status-json 讀 */
struct rt {
	int ver;
	pid_t pid;
	long now;
	struct wb wb;
	int kind_wire, kind_phone;
	int cur, band, rssi;		/* 用哪一支手機 */
	int testing;			/* 正在試連第幾支（從 1 起算） */
	int onu_testing;
	int onu_skip;			/* 1＝電信端有回應，2＝插座控制不到 */
	int link, has_ip;
	int na;				/* 1＝目前的上網方式用不到（Wi-Fi 上網、USB 數據機） */
	char ssid[36];
	char probe[96];
};

static struct rt R;
static struct wb_cfg C;
static volatile sig_atomic_t g_quit;

/* ---------- 小工具 ---------- */
static char *
nv_i(const char *name, int i)
{
	char k[32];

	snprintf(k, sizeof(k), "%s%d", name, i);
	return nvram_safe_get(k);
}

static void
nv_set_i(const char *name, int i, const char *v)
{
	char k[32];

	snprintf(k, sizeof(k), "%s%d", name, i);
	nvram_set(k, v);
}

static int
phones(void)
{
	int i;

	for (i = 0; i < MAXP && nv_i("tw_bk_ssid", i)[0]; i++)
		;
	return i;
}

static void
put_file(const char *path, const char *s, int mode)
{
	int fd;

	unlink(path);
	fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_TRUNC, mode);
	if (fd < 0)
		return;
	if (write(fd, s, strlen(s)) < 0)
		perror(path);
	close(fd);
}

static int
get_file(const char *path, char *b, int cap)
{
	int fd = open(path, O_RDONLY), n;

	b[0] = 0;
	if (fd < 0)
		return -1;
	n = read(fd, b, cap - 1);
	close(fd);
	b[n > 0 ? n : 0] = 0;
	return n;
}

/* 執行程式、餵輸入、收輸出，最多等 sec 秒；回傳結束碼，逾時 -1 */
static int
run_io(char *const argv[], const char *in, char *out, int cap, int sec)
{
	int pi[2], po[2], n = 0, st = -1;
	long end = uptime() + sec;
	pid_t pid;

	if (out)
		out[0] = 0;
	if (pipe(pi) < 0)
		return -1;
	if (pipe(po) < 0) {
		close(pi[0]);
		close(pi[1]);
		return -1;
	}
	pid = fork();
	if (pid == 0) {
		dup2(pi[0], 0);
		dup2(po[1], 1);
		dup2(po[1], 2);
		close(pi[0]); close(pi[1]); close(po[0]); close(po[1]);
		execvp(argv[0], argv);
		_exit(127);
	}
	close(pi[0]);
	close(po[1]);
	if (pid > 0 && in && write(pi[1], in, strlen(in)) < 0)
		perror("write");
	close(pi[1]);
	while (pid > 0) {
		struct timeval tv = { 1, 0 };
		char junk[256];
		fd_set r;
		int k;

		if (uptime() > end) {
			kill(pid, SIGKILL);
			waitpid(pid, NULL, 0);
			close(po[0]);
			return -1;
		}
		FD_ZERO(&r);
		FD_SET(po[0], &r);
		if (select(po[0] + 1, &r, NULL, NULL, &tv) <= 0)
			continue;
		if (out && n < cap - 1)
			k = read(po[0], out + n, cap - 1 - n);
		else
			k = read(po[0], junk, sizeof(junk));
		if (k <= 0)
			break;
		if (out && n < cap - 1) {
			n += k;
			out[n] = 0;
		}
	}
	close(po[0]);
	if (pid > 0 && waitpid(pid, &st, 0) == pid && WIFEXITED(st))
		return WEXITSTATUS(st);
	return -1;
}

/* 連一個外部位址（TCP），成功 1；ifname 有給就只從那個介面出去 */
static int
host_ok(int i, const char *ifname)
{
	char *a = nv_i("di_addr", i);
	int port = nvram_get_int("di_port0"), fd, ok = 0, err = 0;
	struct sockaddr_in sa;
	struct timeval tv = { 2, 0 };
	socklen_t l = sizeof(err);
	fd_set w;

	memset(&sa, 0, sizeof(sa));
	sa.sin_family = AF_INET;
	sa.sin_addr.s_addr = inet_addr_safe(a);
	if (sa.sin_addr.s_addr == INADDR_ANY || sa.sin_addr.s_addr == INADDR_NONE)
		sa.sin_addr.s_addr = inet_addr(i & 1 ? "8.8.8.8" : "1.1.1.1");
	else
		port = atoi(nv_i("di_port", i));
	sa.sin_port = htons(port > 0 && port < 65536 ? port : 53);
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0)
		return 0;
	fcntl(fd, F_SETFL, O_NONBLOCK);
	if (ifname && setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, ifname, strlen(ifname) + 1) < 0) {
		close(fd);
		return 0;
	}
	if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0)
		ok = 1;
	else if (errno == EINPROGRESS) {
		FD_ZERO(&w);
		FD_SET(fd, &w);
		if (select(fd + 1, NULL, &w, NULL, &tv) > 0 &&
		    getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &l) == 0 && !err)
			ok = 1;
	}
	close(fd);
	return ok;
}

/* 從這個介面真的能上網：連兩次、隔 5 秒都要通（每次換三個位址試） */
static int
if_inet_ok(const char *ifname)
{
	int n, k, base = (int)(uptime() % NHOST);

	for (n = 0; n < 2; n++) {
		if (n)
			sleep(5);
		for (k = 0; k < 3; k++)
			if (host_ok((base + n * 3 + k) % NHOST, ifname))
				break;
		if (k == 3)
			return 0;
	}
	return 1;
}

static void
probe_if_clean(const char *ifn, int metric)
{
	doSystem("ip route del default dev %s metric %d 2>/dev/null", ifn, metric);
	ifconfig(ifn, IFUP, "0.0.0.0", NULL);
}

enum { T_OK, T_NOIP, T_SUBNET, T_NOINET };

/* 在背景要一個 IP（固定 IP 就用設定的），只從這個介面試能不能上網，再把位址拿掉。目前的上網與 DNS 不受影響。
 * 網路線與手機可能同時在試，暫存檔依 metric 分開 */
static int
ipoe_try(const char *ifn, const char *proto, int metric)
{
	char sh[48], res[48], script[256];
	char *av[] = { "/bin/busybox", "udhcpc", "-i", (char *)ifn, "-f", "-n", "-q", "-t", "4", "-T", "3", "-s", sh, NULL };
	char b[160], ip[32] = "", nm[32] = "", gw[32] = "", out[256];
	int ok;

	if (strcmp(proto, "static") == 0) {
		snprintf(ip, sizeof(ip), "%s", nvram_safe_get("wan_ipaddr"));
		snprintf(nm, sizeof(nm), "%s", nvram_safe_get("wan_netmask"));
		snprintf(gw, sizeof(gw), "%s", nvram_safe_get("wan_gateway"));
	} else {
		snprintf(sh, sizeof(sh), F_DHCPS "%d", metric);
		snprintf(res, sizeof(res), F_DHCP "%d", metric);
		snprintf(script, sizeof(script), "#!/bin/sh\n[ \"$1\" = bound ] && echo \"$ip $subnet $router\" > %s\nexit 0\n", res);
		unlink(res);
		put_file(sh, script, 0700);
		run_io(av, NULL, out, sizeof(out), 20);
		if (get_file(res, b, sizeof(b)) <= 0 || sscanf(b, "%31s %31s %31s", ip, nm, gw) != 3)
			return T_NOIP;
	}
	if (!is_valid_ipv4(ip) || !is_valid_ipv4(nm) || !is_valid_ipv4(gw))
		return T_NOIP;
	if (is_same_subnet2(ip, nvram_safe_get("lan_ipaddr"), nm, nvram_safe_get("lan_netmask")))
		return T_SUBNET;
	if (strcmp(proto, "dhcp") != 0 && strcmp(proto, "static") != 0)
		return T_OK;	/* PPTP、L2TP：線路通了，切回去才撥 */
	set_interface_conf_int("ipv4", ifn, "rp_filter", 0);
	ifconfig(ifn, IFUP, ip, nm);
	doSystem("ip route add default via %s dev %s metric %d", gw, ifn, metric);
	ok = if_inet_ok(ifn);
	probe_if_clean(ifn, metric);
	return ok ? T_OK : T_NOINET;
}

/* 網路孔的介面名稱（上網走手機時 wan0_ifname 是中繼介面，原本的名稱由 config_apcli_wisp() 另外記著） */
static const char *
wire_if(void)
{
	const char *n = get_man_ifname(0);

	if (is_man_wisp(n))
		n = nvram_safe_get("tw_bk_wire");
	return *n ? n : IFNAME_WAN;
}

static int
wire_link(void)
{
	return get_wan_ether_link_direct(0) > 0;
}

/* ---------- 手機熱點 ---------- */
static const char *
apcli_if(int band)
{
#if BOARD_HAS_5G_RADIO
	if (band == 5)
		return IFNAME_5G_APCLI;
#endif
	return IFNAME_2G_APCLI;
}

/* 這個頻段能不能拿來接手機：Wi-Fi 開著，而且沒有在當中繼 */
static int
band_usable(int band)
{
#if BOARD_HAS_5G_RADIO
	if (band == 5)
		return get_enabled_radio_wl() && nvram_wlan_get_int(1, "mode_x") == 0 && is_interface_up(IFNAME_5G_MAIN);
#endif
	if (band != 2)
		return 0;
	return get_enabled_radio_rt() && nvram_wlan_get_int(0, "mode_x") == 0 && is_interface_up(IFNAME_2G_MAIN);
}

static int
priv_ioctl(const char *ifname, int cmd, char *data, int len)
{
	struct iwreq wrq;
	int s = socket(AF_INET, SOCK_DGRAM, 0), r;

	if (s < 0)
		return -1;
	memset(&wrq, 0, sizeof(wrq));
	strncpy(wrq.ifr_name, ifname, IFNAMSIZ - 1);
	wrq.u.data.pointer = data;
	wrq.u.data.length = len;
	r = ioctl(s, cmd, &wrq);
	close(s);
	return r < 0 ? -1 : wrq.u.data.length;
}

struct seen { int rssi, band; };

/* 掃一個頻段，把看到的登記手機記進 v[] */
static void
scan_band(int band, struct seen *v)
{
#if BOARD_HAS_5G_RADIO
	const char *ifn = band == 5 ? IFNAME_5G_MAIN : IFNAME_2G_MAIN;
#else
	const char *ifn = IFNAME_2G_MAIN;
#endif
	const int cap = 16384;
	char cmd[32] = "SiteSurvey=1", *d, *line, *nl, *end, hdr[512];
	int len, have = 0, c_ssid = -1, c_b = -1, c_sig = -1, e_ssid = -1;

	if (priv_ioctl(ifn, RTPRIV_IOCTL_SET, cmd, strlen(cmd) + 1) < 0)
		return;
	sleep(5);
	d = calloc(1, cap);
	if (!d)
		return;
	len = priv_ioctl(ifn, RTPRIV_IOCTL_GSITESURVEY, d, cap - 1);
	if (len < 0 || len > cap - 1)
		len = len < 0 ? 0 : cap - 1;
	d[len] = 0;
	end = d + len;
	for (line = d; line < end && *line; line = nl ? nl + 1 : end) {
		char ssid[80];
		int l, sh, pct, dbm, i;

		nl = strchr(line, '\n');
		l = nl ? (int)(nl - line) : (int)strlen(line);
		if (l <= 0)
			continue;
		if (!have) {
			if (l >= (int)sizeof(hdr))
				continue;
			memcpy(hdr, line, l);
			hdr[l] = 0;
			c_b = ssurv_col(hdr, "BSSID", 0);
			c_ssid = ssurv_col(hdr, "SSID", 0);
			c_sig = ssurv_col(hdr, "Sig", 1);
			if (c_b < 0 || c_ssid < 0 || c_sig < 0)
				continue;
			e_ssid = ssurv_next_col(hdr, c_ssid);
			have = 1;
			continue;
		}
		sh = ssurv_shift(line, l, c_b);
		if (sh < 0)
			continue;
		ssurv_field(line, l, c_ssid, sh ? c_b + sh : e_ssid, ssid, sizeof(ssid));
		ssurv_unhex(ssid);
		pct = c_sig + sh < l ? atoi(line + c_sig + sh) : 0;
		dbm = pct >= 100 ? -50 : pct >= 24 ? -80 + (pct - 24) * 10 / 26 : -90 + pct * 10 / 26;
		for (i = 0; i < MAXP; i++) {
			char *n = nv_i("tw_bk_ssid", i);

			if (*n && strcmp(n, ssid) == 0 && (!v[i].band || dbm > v[i].rssi)) {
				v[i].band = band;
				v[i].rssi = dbm;
			}
		}
	}
	free(d);
}

/* 找手機並接上（還沒改 WAN）。only＝只試這一支（試連），否則照名單順序；skip＝暫時跳過的 */
static int
do_find(int only, unsigned int skip, int with5)
{
	struct seen v[MAXP];
	int i, tried = 0, res = J_NONE;
	char b[64];

	memset(v, 0, sizeof(v));
	if (band_usable(2))
		scan_band(2, v);
	for (i = 0; i < MAXP; i++)
		if (v[i].band && (only < 0 ? !(skip & (1u << i)) : i == only))
			break;
	if (i == MAXP && with5 && band_usable(5))
		scan_band(5, v);

	for (i = 0; i < MAXP && tried < 2; i++) {
		int t, ok = 0, again = 0;

		if (!v[i].band || (only >= 0 ? i != only : (skip >> i) & 1))
			continue;
		tried++;
retry:
		tw_apcli_start(v[i].band == 5, nv_i("tw_bk_ssid", i), nv_i("tw_bk_psk", i));
		for (t = 0; t < 25 && ok < 3; t++) {
			sleep(1);
			ok = get_apcli_connected(apcli_if(v[i].band)) ? ok + 1 : 0;
		}
		snprintf(b, sizeof(b), "%d %d %d", i, v[i].band, v[i].rssi);
		put_file(F_PHONE, b, 0600);
		/* 驅動在密碼驗證完之前就說已連線（CR6608 實測：密碼錯時每 6 秒斷一次又重連），所以要真的拿到 IP、
		 * 真的能上網才算數，這時才去改上網的介面 */
		res = J_JOIN;
		if (ok >= 3) {
			switch (ipoe_try(apcli_if(v[i].band), "dhcp", PHONE_METRIC)) {
			case T_OK:
				return J_OK;
			case T_SUBNET:
				res = J_SUBNET;
				break;
			case T_NOINET:
				res = J_NET;
				break;
			}
		}
		tw_apcli_stop(v[i].band == 5);
		if (res == J_JOIN && !again) {	/* 密碼對時驅動的驗證握手也會偶爾失敗（CR6608 實測），整個重來一次 */
			again = 1;
			ok = 0;
			sleep(2);
			goto retry;
		}
	}
	return res;
}

/* ---------- 網路孔 ---------- */
static int
do_port(void)
{
	int i;

	phy_ports_wan_power(0);
	sleep(5);
	phy_ports_wan_power(1);
	for (i = 0; i < 8 && !wire_link(); i++)
		sleep(1);
	return J_OK;
}

/* 電信端有沒有回應 PPPoE 探詢（不登入） */
static int
pado(const char *ifn)
{
	char *av[] = { "pppoe-discovery", "-I", (char *)ifn, "-t", "2", NULL };
	char out[1024];

	run_io(av, NULL, out, sizeof(out), 16);
	return strstr(out, "Access-Concentrator") != NULL;
}

static void
probe_say(const char *s)
{
	put_file(F_PROBE, s, 0600);
}

static int
probe_pppoe(const char *ifn, int force)
{
	char *av[] = { F_PPPD, "file", "/tmp/ppp/options.bk", NULL };
	char tmp[256], b[128];
	int st = 0, i, auth, ok = 0, up = 0, mtu;
	pid_t pid;
	FILE *fp;

	if (!force && !pado(ifn)) {
		probe_say("電信端還沒有回應");
		return J_FAIL;
	}
	mkdir("/tmp/ppp", 0777);
	unlink("/tmp/ppp/options.bk");
	unlink(F_PPP);
	umask(0077);
	fp = fopen("/tmp/ppp/options.bk", "w");
	umask(0022);
	if (!fp)
		return J_FAIL;
	fprintf(fp, "noauth\nuser '%s'\n", safe_pppd_line(nvram_safe_get("wan_pppoe_username"), tmp, sizeof(tmp)));
	fprintf(fp, "password '%s'\nrefuse-eap\n", safe_pppd_line(nvram_safe_get("wan_pppoe_passwd"), tmp, sizeof(tmp)));
	auth = nvram_get_int("wan_ppp_auth");
	if (auth == 3)
		fputs("refuse-pap\nrefuse-chap\nrefuse-mschap\n", fp);
	else if (auth == 2)
		fputs("refuse-pap\nrefuse-mschap\nrefuse-mschap-v2\n", fp);
	else if (auth == 1)
		fputs("refuse-chap\nrefuse-mschap\nrefuse-mschap-v2\n", fp);
	fprintf(fp, "plugin rp-pppoe.so\nnic-%s\n", ifn);
	if (*nvram_safe_get("wan_pppoe_ac"))
		fprintf(fp, "rp_pppoe_ac '%s'\n", safe_pppd_line(nvram_safe_get("wan_pppoe_ac"), tmp, sizeof(tmp)));
	if (*nvram_safe_get("wan_pppoe_service"))
		fprintf(fp, "rp_pppoe_service '%s'\n", safe_pppd_line(nvram_safe_get("wan_pppoe_service"), tmp, sizeof(tmp)));
	mtu = nvram_get_int("wan_pppoe_mtu");
	if (mtu < 1000 || mtu > 1492)
		mtu = 1492;
	fprintf(fp, "nodetach\nmaxfail 1\nnodefaultroute\nnoipdefault\nipcp-accept-remote ipcp-accept-local\n"
		"mtu %d\nmru %d\ndefault-asyncmap\nnopcomp noaccomp\nnovj nobsdcomp nodeflate\nnomppe nomppc\n"
		"lcp-echo-interval 10\nlcp-echo-failure 3\nminunit %d\nlinkname twbk\nip-up-script %s\n",
		mtu, mtu, PPP_UNIT, F_IPUP);
	fclose(fp);
	put_file(F_IPUP, "#!/bin/sh\necho \"$1 $4 $5\" > " F_PPP "\n", 0700);
	symlink("/usr/sbin/pppd", F_PPPD);

	pid = fork();
	if (pid == 0) {
		int fd = open("/dev/null", O_RDWR);

		dup2(fd, 0);
		dup2(fd, 1);
		dup2(fd, 2);
		execv(av[0], av);
		_exit(127);
	}
	if (pid < 0)
		return J_FAIL;
	for (i = 0; i < 30; i++) {
		sleep(1);
		if (waitpid(pid, &st, WNOHANG) == pid) {
			pid = 0;
			break;
		}
		if (get_file(F_PPP, b, sizeof(b)) > 0)
			break;
	}
	if (!pid)
		probe_say(WIFEXITED(st) && WEXITSTATUS(st) == 19 ? "電信端有回應，但帳號或密碼被拒絕" : "電信端有回應，但撥號沒有成功");
	else if (i == 30)
		probe_say("電信端有回應，但撥號沒有完成");
	else {
		set_interface_conf_int("ipv4", PPP_IF, "rp_filter", 0);
		up = 1;
		ok = if_inet_ok(PPP_IF);
		probe_say(ok ? "撥號成功，可以上網" : "撥號成功，但還不能上網");
	}
	/* 正常掛斷，不然電信端會留著這條，正式撥號時被擋 */
	if (pid) {
		kill(pid, SIGTERM);
		for (i = 0; i < 8 && waitpid(pid, &st, WNOHANG) != pid; i++)
			sleep(1);
		if (i == 8) {
			kill(pid, SIGKILL);
			waitpid(pid, &st, 0);
		}
	}
	unlink("/tmp/ppp/options.bk");
	/* 撥不通（多半是帳號）下次隔久一點，不要一直撥；撥得通只是還不能上網就照常檢查 */
	return ok ? J_OK : up ? J_FAIL : J_SKIP;
}

static int
probe_ipoe(const char *ifn, const char *proto)
{
	switch (ipoe_try(ifn, proto, PROBE_METRIC)) {
	case T_OK:
		probe_say(strcmp(proto, "dhcp") && strcmp(proto, "static") ? "拿到 IP" : "拿到 IP，可以上網");
		return J_OK;
	case T_NOIP:
		probe_say("還要不到 IP");
		break;
	case T_SUBNET:
		probe_say("拿到的 IP 跟區網同一段，不能用");
		break;
	default:
		probe_say("拿到 IP，但還不能上網");
	}
	return J_FAIL;
}

static int
do_probe(int force)
{
	const char *ifn = wire_if(), *proto = nvram_safe_get("wan_proto");

	if (!wire_link()) {
		probe_say("網路孔沒有訊號");
		return J_FAIL;
	}
	if (strcmp(proto, "pppoe") == 0)
		return probe_pppoe(ifn, force);
	return probe_ipoe(ifn, proto);
}

/* ---------- ONU 的插座 ---------- */
static void
cfg_line(char *b, int cap, const char *k, const char *v)
{
	int n = strlen(b);

	n += snprintf(b + n, cap - n, "%s = \"", k);
	for (; *v && n < cap - 4; v++) {
		if (*v == '"' || *v == '\\')
			b[n++] = '\\';
		b[n++] = *v;
	}
	b[n] = 0;
	snprintf(b + n, cap - n, "\"\n");
}

/* 密碼與權杖從標準輸入給 curl，不會出現在行程列表。回傳 HTTP 狀態碼，連不上 0 */
static int
http(const char *cfg, char *body, int cap)
{
	char *av[] = { "curl", "-q", "-K", "-", "-s", "-g", "--noproxy", "*", "--connect-timeout", "5", "--max-time", "10",
		"-w", "\n%{http_code}", NULL };
	char *p;

	if (run_io(av, cfg, body, cap, 12) != 0)
		return 0;
	p = strrchr(body, '\n');
	if (!p)
		return 0;
	*p = 0;
	return atoi(p + 1);
}

static void
url_enc(const char *s, char *o, int cap)
{
	int n = 0;

	for (; *s && n < cap - 4; s++) {
		if (isalnum((unsigned char)*s) || strchr("-_.~", *s))
			o[n++] = *s;
		else
			n += sprintf(o + n, "%%%02X", (unsigned char)*s);
	}
	o[n] = 0;
}

/* 關掉、off 秒後由插座或 HA 自己打開（不靠路由器再送一次，中途離線也不會一直關著）。成功 0 */
static int
plug_cycle(int off)
{
	const char *kind = nvram_safe_get("tw_bk_onu_kind"), *host = nvram_safe_get("tw_bk_onu_host"),
		   *key = nvram_safe_get("tw_bk_onu_key");
	char cfg[1536], body[4096], v[1024], enc[800];

	if (!*host || !check_if_file_exist("/usr/bin/curl"))
		return -1;
	if (strcmp(kind, "shelly") == 0) {
		int gen2;

		cfg[0] = 0;
		snprintf(v, sizeof(v), "http://%s/shelly", host);
		cfg_line(cfg, sizeof(cfg), "url", v);
		if (http(cfg, body, sizeof(body)) != 200)
			return -1;
		gen2 = strstr(body, "\"gen\"") != NULL;
		cfg[0] = 0;
		snprintf(v, sizeof(v), gen2 ? "http://%s/rpc/Switch.Set?id=0&on=false&toggle_after=%d" : "http://%s/relay/0?turn=off&timer=%d", host, off);
		cfg_line(cfg, sizeof(cfg), "url", v);
		if (*key) {
			snprintf(v, sizeof(v), "admin:%s", key);
			cfg_line(cfg, sizeof(cfg), "user", v);
			strcat(cfg, "anyauth\n");
		}
		return http(cfg, body, sizeof(body)) == 200 && strstr(body, gen2 ? "was_on" : "ison") ? 0 : -1;
	}
	if (strcmp(kind, "tasmota") == 0) {
		char auth[900] = "";

		if (*key) {
			url_enc(key, enc, sizeof(enc));
			snprintf(auth, sizeof(auth), "user=admin&password=%s&", enc);
		}
		cfg[0] = 0;
		snprintf(v, sizeof(v), "http://%s/cm?%scmnd=Backlog%%20Power%%20Off%%3BDelay%%20%d%%3BPower%%20On", host, auth, off * 10);
		cfg_line(cfg, sizeof(cfg), "url", v);
		if (http(cfg, body, sizeof(body)) != 200 || strstr(body, "WARNING"))
			return -1;
		sleep(2);
		cfg[0] = 0;
		snprintf(v, sizeof(v), "http://%s/cm?%scmnd=Power", host, auth);
		cfg_line(cfg, sizeof(cfg), "url", v);
		return http(cfg, body, sizeof(body)) == 200 && strstr(body, "OFF") ? 0 : -1;
	}
	if (strcmp(kind, "ha") == 0) {
		int n = strlen(host);

		cfg[0] = 0;
		snprintf(v, sizeof(v), "%.*s/api/services/script/turn_on", n && host[n - 1] == '/' ? n - 1 : n, host);
		cfg_line(cfg, sizeof(cfg), "url", v);
		snprintf(v, sizeof(v), "Authorization: Bearer %s", key);
		cfg_line(cfg, sizeof(cfg), "header", v);
		cfg_line(cfg, sizeof(cfg), "header", "Content-Type: application/json");
		snprintf(v, sizeof(v), "{\"entity_id\":\"%s\"}", nvram_safe_get("tw_bk_onu_script"));
		cfg_line(cfg, sizeof(cfg), "data", v);
		return http(cfg, body, sizeof(body)) == 200 ? 0 : -1;
	}
	return -1;
}

static int
do_onu(int test)
{
	int i, was = wire_link();

	/* 電信端有回應代表 ONU 沒壞，問題在帳號或電信端，重開沒有用 */
	if (!test && was && nvram_match("wan_proto", "pppoe") && pado(wire_if()))
		return J_SKIP;
	if (plug_cycle(nvram_safe_get_int("tw_bk_onu_off", 30, 10, 120)) != 0)
		return J_FAIL;
	for (i = 0; was && i < 15; i++) {	/* 網路孔的訊號有沒有跟著斷：確認插座後面真的是 ONU */
		sleep(1);
		if (!wire_link())
			break;
	}
	put_file(F_ONU, was && i == 15 ? "nolink" : "ok", 0600);
	return J_OK;
}

/* ---------- 子行程 ---------- */
struct job { pid_t pid; int kind, arg; long end; };
static struct job JW, JP;

static void
job_start(struct job *j, int kind, int arg, unsigned int skip, int sec)
{
	pid_t pid = fork();

	if (pid == 0) {
		int r = J_FAIL;

		setpgid(0, 0);
		signal(SIGTERM, SIG_DFL);
		switch (kind) {
		case K_FIND:	r = do_find(-1, skip, arg); break;
		case K_TEST:	r = do_find(arg, 0, 1); break;
		case K_PORT:	r = do_port(); break;
		case K_PROBE:	r = do_probe(arg); break;
		case K_ONU:	r = do_onu(0); break;
		case K_ONUTEST:	r = do_onu(1); break;
		}
		_exit(r);
	}
	if (pid < 0)
		return;
	setpgid(pid, pid);
	j->pid = pid;
	j->kind = kind;
	j->arg = arg;
	j->end = uptime() + sec;
}

static void
job_kill(struct job *j)
{
	int i;

	if (j->pid <= 0)
		return;
	if (j->kind == K_PROBE && if_nametoindex(PPP_IF)) {	/* 先正常掛斷，電信端才不會留著這條 */
		doSystem("killall -q %s", "tw-bk-pppd");
		for (i = 0; i < 4 && waitpid(j->pid, NULL, WNOHANG) == 0; i++)
			sleep(1);
	}
	kill(-j->pid, SIGKILL);
	waitpid(j->pid, NULL, 0);
	if (j->kind == K_PROBE) {
		if (is_man_wisp(get_man_ifname(0)))
			probe_if_clean(wire_if(), PROBE_METRIC);
	} else if (j->kind == K_PORT)
		phy_ports_wan_power(1);
	j->pid = 0;
	j->kind = K_NONE;
}

/* 做完回傳種類並填結束碼；還在做回傳 0 */
static int
job_poll(struct job *j, int *code)
{
	int st, k = j->kind;

	if (j->pid <= 0)
		return 0;
	if (waitpid(j->pid, &st, WNOHANG) == j->pid) {
		*code = WIFEXITED(st) ? WEXITSTATUS(st) : J_FAIL;
		j->pid = 0;
		j->kind = K_NONE;
		return k;
	}
	if (uptime() > j->end) {
		job_kill(j);
		*code = J_FAIL;
		return k;
	}
	return 0;
}

/* ---------- 切換上網的介面（由 PID 1 執行） ---------- */
static void
use_phone(int band)
{
	nvram_set_temp("tw_bk_if", apcli_if(band));
	notify_rc("tw_wanbk_wan");
}

static void
use_wire(void)
{
	nvram_set_temp("tw_bk_if", "");
	notify_rc("tw_wanbk_wan");
}

static void
load_cfg(void)
{
	int off = nvram_safe_get_int("tw_bk_onu_off", 30, 10, 120), hold = nvram_get_int("tw_bk_hold");

	C.sw_wire = !nvram_match("tw_bk_sw_wire", "0");
	C.sw_phone = nvram_match("tw_bk_sw_phone", "1") && phones() > 0;
	C.sw_onu = nvram_match("tw_bk_sw_onu", "1") && nvram_match("tw_bk_onu_ok", "1");
	C.sw_boot = nvram_match("tw_bk_sw_boot", "1");
	C.phone_after = nvram_safe_get_int("tw_bk_phone_min", 1, 0, 60) * 60;
	C.hold = hold < 0 ? -1 : hold * 60;
	C.onu_after = nvram_safe_get_int("tw_bk_onu_after", 5, 2, 120) * 60;
	C.onu_len = off + nvram_safe_get_int("tw_bk_onu_wait", 10, 2, 30) * 60;
	C.onu_max = nvram_safe_get_int("tw_bk_onu_max", 3, 1, 3);
}

/* 用不到的情況：平常就用 Wi-Fi 上網或 USB 數據機 */
static int
not_applicable(void)
{
	int i;

	if (get_ap_mode() || get_usb_modem_wan(0) || nvram_match("wan_proto", "disabled"))
		return 1;
	for (i = 0; i < 2; i++) {
		int m = nvram_wlan_get_int(i, "mode_x");

		if ((m == 3 || m == 4) && nvram_wlan_get_int(i, "sta_wisp") && nvram_wlan_get(i, "sta_ssid")[0] &&
		    nvram_wlan_get_int(i, "radio_x"))
			return 1;
	}
	return 0;
}

static void
save_state(void)
{
	int fd = open(F_STATE ".new", O_WRONLY | O_CREAT | O_TRUNC, 0600);

	if (fd < 0)
		return;
	if (write(fd, &R, sizeof(R)) == (int)sizeof(R))
		rename(F_STATE ".new", F_STATE);
	close(fd);
}

static void
on_term(int sig)
{
	g_quit = 1;
}

/* 放掉手機。0＝找到一半，不知道停在哪個頻段，兩個都放掉 */
static void
phone_off(int band)
{
	if (band != 5 && (band || band_usable(2)))
		tw_apcli_stop(0);
	if (band != 2 && (band || band_usable(5)))
		tw_apcli_stop(1);
}

static void
finish(void)
{
	int finding = JP.pid > 0;

	job_kill(&JW);
	job_kill(&JP);
	if (*nvram_safe_get("tw_bk_if"))
		use_wire();
	if (R.band) {
		tw_apcli_stop(R.band == 5);
		R.band = 0;
	} else if (finding)
		phone_off(0);
}

static const char *
find_res(int code)
{
	return code == J_OK ? "ok" : code == J_JOIN ? "join" : code == J_NET ? "noinet" : code == J_SUBNET ? "subnet" : "none";
}

static void
main_loop(void)
{
	long next_chk = 0, ready_at = uptime(), ph_end = 0, assoc_at = 0, redial_until = 0, nolink_at = 0, quiet_until = 0;
	unsigned int skip = 0;
	long skip_until[MAXP];
	int dial_gap = WB_T_PROBE, fails = 0, oks = 0, main_ok = 0, ph_good = 0, seen_ok = 0, host = 0, i;

	memset(skip_until, 0, sizeof(skip_until));
	memset(&R, 0, sizeof(R));
	R.ver = 1;
	R.pid = getpid();
	wb_init(&R.wb, uptime());
	R.wb.booted = nvram_match("tw_bk_booted", "1");
	if (*nvram_safe_get("tw_bk_if")) {	/* 上一個行程當掉時正在用手機：先切回，再重新判斷 */
		R.band = strcmp(nvram_safe_get("tw_bk_if"), apcli_if(2)) ? 5 : 2;
		use_wire();
		tw_apcli_stop(R.band == 5);
		R.band = 0;
	}

	while (!g_quit && nvram_match("tw_bk_enable", "1")) {
		struct wb_in in;
		int k, code = 0, act, on_phone, st0 = R.wb.state;
		char b[160];

		sleep(1);
		load_cfg();
		memset(&in, 0, sizeof(in));
		in.now = R.now = uptime();
		R.link = in.link = wire_link();
		R.na = st0 == WB_READY && not_applicable();
		if (R.na) {
			ready_at = in.now;
			fails = main_ok = 0;
			save_state();
			continue;
		}
		on_phone = st0 == WB_UP || st0 == WB_BACK;
		R.has_ip = has_wan_ip4(0);

		/* 子行程做完了 */
		if ((k = job_poll(&JW, &code)) != 0) {
			if (k == K_PROBE) {
				in.wire_ok = code == J_OK;
				in.wire_bad = !in.wire_ok;
				dial_gap = code != J_SKIP ? WB_T_PROBE : dial_gap * 2 > 300 ? 300 : dial_gap * 2;
				if (R.wb.next_probe < in.now + dial_gap - WB_T_PROBE + 5)
					R.wb.next_probe = in.now + dial_gap - WB_T_PROBE + 5;
				get_file(F_PROBE, R.probe, sizeof(R.probe));
			} else if (k == K_PORT) {
				if (!on_phone && st0 != WB_VERIFY) {
					notify_rc("auto_wan_reconnect");
					redial_until = in.now + 10;
				} else
					R.wb.next_probe = in.now + 5;
			} else if (k == K_ONU) {
				R.onu_skip = code == J_SKIP ? 1 : code == J_OK ? 0 : 2;
				wb_onu_result(&R.wb, in.now, code == J_OK ? WB_ONU_OK : code == J_SKIP ? WB_ONU_SKIP : WB_ONU_FAIL);
				if (code == J_OK) {
					snprintf(b, sizeof(b), "%ld", (long)time(NULL));
					nvram_set("tw_bk_onu_ts", b);
				}
				logmessage(LOG, "%s", code == J_OK ? "已關掉 ONU，稍後由插座自己打開" :
					code == J_SKIP ? "電信端有回應，ONU 沒有壞，不重開（請檢查帳號或費用）" : "控制不到 ONU 的插座，稍後再試");
			} else if (k == K_ONUTEST) {
				get_file(F_ONU, b, sizeof(b));
				R.onu_testing = 0;
				nvram_set("tw_bk_onu_test", code != J_OK ? "fail" : strcmp(b, "nolink") ? "ok" : "nolink");
				nvram_set("tw_bk_onu_ok", code == J_OK ? "1" : "0");
				nvram_set("tw_bk_sw_onu", code == J_OK ? "1" : "0");
				if (code == J_OK) {
					snprintf(b, sizeof(b), "%ld", (long)time(NULL));
					nvram_set("tw_bk_onu_ts", b);
				} else
					quiet_until = 0;
				nvram_commit();
			}
		}
		if ((k = job_poll(&JP, &code)) != 0) {
			int idx = -1, band = 0, rssi = 0;

			if (code == J_FAIL)	/* 逾時被停掉 */
				phone_off(0);
			get_file(F_PHONE, b, sizeof(b));
			sscanf(b, "%d %d %d", &idx, &band, &rssi);
			if (idx < 0 || idx >= MAXP || (band != 2 && band != 5))
				code = code == J_OK ? J_FAIL : code;
			if (k == K_TEST) {
				R.testing = 0;
				nv_set_i("tw_bk_test", JP.arg, find_res(code));
				nvram_commit();
				if (code == J_OK)
					tw_apcli_stop(band == 5);
			} else if (code == J_OK) {
				in.phone_ready = 1;
				R.cur = idx;
				R.band = band;
				R.rssi = rssi;
				snprintf(R.ssid, sizeof(R.ssid), "%s", nv_i("tw_bk_ssid", idx));
			} else if ((code == J_JOIN || code == J_NET || code == J_SUBNET) && idx >= 0 && idx < MAXP) {
				logmessage(LOG, "找到「%s」但不能用：%s", nv_i("tw_bk_ssid", idx), code == J_JOIN ? "接不上，密碼不對或訊號太弱" :
					code == J_NET ? "接得上，但手機沒有網路" : "手機的網段跟區網一樣");
				nv_set_i("tw_bk_test", idx, find_res(code));
				skip_until[idx] = in.now + 120;
			}
		}
		skip = 0;
		for (i = 0; i < MAXP; i++)
			if (in.now < skip_until[i])
				skip |= 1u << i;

		/* 目前走的這條能不能連外。切換中（WAN 還沒換過去）不算 */
		if (in.now >= next_chk) {
			int right = !!is_man_wisp(get_man_ifname(0)) == !!on_phone;
			int ok = right && R.has_ip && host_ok(host, NULL);

			host = (host + 1) % NHOST;
			main_ok = ok;
			if (ok) {
				fails = 0;
				oks++;
				seen_ok = 1;
				if (on_phone)
					ph_good = 1;
			} else {
				fails++;
				oks = 0;
			}
			next_chk = uptime() + (!ok ? 5 : oks < 2 ? 3 : WB_T_PROBE);
			if (ok && quiet_until && in.now > quiet_until - C.onu_len + 45)
				quiet_until = 0;
		}
		in.main_ok = main_ok && oks >= 2;	/* 連續兩次都通才算恢復：斷斷續續時不要白切 */
		if (in.link || st0 != WB_READY)
			nolink_at = 0;
		else if (!nolink_at)
			nolink_at = in.now;
		if (nolink_at && in.now - nolink_at >= 5)
			main_ok = in.main_ok = 0;
		in.down = (fails >= NHOST || (nolink_at && in.now - nolink_at >= 5)) &&
			(seen_ok || in.now >= 120) && in.now - ready_at >= 20 && in.now >= quiet_until &&
			!nvram_match("tw_bk_pause", "1");	/* 使用者自己按中斷 */

		if (on_phone) {
			if (get_apcli_connected(apcli_if(R.band)))
				assoc_at = in.now;
			if (in.now - assoc_at >= 12) {
				in.phone_lost = 1;
				logmessage(LOG, "「%s」離開了，繼續找", R.ssid);
			} else if ((!ph_good && in.now >= ph_end) || (ph_good && fails >= NHOST)) {
				in.phone_lost = 1;
				skip_until[R.cur] = in.now + 300;
				logmessage(LOG, "「%s」接上了但不能上網%s，先換別支", R.ssid,
					get_wan_unit_value_int(0, "err") == 1 ? "（手機的網段跟區網一樣）" : "");
			}
		}

		/* 頁面的要求 */
		if (get_file(F_REQ, b, sizeof(b)) > 0 || get_file(F_REQ2, b, sizeof(b)) > 0) {	/* 一次處理一個，另一個下一秒做 */
			unlink(strncmp(b, "onutest", 7) ? F_REQ : F_REQ2);
			if (strncmp(b, "back", 4) == 0)
				in.go_back = 1;
			else if (strncmp(b, "test ", 5) == 0 && st0 == WB_READY && !JP.pid) {
				R.testing = atoi(b + 5) + 1;
				unlink(F_PHONE);
				job_start(&JP, K_TEST, atoi(b + 5), 0, 130);
			} else if (strncmp(b, "onutest", 7) == 0 && !JW.pid) {
				R.onu_testing = 1;
				quiet_until = in.now + C.onu_len;
				job_start(&JW, K_ONUTEST, 0, 0, 60);
			}
		}

		in.wire_busy = JW.pid > 0 || in.now < redial_until;
		in.phone_busy = JP.pid > 0;
		act = wb_step(&R.wb, &C, &in);

		if (st0 == WB_READY && R.wb.state == WB_SEARCH) {
			logmessage(LOG, "確認斷線（%s），開始處理", in.link ? R.has_ip ? "有 IP 但連不出去" : "沒有拿到 IP" : "網路孔沒有訊號");
			R.probe[0] = 0;
			R.onu_skip = 0;
			oks = 0;
			next_chk = in.now + 5;
		}
		if (in.phone_ready && !(act & (WB_DO_PHONE | WB_DO_CLEAN))) {	/* 剛接上就被關掉 */
			phone_off(R.band);
			R.band = 0;
		}
		if (act & (WB_DO_WIRE | WB_DO_PHONE | WB_DO_CLEAN)) {
			if (JW.kind == K_PROBE)
				job_kill(&JW);
			fails = oks = ph_good = 0;
			if (!(act & WB_DO_CLEAN))
				main_ok = 0;
			next_chk = in.now + 5;
		}
		if (act & WB_DO_PHONE) {
			assoc_at = in.now;
			ph_end = in.now + 75;
			logmessage(LOG, "改用「%s」上網（%s，%d dBm）", R.ssid, R.band == 5 ? "5G" : "2.4G", R.rssi);
			snprintf(b, sizeof(b), "%ld", (long)time(NULL));
			nv_set_i("tw_bk_ts", R.cur, b);
			nv_set_i("tw_bk_test", R.cur, "ok");
			use_phone(R.band);
		}
		if (act & WB_DO_WIRE) {
			use_wire();
			if (R.wb.state == WB_VERIFY)
				logmessage(LOG, "網路線恢復，切回網路線");
			else {
				tw_apcli_stop(R.band == 5);
				R.band = 0;
			}
		}
		if (act & WB_DO_CLEAN) {
			int band = R.band;

			if (JP.pid && JP.kind == K_FIND) {
				job_kill(&JP);
				if (!band)
					phone_off(0);
			}
			if (band)
				tw_apcli_stop(band == 5);
			R.band = 0;
			ready_at = in.now;
			logmessage(LOG, "網路線已恢復上網（斷線 %ld 分鐘）", (in.now - R.wb.down_at + 30) / 60);
			nvram_commit();		/* 上次備援、上次重開 ONU 的時間 */
		}
		if (act & WB_DO_REDIAL) {
			if (on_phone)
				job_start(&JW, K_PROBE, 1, 0, 90);
			else {
				notify_rc("auto_wan_reconnect");
				redial_until = in.now + 10;
			}
		}
		if (act & WB_DO_PORT)
			job_start(&JW, K_PORT, 0, 0, 25);
		if (act & WB_DO_ONU)
			job_start(&JW, K_ONU, 0, 0, 75);
		if (act & WB_DO_PROBE)
			job_start(&JW, K_PROBE, 0, 0, 90);
		if (act & WB_DO_SCAN) {
			unlink(F_PHONE);
			job_start(&JP, K_FIND, !!(act & WB_DO_SCAN5), skip, 220);
		}
		if (act & WB_DO_BOOT) {
			logmessage(LOG, "其他方法都沒有用，重開路由器（這次斷線只做一次）");
			nvram_set("tw_bk_booted", "1");
			nvram_commit();
			notify_rc(RCN_RESTART_REBOOT);
		}
		if (R.wb.state == WB_READY && !R.wb.booted && nvram_match("tw_bk_booted", "1")) {
			nvram_set("tw_bk_booted", "0");
			nvram_commit();
		}
		R.kind_wire = JW.kind;
		R.kind_phone = JP.kind;
		save_state();
	}
	finish();
	unlink(F_STATE);
}

/* 不用 pids()：status-json、api-set 也是同一個名字 */
static int
bk_running(void)
{
	char b[16];
	int pid = get_file(PID_FILE, b, sizeof(b)) > 0 ? atoi(b) : 0;

	return pid > 1 && kill(pid, 0) == 0 ? pid : 0;
}

/* watchdog 每 10 秒呼叫一次；關掉時背景程式自己收尾結束 */
void
tw_wanbk_check(void)
{
	if (nvram_match("tw_bk_enable", "1") && !get_ap_mode() && !bk_running())
		eval("/sbin/tw-wanbk");
}

/* ---------- 頁面 ---------- */
static void
js(const char *k, const char *v)
{
	printf("\"%s\":\"", k);
	for (; *v; v++) {
		unsigned char u = (unsigned char)*v;

		if (u == '"' || u == '\\')
			printf("\\%c", u);
		else if (u < 0x20 || u == '<' || u == '>' || u == '&')
			printf("\\u%04x", u);
		else
			putchar(u);
	}
	putchar('"');
}

static void
mins(char *b, int cap, long s)
{
	if (s < 60)
		snprintf(b, cap, "%ld 秒", s < 1 ? 1 : s);
	else
		snprintf(b, cap, "%ld 分鐘", (s + 30) / 60);
}

/* 修網路線這一行：現在在做什麼、下一步是什麼 */
static void
wire_text(char *w, int cap)
{
	const struct wb *s = &R.wb;
	long left = s->due - R.now;
	const char *next = NULL;
	char m[32];

	if (R.kind_wire == K_PORT) {
		snprintf(w, cap, "正在重開網路孔");
		return;
	}
	if (s->st[WB_ONU] == WB_S_RUN) {
		long t = R.now - s->onu_at;
		int off = nvram_safe_get_int("tw_bk_onu_off", 30, 10, 120);

		if (t < off + 5)
			snprintf(w, cap, "ONU 斷電中，%d 秒後自己打開", off);
		else
			snprintf(w, cap, "等 ONU 開機，已等 %ld 分鐘（最多 %d 分鐘）", (t - off) / 60, (C.onu_len - off) / 60);
		return;
	}
	if (s->st[WB_REDIAL] == WB_S_RUN) {
		snprintf(w, cap, "正在重新連線");
		return;
	}
	mins(m, sizeof(m), left);
	if (s->cur == WB_ONU && C.sw_onu && s->onu_n < C.onu_max)
		next = "重開 ONU";
	else if (s->cur == WB_BOOT && C.sw_boot && !s->booted && s->state == WB_SEARCH)
		next = "重開路由器";
	else if (s->cur == WB_IDLE || s->cur == WB_ONU || s->cur == WB_BOOT)
		next = C.sw_wire || C.sw_onu ? "再修一次" : NULL;
	if (R.onu_skip == 1)
		snprintf(w, cap, "電信端有回應，沒有重開 ONU，請檢查帳號或費用");
	else if (R.onu_skip == 2)
		snprintf(w, cap, "控制不到 ONU 的插座，請檢查插座");
	else if (next && s->cur == WB_IDLE)
		snprintf(w, cap, "%s後%s", m, next);
	else if (next && left > 0 && strcmp(next, "再修一次"))
		snprintf(w, cap, "%s後%s", m, next);
	else if (s->cur == WB_END)
		snprintf(w, cap, "能做的都試過了，繼續監控");
	else
		snprintf(w, cap, "還沒恢復，繼續監控");
}

static int
status_json(void)
{
	static const char *st[] = { "ready", "search", "up", "back", "verify" };
	static const char *sn[] = { "redial", "port", "onu", "reboot" };
	static const char *rs[] = { "", "run", "fail", "ok", "skip" };
	int fd, i, n = phones(), f, on = nvram_match("tw_bk_enable", "1"), hold = nvram_get_int("tw_bk_hold");
	char w[160];

	memset(&R, 0, sizeof(R));
	R.wb.cur = WB_END;
	fd = open(F_STATE, O_RDONLY);
	if (fd >= 0) {
		struct rt t;

		if (on && read(fd, &t, sizeof(t)) == (int)sizeof(t) && t.ver == 1 && uptime() - t.now < 60)
			R = t;
		close(fd);
	}
	load_cfg();
	printf("{\"available\":true,\"ok\":true,\"on\":%s,\"na\":%d,\"state\":\"%s\",\"hold_min\":%d,\"phone_min\":%d,",
		on ? "true" : "false", on ? R.na : not_applicable(), st[R.wb.state], hold, C.phone_after / 60);
	printf("\"sw\":{\"wire\":%s,\"phone\":%s,\"onu\":%s,\"reboot\":%s},\"testing\":%d,\"list\":[",
		C.sw_wire ? "true" : "false", C.sw_phone ? "true" : "false", C.sw_onu ? "true" : "false", C.sw_boot ? "true" : "false", R.testing);
	for (i = 0; i < n; i++) {
		printf("%s{", i ? "," : "");
		js("ssid", nv_i("tw_bk_ssid", i));
		putchar(',');
		js("test", nv_i("tw_bk_test", i));
		printf(",\"last_ts\":%ld}", atol(nv_i("tw_bk_ts", i)));
	}
	printf("],\"onu\":{");
	js("kind", nvram_safe_get("tw_bk_onu_kind"));
	putchar(',');
	js("host", nvram_safe_get("tw_bk_onu_host"));
	putchar(',');
	js("script", nvram_safe_get("tw_bk_onu_script"));
	putchar(',');
	js("test", R.onu_testing ? "run" : nvram_safe_get("tw_bk_onu_test"));
	printf(",\"key\":%s,\"ok\":%s,\"after\":%d,\"off\":%d,\"wait\":%d,\"max\":%d,\"last_ts\":%ld}",
		*nvram_safe_get("tw_bk_onu_key") ? "true" : "false", nvram_match("tw_bk_onu_ok", "1") ? "true" : "false", C.onu_after / 60, nvram_safe_get_int("tw_bk_onu_off", 30, 10, 120),
		nvram_safe_get_int("tw_bk_onu_wait", 10, 2, 30), C.onu_max, atol(nvram_safe_get("tw_bk_onu_ts")));
	if (R.wb.state != WB_READY) {
		long left = R.wb.used_at + C.hold - R.now;

		if (left < R.wb.block_until - R.now)
			left = R.wb.block_until - R.now;
		putchar(',');
		js("cur", R.wb.state != WB_SEARCH ? R.ssid : "");
		printf(",\"band\":%d,\"rssi\":%d,\"used_s\":%ld,\"tries\":%d,\"back_s\":%ld,\"wire\":{", R.band, R.rssi,
			R.wb.state != WB_SEARCH ? R.now - R.wb.used_at : 0, R.wb.scans, C.hold < 0 ? -1 : left > 0 ? left : 0);
		wire_text(w, sizeof(w));
		js("why", w);
		putchar(',');
		if (R.wb.state == WB_SEARCH)
			js("probe", !R.link ? "網路孔沒有訊號" : R.has_ip ? "有 IP，但還不能上網" :
				nvram_match("wan_proto", "pppoe") ? "正在撥號，還沒有成功" : "還要不到 IP");
		else
			js("probe", R.kind_wire == K_PROBE ? "正在測網路線" : *R.probe ? R.probe : "等下一次檢查");
		f = R.wb.state == WB_SEARCH || R.kind_wire == K_PROBE ? 0 : (int)(R.wb.next_probe - R.now);
		printf(",\"next_s\":%d,\"down_s\":%ld,\"steps\":[", f > 0 ? f : 0, R.now - R.wb.down_at);
		for (i = f = 0; i < WB_NSTEP; i++)
			if (R.wb.st[i] != WB_S_NONE && R.wb.st[i] != WB_S_SKIP)
				printf("%s[\"%s\",\"%s\"]", f++ ? "," : "", sn[i], rs[R.wb.st[i]]);
		printf("]}");
	}
	printf("}\n");
	return 0;
}

static int
api_err(const char *msg)
{
	printf("{\"ok\":0,");
	js("msg", msg);
	printf("}\n");
	return 0;
}

struct kv { char *k, *v; };

static const char *
arg(struct kv *a, int n, const char *k)
{
	int i;

	for (i = 0; i < n; i++)
		if (strcmp(a[i].k, k) == 0)
			return a[i].v;
	return "";
}

static int
printable(const char *s, int ascii)
{
	for (; *s; s++)
		if ((unsigned char)*s < 0x20 || *s == 0x7f || (ascii && (unsigned char)*s > 0x7e))
			return 0;
	return 1;
}

static void
phone_move(int from, int to)
{
	static const char *nm[] = { "tw_bk_ssid", "tw_bk_psk", "tw_bk_test", "tw_bk_ts" };
	unsigned int i;

	for (i = 0; i < 4; i++) {
		char a[256], b[256];

		snprintf(a, sizeof(a), "%s", nv_i(nm[i], from));
		snprintf(b, sizeof(b), "%s", nv_i(nm[i], to));
		nv_set_i(nm[i], to, a);
		nv_set_i(nm[i], from, b);
	}
}

static int
host_valid(const char *h, int ha)
{
	int p;

	if (!ha)
		return strspn(h, "0123456789.") == strlen(h) && strlen(h) < 16 && is_valid_ipv4(h);
	if (strncmp(h, "http://", 7) == 0)
		h += 7;
	else if (strncmp(h, "https://", 8) == 0)
		h += 8;
	else
		return 0;
	p = strspn(h, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-");
	if (!p)
		return 0;
	h += p;
	if (*h == ':') {
		p = strspn(++h, "0123456789");
		if (!p || p > 5)
			return 0;
		h += p;
	}
	return !*h || strcmp(h, "/") == 0;
}

static int
api_set(const char *file)
{
	static char buf[4096];
	struct kv a[24];
	int n = 0, i, cnt = phones(), busy = 0, ha;
	const char *act, *v, *p;
	char *q, b[32];

	i = get_file(file, buf, sizeof(buf));
	unlink(file);
	if (i <= 0)
		return api_err("沒有收到設定");
	for (q = strtok(buf, "\n"); q && n < 24; q = strtok(NULL, "\n")) {
		char *e = strchr(q, '=');

		if (!e)
			continue;
		*e = 0;
		a[n].k = q;
		a[n++].v = e + 1;
	}
	act = arg(a, n, "act");
	i = atoi(arg(a, n, "i"));
	{
		struct rt t;
		int fd = open(F_STATE, O_RDONLY);

		if (fd >= 0) {
			if (read(fd, &t, sizeof(t)) == (int)sizeof(t))
				busy = t.wb.state != WB_READY || t.kind_phone;
			close(fd);
		}
	}
	if (strcmp(act, "test") && strcmp(act, "wire") && strcmp(act, "onutest") && strcmp(act, "hold") && strcmp(act, "sw") &&
	    strcmp(act, "on") && strcmp(act, "off") && strcmp(act, "add") && strcmp(act, "edit") && strcmp(act, "del") &&
	    strcmp(act, "up") && strcmp(act, "onu"))
		return api_err("不認得的動作");

	if (strcmp(act, "on") == 0 || strcmp(act, "off") == 0) {
		nvram_set("tw_bk_enable", act[1] == 'n' ? "1" : "0");
		nvram_commit();		/* watchdog 每 10 秒看一次，會把背景程式帶起來 */
	} else if (strcmp(act, "sw") == 0) {
		static const char *kk[] = { "wire", "phone", "onu", "reboot" }, *nn[] = { "tw_bk_sw_wire", "tw_bk_sw_phone", "tw_bk_sw_onu", "tw_bk_sw_boot" };
		int on = arg(a, n, "on")[0] == '1';

		v = arg(a, n, "k");
		for (i = 0; i < 4 && strcmp(v, kk[i]); i++)
			;
		if (i == 4)
			return api_err("不認得的開關");
		if (on && i == 1 && !cnt)
			return api_err("請先登記一支手機");
		if (on && i == 2 && !nvram_match("tw_bk_onu_ok", "1"))
			return api_err("請先設定插座並測試成功");
		nvram_set(nn[i], on ? "1" : "0");
		nvram_commit();
	} else if (strcmp(act, "hold") == 0) {
		i = atoi(arg(a, n, "min"));
		nvram_set_int("tw_bk_hold", i < 0 ? -1 : i > 1440 ? 1440 : i);
		nvram_commit();
	} else if (strcmp(act, "add") == 0 || strcmp(act, "edit") == 0) {
		int edit = act[0] == 'e';

		v = arg(a, n, "ssid");
		p = arg(a, n, "psk");
		if (edit ? i < 0 || i >= cnt : cnt >= MAXP)
			return api_err(edit ? "找不到這支手機" : "最多登記 8 支手機");
		if (edit && busy)
			return api_err("正在使用或尋找手機，等網路線恢復再改");
		if (!*v || strlen(v) > 32 || !printable(v, 0))
			return api_err("熱點名稱不對（最多 32 個英文字，中文約 10 個字）");
		if ((*p || !edit) && (strlen(p) < 8 || strlen(p) > 63 || !printable(p, 1)))
			return api_err("密碼要 8 到 63 個英文字母、數字或符號");
		if (!edit)
			i = cnt;
		for (n = 0; n < cnt; n++)
			if (n != i && strcmp(nv_i("tw_bk_ssid", n), v) == 0)
				return api_err("這個名稱已經登記過了");
		nv_set_i("tw_bk_ssid", i, v);
		if (*p)
			nv_set_i("tw_bk_psk", i, p);
		nv_set_i("tw_bk_test", i, "");
		if (!edit) {
			nv_set_i("tw_bk_ts", i, "");
			if (!cnt)
				nvram_set("tw_bk_sw_phone", "1");
		}
		nvram_commit();
	} else if (strcmp(act, "del") == 0 || strcmp(act, "up") == 0) {
		if (i < 0 || i >= cnt || (act[0] == 'u' && i == 0))
			return api_err("找不到這支手機");
		if (busy)
			return api_err("正在使用或尋找手機，等網路線恢復再改");
		if (act[0] == 'u')
			phone_move(i, i - 1);
		else {
			for (; i < cnt - 1; i++)
				phone_move(i + 1, i);
			nv_set_i("tw_bk_ssid", i, "");
			nv_set_i("tw_bk_psk", i, "");
			nv_set_i("tw_bk_test", i, "");
			nv_set_i("tw_bk_ts", i, "");
			if (!i)
				nvram_set("tw_bk_sw_phone", "0");
		}
		nvram_commit();
	} else if (strcmp(act, "onu") == 0) {
		v = arg(a, n, "kind");
		ha = strcmp(v, "ha") == 0;
		if (!ha && strcmp(v, "shelly") && strcmp(v, "tasmota"))
			return api_err("請選插座的種類");
		if (!host_valid(arg(a, n, "host"), ha))
			return api_err(ha ? "網址要像 http://192.168.2.60:8123" : "請輸入插座的 IP");
		p = arg(a, n, "script");
		if (ha && (strncmp(p, "script.", 7) || !p[7] || strspn(p + 7, "abcdefghijklmnopqrstuvwxyz0123456789_") != strlen(p + 7)))
			return api_err("腳本名稱要像 script.reboot_onu");
		p = arg(a, n, "key");
		if (strlen(p) > 255 || !printable(p, 1))
			return api_err("密碼或權杖不對");
		if (ha && !*p && !(nvram_match("tw_bk_onu_kind", "ha") && *nvram_safe_get("tw_bk_onu_key")))
			return api_err("請貼上存取權杖");
		if (*p || !nvram_match("tw_bk_onu_kind", (char *)v))
			nvram_set("tw_bk_onu_key", p);
		nvram_set("tw_bk_onu_kind", v);
		nvram_set("tw_bk_onu_host", arg(a, n, "host"));
		nvram_set("tw_bk_onu_script", ha ? arg(a, n, "script") : "");
		i = atoi(arg(a, n, "after"));
		nvram_set_int("tw_bk_onu_after", i < 2 || i > 120 ? 5 : i);
		i = atoi(arg(a, n, "max"));
		nvram_set_int("tw_bk_onu_max", i < 1 || i > 3 ? 3 : i);
		nvram_set("tw_bk_onu_ok", "0");
		nvram_set("tw_bk_onu_test", "");
		nvram_set("tw_bk_sw_onu", "0");
		nvram_commit();
	} else {	/* 交給背景程式做 */
		if (!nvram_match("tw_bk_enable", "1") || !bk_running())
			return api_err("背景程式還沒啟動，10 秒後再試");
		if (act[0] == 't') {
			if (i < 0 || i >= cnt)
				return api_err("找不到這支手機");
			if (busy)
				return api_err("正在找手機，等一下再試");
			snprintf(b, sizeof(b), "test %d", i);
			put_file(F_REQ, b, 0600);
		} else
			put_file(act[0] == 'w' ? F_REQ : F_REQ2, act[0] == 'w' ? "back" : "onutest", 0600);
	}
	printf("{\"ok\":1}\n");
	return 0;
}

int
tw_wanbk_main(int argc, char **argv)
{
	FILE *fp;

	if (argc > 1 && strcmp(argv[1], "status-json") == 0)
		return status_json();
	if (argc > 2 && strcmp(argv[1], "api-set") == 0)
		return api_set(argv[2]);

	signal(SIGTERM, on_term);
	signal(SIGINT, on_term);
	signal(SIGHUP, SIG_IGN);
	signal(SIGPIPE, SIG_IGN);
	signal(SIGCHLD, SIG_DFL);
	if (daemon(0, 0) < 0)
		return 1;
	fp = fopen(PID_FILE, "w");
	if (fp) {
		fprintf(fp, "%d", getpid());
		fclose(fp);
	}
	main_loop();
	unlink(PID_FILE);
	return 0;
}
