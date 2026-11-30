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

#define TW_DEFAULTS_VER_NOW	2	/* 跟 defaults.c 的 tw_defaults_ver 一致 */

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
	/* 硬體 NAT 只卸載有線：Wi-Fi 卸載時，網際網路下載到 Wi-Fi 裝置會掉封包，100 kB 卡 28～60 秒；
	 * D3 實測開／關／開對照：開著約一半卡住、關掉 12 次 0 次（2026-12-01，docs/WIFI-STABILITY.md） */
	{ "hw_nat_mode", "1", "2", "硬體 NAT 改成只卸載有線（Wi-Fi 卸載會讓下載卡住）" },
	/* 上游留下的 NTP 預設（中國阿里雲、HE 的 IPv6 位址）換成台灣國家時間與頻率標準實驗室 */
	{ "ntp_server0", "ntp1.aliyun.com", DEF_NTP_SERVER0, "NTP 伺服器換成台灣的 time.stdtime.gov.tw" },
	{ "ntp_server1", "2001:470:0:50::2", DEF_NTP_SERVER1, "第二台 NTP 伺服器換成 tock.stdtime.gov.tw" },
	{ NULL, NULL, NULL, NULL }
};

static const struct {
	int ver;
	const struct tw_mig *tab;
} tw_mig_all[] = {
	{ 1, tw_mig_v1 },
	{ 2, tw_mig_v2 },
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
	snprintf(buf, sizeof(buf), "%d", TW_DEFAULTS_VER_NOW);
	nvram_set("tw_defaults_ver", buf);
	return n + 1;	/* 版本號也改了，要存進 Flash */
}

void
tw_migrate_log(void)
{
	int i;

	for (i = 0; i < g_ndone; i++)
		logmessage("padavan-tw", "升級：%s（%s %s→%s）", (char *)g_done[i]->why, (char *)g_done[i]->name,
			(char *)g_done[i]->old_val, (char *)g_done[i]->new_val);
	g_ndone = 0;
}
