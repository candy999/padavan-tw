/*
 * padavan-tw：升級時把「還是舊出廠預設值」的設定換成新的預設（每個版本每台只做一次）
 *
 * nvram_restore_defaults() 只補不存在的鍵，已經存在的舊預設值不會變；有實測證據、而且
 * 不會讓使用者覺得少了功能的穩定性設定，才放進下面的表。
 * 條件：不是整份回復出廠；升級前的 tw_defaults_ver（沒有＝0）比表的版本小才套用，套完寫成最新版本。
 * 限制：分不出「使用者刻意設成舊值」和「舊預設剛好是這個值」，所以只放證據強的項目，Release 說明要寫。
 */
#include <stdio.h>
#include <string.h>

#include "rc.h"

#define TW_DEFAULTS_VER_NOW	6	/* 跟 defaults.c 的 tw_defaults_ver 一致 */

struct tw_mig {
	const char *name;
	const char *old_val;
	const char *new_val;
	const char *why;
};

static const struct tw_mig tw_mig_v1[] = {
	/* 5G Greenfield 關：D3 兩晚 15 輪，開著 5 輪 1 次斷線、關閉 5 輪 0 次（docs/WIFI-STABILITY.md） */
	{ "wl_HT_OpMode", "1", "0", "5G Greenfield 改成關閉（實測較穩）" },
	/* 2.4G 跟著關：預設 g/n 模式下驅動本來就寫 0，只有改成純 N 時才有差 */
	{ "rt_HT_OpMode", "1", "0", "2.4G Greenfield 改成關閉" },
	{ NULL, NULL, NULL, NULL }
};

static const struct tw_mig tw_mig_v2[] = {
	/* 原本這裡把 hw_nat_mode 1→2（只卸載有線，繞開 Wi-Fi 下載卡住）。根本原因找到並修好之後（硬體 NAT 表 4K），
	 * 第 3 版改回 1；這裡拿掉，免得從更舊的版本升級時先改成 2 又改回 1 */
	/* 上游留下的 NTP 預設（中國阿里雲、HE 的 IPv6 位址）換成台灣國家時間與頻率標準實驗室 */
	{ "ntp_server0", "ntp1.aliyun.com", DEF_NTP_SERVER0, "NTP 伺服器換成台灣的 time.stdtime.gov.tw" },
	{ "ntp_server1", "2001:470:0:50::2", DEF_NTP_SERVER1, "第二台 NTP 伺服器換成 tock.stdtime.gov.tw" },
	{ NULL, NULL, NULL, NULL }
};

static const struct tw_mig tw_mig_v3[] = {
	/* 硬體 NAT 改回有線與 Wi-Fi 都卸載：Wi-Fi 下載卡住的根本原因是硬體 NAT 表 16K、交回 CPU 的條目編號只有 12 位元，
	 * 表改成 4K 並鎖死後，D3 Wi-Fi 卸載開著 30 分鐘 165 次＋25 分鐘 294 次下載 0 次卡住（2026-12-01，docs/WIFI-STABILITY.md）。
	 * 預設以效能為準（使用者決定）；分不出刻意選 2 和 v2026.12.01 改的，一律改回 1 */
	{ "hw_nat_mode", "2", "1", "硬體 NAT 改回卸載有線與 Wi-Fi（Wi-Fi 下載卡住的根本原因已修正）" },
	/* 2.4G 改成 40 MHz：使用者決定（都很壅擠，硬擠還是比較快）。舊預設 20 MHz 一律換掉 */
	{ "rt_HT_BW", "0", "1", "2.4G 頻寬改成 40 MHz" },
	{ NULL, NULL, NULL, NULL }
};

static const struct tw_mig tw_mig_v4[] = {
	/* 量延遲／偵測連外的目標不綁中華電信：換別家業者時，HiNet DNS 的延遲會包含跨業者的路徑，不代表自己的線路 */
	{ "twq_reflectors", "1.1.1.1 168.95.1.1 101.101.101.101", "gw 1.1.1.1 8.8.8.8 101.101.101.101", "封包排序量延遲的目標改成業者閘道＋Cloudflare＋Google＋TWNIC" },
	{ "di_addr0", "168.95.1.1", "1.1.1.1", "連外偵測的第一個目標改成 Cloudflare 1.1.1.1" },
	{ NULL, NULL, NULL, NULL }
};

static const struct tw_mig tw_mig_v5[] = {
	/* 從上游 Padavan 升級上來的機器，連外偵測還是上游的中國大陸目標（114DNS、騰訊 14.17.42.40:80），
	 * padavan-tw 建立時改了出廠預設卻沒有遷移；換成跟出廠預設一樣（第 2 個的連接埠在下面一起改成 53） */
	{ "di_addr0", "114.114.114.114", "1.1.1.1", "連外偵測的第一個目標從 114DNS 改成 Cloudflare 1.1.1.1" },
	{ "di_addr2", "14.17.42.40", "101.101.101.101", "連外偵測的第三個目標從騰訊改成 TWNIC 101.101.101.101" },
	{ NULL, NULL, NULL, NULL }
};

static const struct tw_mig tw_mig_v6[] = {
	/* 從別的 Padavan 刷過來會沿用簡體介面（2026-12-23 小米 Mini 遇到）；要用簡體的，換一次之後可以再選回來 */
	{ "preferred_lang", "CN", "TW", "後台語言從簡體中文改成繁體中文" },
	{ NULL, NULL, NULL, NULL }
};

static const struct {
	int ver;
	const struct tw_mig *tab;
} tw_mig_all[] = {
	{ 1, tw_mig_v1 },
	{ 2, tw_mig_v2 },
	{ 3, tw_mig_v3 },
	{ 4, tw_mig_v4 },
	{ 5, tw_mig_v5 },
	{ 6, tw_mig_v6 },
};

/* 這時 syslogd 還沒啟動，先記下來，start_logger() 之後由 tw_migrate_log() 寫進系統記錄 */
static const struct tw_mig *g_done[16];
static int g_ndone;

/* old_ver：升級前的 tw_defaults_ver（沒有＝0；整份回復出廠時傳最新版本、什麼都不做）
 * 回傳改了幾項（有改就要 commit） */
int
tw_migrate_defaults(int old_ver)
{
	const struct tw_mig *m;
	char buf[8];
	int i, n = 0;

	if (old_ver >= TW_DEFAULTS_VER_NOW)
		return 0;
	for (i = 0; i < (int)(sizeof(tw_mig_all) / sizeof(tw_mig_all[0])); i++) {
		if (old_ver >= tw_mig_all[i].ver)
			continue;
		for (m = tw_mig_all[i].tab; m->name; m++) {
			if (!nvram_match((char *)m->name, (char *)m->old_val))
				continue;
			nvram_set(m->name, m->new_val);
			if (g_ndone < (int)(sizeof(g_done) / sizeof(g_done[0])))
				g_done[g_ndone++] = m;
			n++;
		}
	}
	/* 第 5 版：騰訊那個目標用的是 80 埠，換成 TWNIC 之後要改回 DNS 的 53（TWNIC 沒有開 80） */
	if (old_ver < 5 && nvram_match("di_addr2", "101.101.101.101") && nvram_match("di_port2", "80")) {
		nvram_set("di_port2", "53");
		n++;
	}
	snprintf(buf, sizeof(buf), "%d", TW_DEFAULTS_VER_NOW);
	nvram_set("tw_defaults_ver", buf);
	return n + 1;	/* 版本號也改了，要存進 Flash */
}

/*
 * padavan-tw：鎖定的穩定性設定（2026-12-01 使用者決定）。每次開機都套用，後台不給改；
 * 用 SSH 或還原舊設定檔改掉的，下次開機改回來。讀設定的程式也直接用鎖定值（ralink.c、tw_wdt.c、net.c），
 * 所以開機前就算被改掉也不會生效。
 */
static const struct {
	const char *name;
	const char *val;
	const char *why;
} tw_lock_tab[] = {
	/* D3 兩晚 15 輪：5G 開 Greenfield 5 輪 1 次斷線、關閉 5 輪 0 次（docs/WIFI-STABILITY.md） */
	{ "wl_HT_OpMode", "0", "5G Greenfield 鎖定關閉" },
	{ "rt_HT_OpMode", "0", "2.4G Greenfield 鎖定關閉" },
	/* 系統卡死 60 秒自動重開（tw_wdt.c）；刷機時由刷機流程自己停 */
	{ "watchdog_cpu", "1", "硬體看門狗鎖定開啟" },
	{ NULL, NULL, NULL }
};

static char g_lockmsg[8][128];
static int g_nlock;

static void
tw_lock_note(const char *why, const char *name, const char *old_val, const char *new_val)
{
	if (g_nlock < (int)(sizeof(g_lockmsg) / sizeof(g_lockmsg[0])))
		snprintf(g_lockmsg[g_nlock++], sizeof(g_lockmsg[0]), "%s（%s %s→%s）", why, name, old_val, new_val);
}

/* 回傳改了幾項（有改就要 commit） */
int
tw_lock_apply(void)
{
	char buf[16];
	const char *v;
	int i, n = 0;

	for (i = 0; tw_lock_tab[i].name; i++) {
		if (nvram_match((char *)tw_lock_tab[i].name, (char *)tw_lock_tab[i].val))
			continue;
		v = nvram_safe_get((char *)tw_lock_tab[i].name);
		tw_lock_note(tw_lock_tab[i].why, tw_lock_tab[i].name, (*v) ? v : "（空）", tw_lock_tab[i].val);
		nvram_set(tw_lock_tab[i].name, tw_lock_tab[i].val);
		n++;
	}
	/* 連線追蹤上限：只能調高。壓測時表滿了會整台卡住（v2026.11.27 的負載保護） */
	if (nvram_get_int("nf_max_conn") < TW_NF_CONN_MIN) {
		v = nvram_safe_get("nf_max_conn");
		snprintf(buf, sizeof(buf), "%d", TW_NF_CONN_MIN);
		tw_lock_note("連線追蹤上限不得低於出廠值", "nf_max_conn", (*v) ? v : "（空）", buf);
		nvram_set("nf_max_conn", buf);
		n++;
	}
	return n;
}

void
tw_migrate_log(void)
{
	int i;

	for (i = 0; i < g_ndone; i++)
		logmessage("padavan-tw", "升級：%s（%s %s→%s）", (char *)g_done[i]->why, (char *)g_done[i]->name,
			(char *)g_done[i]->old_val, (char *)g_done[i]->new_val);
	g_ndone = 0;
	for (i = 0; i < g_nlock; i++)
		logmessage("padavan-tw", "鎖定：%s", g_lockmsg[i]);
	g_nlock = 0;
}
