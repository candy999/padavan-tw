/*
 * padavan-tw：自動超頻（tw-oc）的使用者空間部分。設計見 docs/AUTO-OC.md。
 *
 * 核心（arch/mips/ralink/tw-oc.c）負責開機很早的「這次用哪個頻率」，靠一頁保留記憶體（/proc/tw_oc）跟這裡交接：
 * 熱重開機時記憶體內容還在，斷電後是亂的（核心認不出簽章就當冷開機，一律用基準 1000 MHz）。
 *
 * 規則（最後計畫）：
 *   - 基準 1000 MHz 也是下限，冷開機直接用 1000；校準過、高於 1000 的機器冷開機後熱重開一次套用目標頻率。
 *   - 一級＝PLL 的一個倍頻（40 MHz 晶振 20 MHz、25 MHz 晶振 25 MHz），沒有人為上限。
 *   - 校準：從 1000 往上一級一級試，每級熱重開進「校準模式」（精簡開機：不掛 rwfs、不跑自訂腳本、黑潮不啟動），
 *     熱機 3 分鐘＋壓力測試與驗算 10 分鐘。第一個出問題的頻率 F：算錯 → 候選 F−1 級；當機 → 候選 F−2 級。
 *     候選確認 1 小時：算錯再降 1 級、當機再降 2 級，最低 1000。
 *     校準期間不寫 Flash（核心直接擋住 MTD 寫入），進度只放保留頁；最後回到 1000 MHz 才寫 nvram。
 *     例外：每一級熱重開去試下一個頻率之前，在剛通過測試的頻率（或基準頻率）短暫解鎖，把進度記到 nvram 的 tw_oc_cald。
 *     頻率太高時 CPU 整個停住、看門狗也跟著停（CR6608 實測 1120 MHz），只能拔電；冷開機後靠這份紀錄知道是哪一級，
 *     記成當機、降兩級自動繼續確認（cal_resume_after_power）。
 *   - 日常：每 10 分鐘背景驗算一次（低優先權、約 4 秒），算錯一次降 1 級；開機 10 分鐘內連續當機 2 次降 2 級；
 *     斷電冷開機不算當機，除非是在換頻率後 10 分鐘內。只往下降，不會自己往上；要重新找頻率請按「再次完整測試」。
 *
 *   tw-oc status-json        網頁用的狀態（tw_api.asp?q=cpuoc）
 *   tw-oc api-start [quick]  網頁按「開始」：背景執行 start，馬上回 JSON
 *   tw-oc api-cancel         網頁按「取消」
 *   tw-oc start [--quick] [--inject calc@1060,crash@1080]   開始校準（--inject 只給實機測試狀態機用）
 *   tw-oc cancel             同 api-cancel
 *   tw-oc bgcheck [inject]   背景驗算一次（rc watchdog 每 10 分鐘叫；inject＝假裝算錯，測試用）
 *   tw-oc calrun             校準模式開機後由 init 啟動，跑這一級的測試然後熱重開
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <sys/file.h>
#include <sys/klog.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "rc.h"

#define OC_PROC		"/proc/tw_oc"
#define OC_DIR		"/tmp/tw_oc"
#define OC_CAL_FLAG	OC_DIR "/cal"		/* 這次是校準模式開機（看門狗、定時重開、LAN 自我修復看這個） */
#define OC_CANCEL	OC_DIR "/cancel"	/* 使用者按了取消 */
#define OC_START_JSON	OC_DIR "/start.json"	/* 開始前的檢查進度 */
#define OC_TEST_JSON	OC_DIR "/test.json"	/* tw-octest 每 2 秒寫的狀態 */
#define OC_BG_JSON	OC_DIR "/bg.json"	/* 上次背景驗算結果 */
#define OC_EARLY_LOG	OC_DIR "/early.log"	/* syslogd 起來之前的紀錄 */
#define OC_NOPAGE	OC_DIR "/nopage"	/* 保留頁熱重開後沒有留下來：這台暫時不能超頻 */
#define OC_LOCK		OC_DIR "/lock"
#define OC_OCTEST	"/sbin/tw-octest"
#define OC_LOG		"自動超頻"

#define OC_UP_WARM	180	/* 每級熱機 */
#define OC_UP_DUR	600	/* 每級壓力測試與驗算 */
#define OC_CF_DUR	3600	/* 候選確認 */
#define OC_Q_WARM	30	/* --quick（實機測試狀態機用） */
#define OC_Q_UP		90
#define OC_Q_CF		240
#define OC_GOOD_UP	600	/* 開機 10 分鐘內當機才算「開機後當機」 */
#define OC_BG_EVERY	600	/* 背景驗算間隔 */
#define OC_DOWN_MAX	8	/* 降頻紀錄最多留幾筆 */

struct oc_info {
	int enabled, usable, xtal, step, base, max, applied, cpu, cold, locked, wdt_early;
	int tries, max_tries, target, boot_count;
	char reason[32], state[16], purpose[16], fail[16];
	char data[4100];
};

static int oc_early;	/* 1＝init 早期（syslogd 還沒起來，紀錄先寫檔） */

/* ---------- 小工具 ---------- */

static void oc_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void oc_log(const char *fmt, ...)
{
	char msg[512];
	va_list ap;
	FILE *fp;

	va_start(ap, fmt);
	vsnprintf(msg, sizeof(msg), fmt, ap);
	va_end(ap);
	if (oc_early) {
		if ((fp = fopen(OC_EARLY_LOG, "a"))) {
			fprintf(fp, "%s\n", msg);
			fclose(fp);
		}
		return;
	}
	logmessage(OC_LOG, "%s", msg);
}

static int oc_read(struct oc_info *o)
{
	char line[4200], *v;
	FILE *fp;

	memset(o, 0, sizeof(*o));
	if (!(fp = fopen(OC_PROC, "r")))
		return -1;
	while (fgets(line, sizeof(line), fp)) {
		line[strcspn(line, "\n")] = 0;
		if (!(v = strchr(line, '=')))
			continue;
		*v++ = 0;
#define I(k, f) else if (!strcmp(line, k)) o->f = atoi(v)
#define S(k, f) else if (!strcmp(line, k)) snprintf(o->f, sizeof(o->f), "%s", v)
		if (0) ;
		I("enabled", enabled); I("usable", usable); I("xtal_mhz", xtal); I("step_mhz", step);
		I("base_mhz", base); I("max_mhz", max); I("applied_mhz", applied); I("cpu_mhz", cpu);
		I("flash_locked", locked); I("wdt_early", wdt_early); I("tries", tries); I("max_tries", max_tries);
		I("target_mhz", target); I("boot_count", boot_count);
		S("reason", reason); S("state", state); S("purpose", purpose); S("fail", fail); S("data", data);
		else if (!strcmp(line, "boot")) o->cold = !strcmp(v, "cold");
#undef I
#undef S
	}
	fclose(fp);
	if (o->step <= 0)
		o->enabled = 0;
	return 0;
}

static int oc_cmd(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static int oc_cmd(const char *fmt, ...)
{
	char buf[4200];
	va_list ap;
	int fd, n, ok;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n <= 0 || n >= (int)sizeof(buf))
		return -1;
	if ((fd = open(OC_PROC, O_WRONLY)) < 0)
		return -1;
	ok = write(fd, buf, n) == n;
	close(fd);
	return ok ? 0 : -1;
}

/* 保留頁的 rc 資料：「k=v;k=v」 */
static int kv_get(const char *d, const char *k, char *out, size_t len)
{
	size_t kl = strlen(k);
	const char *p = d, *e;

	if (len)
		out[0] = 0;
	while (p && *p) {
		if (!strncmp(p, k, kl) && p[kl] == '=') {
			p += kl + 1;
			e = strchr(p, ';');
			if (!e)
				e = p + strlen(p);
			snprintf(out, len, "%.*s", (int)(e - p), p);
			return 1;
		}
		p = strchr(p, ';');
		if (p)
			p++;
	}
	return 0;
}

static long kv_int(const char *d, const char *k)
{
	char v[32];

	return kv_get(d, k, v, sizeof(v)) ? atol(v) : 0;
}

static void kv_set(char *d, size_t len, const char *k, const char *v)
{
	char out[4100], item[4100];
	const char *p = d, *e;
	size_t kl = strlen(k);

	out[0] = 0;
	while (p && *p) {
		e = strchr(p, ';');
		if (!e)
			e = p + strlen(p);
		if (!(strncmp(p, k, kl) == 0 && p[kl] == '=') && e > p) {
			snprintf(item, sizeof(item), "%s%.*s", out[0] ? ";" : "", (int)(e - p), p);
			strncat(out, item, sizeof(out) - strlen(out) - 1);
		}
		p = *e ? e + 1 : NULL;
	}
	if (v && *v) {
		snprintf(item, sizeof(item), "%s%s=%s", out[0] ? ";" : "", k, v);
		strncat(out, item, sizeof(out) - strlen(out) - 1);
	}
	snprintf(d, len, "%s", out);
}

static void kv_seti(char *d, size_t len, const char *k, long v)
{
	char b[24];

	snprintf(b, sizeof(b), "%ld", v);
	kv_set(d, len, k, b);
}

static void kv_append(char *d, size_t len, const char *k, const char *item)
{
	char v[3000], nv[3100];

	kv_get(d, k, v, sizeof(v));
	snprintf(nv, sizeof(nv), "%s%s%s", v, v[0] ? "," : "", item);
	kv_set(d, len, k, nv);
}

/* 這個時間可不可信（還沒對時的話是 1970 或編譯日期附近） */
static long oc_now(void)
{
	time_t t = time(NULL);

	return t > 1735689600L ? (long)t : 0;	/* 2025-01-01 以後才算 */
}

static void write_text(const char *path, const char *s)
{
	char tmp[128];
	FILE *fp;

	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	if (!(fp = fopen(tmp, "w")))
		return;
	fputs(s, fp);
	fclose(fp);
	rename(tmp, path);
}

static int read_text(const char *path, char *buf, size_t len)
{
	FILE *fp = fopen(path, "r");
	size_t n;

	buf[0] = 0;
	if (!fp)
		return 0;
	n = fread(buf, 1, len - 1, fp);
	fclose(fp);
	buf[n] = 0;
	while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
		buf[--n] = 0;
	return n > 0;
}

static void start_status(const char *stage, const char *msg)
{
	char b[512];

	snprintf(b, sizeof(b), "{\"stage\":\"%s\",\"msg\":\"%s\",\"t\":%ld}\n", stage, msg, uptime());
	write_text(OC_START_JSON, b);
}

/* 不經過 rc 的關機流程直接熱重開（關機流程會存設定到 Flash；在還沒證明算得對的頻率不寫）。
 * 走 kernel_restart，核心的重開通知會把嘗試次數歸零（這是「正常重開」，不算當機） */
static void oc_reboot_now(void)
{
	oc_log("熱重開機以套用新的頻率設定");
	sleep(1);
	reboot(RB_AUTOBOOT);
	_exit(0);
}

/* nvram 的降頻紀錄：「時間:從:到:原因」以空白分隔，最新的在後面，最多 OC_DOWN_MAX 筆 */
static void down_append(long t, int from, int to, const char *why)
{
	char *old = nvram_safe_get("tw_oc_down"), buf[512], item[64];
	char *p, *ent[OC_DOWN_MAX + 1], tmp[512];
	int n = 0, i;

	snprintf(tmp, sizeof(tmp), "%s", old);
	for (p = strtok(tmp, " "); p && n < OC_DOWN_MAX + 1; p = strtok(NULL, " "))
		ent[n++] = p;
	snprintf(item, sizeof(item), "%ld:%d:%d:%s", t, from, to, why);
	buf[0] = 0;
	for (i = (n >= OC_DOWN_MAX ? n - OC_DOWN_MAX + 1 : 0); i < n; i++) {
		strncat(buf, ent[i], sizeof(buf) - strlen(buf) - 1);
		strncat(buf, " ", sizeof(buf) - strlen(buf) - 1);
	}
	strncat(buf, item, sizeof(buf) - strlen(buf) - 1);
	nvram_set("tw_oc_down", buf);
}

/* 時間不明（0）的降頻紀錄補上大約的時間（開機當下還沒對時） */
static int down_fix_time(void)
{
	char tmp[512], buf[512], item[64];
	char *p;
	long now = oc_now(), t;
	int from, to, changed = 0;
	char why[16];

	if (!now || !nvram_match("ntp_ready", "1"))
		return 0;
	snprintf(tmp, sizeof(tmp), "%s", nvram_safe_get("tw_oc_down"));
	buf[0] = 0;
	for (p = strtok(tmp, " "); p; p = strtok(NULL, " ")) {
		if (sscanf(p, "%ld:%d:%d:%15s", &t, &from, &to, why) == 4 && t == 0) {
			snprintf(item, sizeof(item), "%ld:%d:%d:%s", now - uptime(), from, to, why);
			p = item;
			changed = 1;
		}
		if (buf[0])
			strncat(buf, " ", sizeof(buf) - strlen(buf) - 1);
		strncat(buf, p, sizeof(buf) - strlen(buf) - 1);
	}
	if (changed)
		nvram_set("tw_oc_down", buf);
	return changed;
}

/* nvram 裡要用的頻率（不合理就回基準） */
static int oc_desired(const struct oc_info *o)
{
	int d = nvram_get_int("tw_cpu_mhz");

	if (d <= o->base || d > o->max || (d - o->base) % o->step)
		return o->base;
	return d;
}

/* 熱重開到某個頻率（日常） */
static int oc_arm_daily(const struct oc_info *o, int mhz, int tries)
{
	if (mhz <= o->base)
		return oc_cmd("idle");
	return oc_cmd("arm daily %d %d", mhz, tries);
}

static void oc_reset_results(const char *why)
{
	nvram_set("tw_cpu_mhz", "1000");
	nvram_set("tw_oc_state", "");
	nvram_set("tw_oc_errmin", "");
	nvram_set("tw_oc_stablemax", "");
	nvram_set("tw_oc_hist", "");
	nvram_set("tw_oc_date", "");
	nvram_set("tw_oc_last", why);
	nvram_set("tw_oc_newfreq", "0");
	nvram_set("tw_oc_bounce", "0");
	nvram_unset("tw_oc_cald");
}

/* ---------- 校準的狀態推進（保留頁資料） ---------- */

/*
 * 這一級測完之後：kind 0＝通過、1＝算錯類（驗算不符、效能異常、核心錯誤訊息）、2＝當機類（當機、看門狗、子程序異常結束）、
 * 3＝整台停住（看門狗也沒救回來，使用者拔電重插後才知道；規則同當機，降兩級）
 * 決定下一步並寫回 d。回傳下一次要開機的「用途」與頻率
 */
enum { NX_STEP, NX_CONFIRM, NX_FINISH };
enum { K_OK, K_CALC, K_CRASH, K_HANG };

static int cal_next(const struct oc_info *o, char *d, size_t len, int kind, int *next)
{
	char item[32];
	int F = kv_int(d, "cur"), cand, err;
	char ph[16];
	const char *kn = kind == K_OK ? "ok" : kind == K_CALC ? "calc" : kind == K_CRASH ? "crash" : "hang";

	kv_get(d, "ph", ph, sizeof(ph));
	snprintf(item, sizeof(item), "%d:%s%s", F, strcmp(ph, "confirm") ? "" : "c-", kn);
	kv_append(d, len, "log", item);

	if (kind) {
		err = kv_int(d, "err");
		if (!err || F < err)
			kv_seti(d, len, "err", F);
		if (!kv_int(d, "F")) {
			kv_seti(d, len, "F", F);
			kv_set(d, len, "Ft", kn);
		}
	}

	if (!strcmp(ph, "up")) {
		if (kind == 0) {
			kv_seti(d, len, "pass", F);
			if (F + o->step > o->max) {
				/* 到了 PLL 能表示的上限都沒出錯（實際上不會發生）：直接確認這個頻率 */
				cand = F;
			} else {
				kv_seti(d, len, "cur", F + o->step);
				*next = F + o->step;
				return NX_STEP;
			}
		} else
			cand = F - (kind == 1 ? 1 : 2) * o->step;
	} else {
		/* 確認階段 */
		if (kind == 0) {
			kv_seti(d, len, "res", F);
			kv_set(d, len, "end", "ok");
			kv_set(d, len, "ph", "finish");
			*next = o->base;
			return NX_FINISH;
		}
		cand = F - (kind == 1 ? 1 : 2) * o->step;
	}

	if (cand <= o->base) {
		kv_seti(d, len, "res", o->base);
		kv_set(d, len, "end", "ok");
		kv_set(d, len, "ph", "finish");
		*next = o->base;
		return NX_FINISH;
	}
	kv_seti(d, len, "cand", cand);
	kv_seti(d, len, "cur", cand);
	kv_set(d, len, "ph", "confirm");
	*next = cand;
	return NX_CONFIRM;
}

static int cal_arm(int nx, int mhz)
{
	if (nx == NX_STEP)
		return oc_cmd("arm cal_step %d 1", mhz);
	if (nx == NX_CONFIRM)
		return oc_cmd("arm cal_confirm %d 1", mhz);
	return oc_cmd("arm cal_finish %d 1", mhz);
}

/*
 * 把校準進度（保留頁資料：ph＝階段、cur＝接下來要試的頻率、log＝已經測過的各級）記到 nvram 的 tw_oc_cald。
 * 保留頁斷電就沒了；頻率太高時 CPU 整個停住、看門狗也跟著停，只能拔電，這份紀錄讓冷開機後知道是哪一級出事。
 * 只在「剛通過測試的頻率」或基準頻率呼叫（算錯的頻率不寫 Flash）。校準模式下核心鎖住 Flash，寫入那一刻暫時解鎖，寫完鎖回去
 */
static int cal_record(const struct oc_info *o, const char *d)
{
	char rec[4100];
	int r;

	snprintf(rec, sizeof(rec), "%s", d);
	kv_set(rec, sizeof(rec), "relay", NULL);
	nvram_set("tw_oc_cald", rec);
	if (o->locked)
		oc_cmd("unlock");
	r = nvram_commit();
	if (o->locked)
		oc_cmd("lock");
	if (r < 0)
		oc_log("校準：進度寫不進 nvram（%d），斷電的話只能回到原本的頻率", r);
	return r;
}

/*
 * 校準結束（已經在基準頻率，證明算得對、Flash 沒鎖）：寫 nvram，再決定日常頻率。
 * 回傳 1＝已經熱重開（不會回來）、0＝繼續正常開機
 */
static int cal_finish(const struct oc_info *o, const char *d)
{
	char end[16], why[48], hist[1024];
	int res = kv_int(d, "res"), prev = kv_int(d, "prev"), err = kv_int(d, "err");
	int cand = kv_int(d, "cand"), F = kv_int(d, "F"), use;
	long t0 = kv_int(d, "t0"), el = kv_int(d, "el");

	kv_get(d, "end", end, sizeof(end));
	kv_get(d, "why", why, sizeof(why));
	kv_get(d, "log", hist, sizeof(hist));
	if (prev < o->base || prev > o->max)
		prev = o->base;

	if (!strcmp(end, "ok") && res >= o->base) {
		use = res;
		nvram_set_int("tw_cpu_mhz", use);
		nvram_set_int("tw_oc_stablemax", use);
		if (err)
			nvram_set_int("tw_oc_errmin", err);
		else
			nvram_set("tw_oc_errmin", "");
		nvram_set("tw_oc_hist", hist);
		nvram_set("tw_oc_state", "done");
		nvram_set("tw_oc_last", "ok");
		oc_log("校準完成：穩定極限 %d MHz%s，之後使用 %d MHz", res,
		       err ? "" : "（沒有找到出錯的頻率）", use);
		if (err)
			oc_log("從 %d MHz 開始出錯", err);
	} else {
		/* 取消或出錯：回到原本的頻率；這次測到出錯的頻率比原本還低的話，用比較低的候選 */
		use = prev;
		if (F && cand && cand < use)
			use = cand < o->base ? o->base : cand;
		if (F && !cand && F <= use)
			use = F - o->step < o->base ? o->base : F - o->step;
		nvram_set_int("tw_cpu_mhz", use);
		if (!strcmp(end, "cancel")) {
			nvram_set("tw_oc_last", "cancel");
			oc_log("校準已取消，回到 %d MHz", use);
		} else {
			snprintf(hist, sizeof(hist), "error:%s", why[0] ? why : "unknown");
			nvram_set("tw_oc_last", hist);
			oc_log("校準沒有完成（%s），回到 %d MHz", why[0] ? why : "原因不明", use);
		}
		nvram_set("tw_oc_state", nvram_get_int("tw_oc_stablemax") ? "done" : "");
	}
	nvram_set_int("tw_oc_date", t0 ? t0 + el : oc_now());
	nvram_set("tw_oc_dev", nvram_safe_get("il0macaddr"));
	nvram_set("tw_oc_newfreq", use != prev && use > o->base ? "1" : "0");
	nvram_set("tw_oc_bounce", "0");
	nvram_unset("tw_oc_prev");
	nvram_unset("tw_oc_cald");
	nvram_commit();

	oc_cmd("data ");
	if (use > o->base) {
		oc_arm_daily(o, use, 2);
		oc_reboot_now();
		return 1;
	}
	oc_cmd("idle");
	return 0;
}

/* 校準中在目標頻率當機（核心判定 FAILED，現在在基準頻率）：推進到下一步 */
static int cal_after_crash(const struct oc_info *o)
{
	char d[4100];
	int nx, next = 0;
	long el;

	snprintf(d, sizeof(d), "%s", o->data);
	el = kv_int(d, "el");
	kv_seti(d, sizeof(d), "el", el + 90);	/* 當機前跑了多久不知道，大約算一次開機 */
	oc_log("校準：%ld MHz 當機或卡住（看門狗重開），開機後改用 %d MHz", kv_int(d, "cur"), o->base);
	nx = cal_next(o, d, sizeof(d), K_CRASH, &next);
	if (nx == NX_FINISH)
		return cal_finish(o, d);
	cal_record(o, d);	/* 現在在基準頻率、Flash 沒鎖 */
	oc_cmd("data %s", d);
	cal_arm(nx, next);
	oc_reboot_now();
	return 1;
}

/*
 * 算錯之後要進確認階段：算錯的頻率不寫 Flash，先熱重開回基準頻率（cal_finish＋relay=1），
 * 在這裡把「接下來確認哪個頻率」記到 nvram，再熱重開進確認階段
 */
static int cal_relay(const struct oc_info *o)
{
	char d[4100];
	int cur;

	snprintf(d, sizeof(d), "%s", o->data);
	kv_set(d, sizeof(d), "relay", NULL);
	cur = kv_int(d, "cur");
	cal_record(o, d);
	oc_cmd("data %s", d);
	if (cur <= o->base || cal_arm(NX_CONFIRM, cur)) {
		kv_set(d, sizeof(d), "end", "error");
		kv_set(d, sizeof(d), "why", "relay");
		return cal_finish(o, d);
	}
	oc_log("校準：進度已記錄，熱重開進確認階段（%d MHz）", cur);
	oc_reboot_now();
	return 1;
}

/*
 * 冷開機（保留頁沒了）但 nvram 還在校準中，而且有進度紀錄：
 * 紀錄的 cur 是斷電前正在試（或正要試）的頻率。照「當機斷電降兩級」：記成整台停住，接著自動繼續（確認階段或結束）。
 * 回傳 1＝已處理（可能已經熱重開）、0＝沒有可用的紀錄（照舊回到 tw_oc_prev）
 */
static int cal_resume_after_power(const struct oc_info *o)
{
	char d[4100], ph[16], lg[16];
	int F, nx, next = 0;

	snprintf(d, sizeof(d), "%s", nvram_safe_get("tw_oc_cald"));
	kv_get(d, "ph", ph, sizeof(ph));
	F = kv_int(d, "cur");
	if (!strcmp(ph, "finish")) {
		/* 確認已經通過、正要回基準頻率寫結果時斷電：直接寫結果 */
		oc_log("校準：確認階段已經通過，開機後補寫結果");
		cal_finish(o, d);
		return 1;
	}
	/*
	 * 還沒測完任何一級（第一次熱重開就斷電）：分不出是第一級就整台停住，還是這台的開機程式會清掉保留頁，
	 * 照舊當成被打斷（回到原本的頻率），不把第一級記成當機
	 */
	if (strcmp(ph, "up") && strcmp(ph, "confirm"))
		return 0;
	if (F <= o->base || F > o->max || (F - o->base) % o->step)
		return 0;
	if (!strcmp(ph, "up") && !kv_get(d, "log", lg, sizeof(lg)))
		return 0;

	oc_log("校準：測試 %d MHz 時整台停住（看門狗沒有救回來，是拔電重插後才開機），記成當機", F);
	nx = cal_next(o, d, sizeof(d), K_HANG, &next);
	if (nx == NX_FINISH) {
		cal_finish(o, d);
		return 1;
	}
	cal_record(o, d);	/* 冷開機一律是基準頻率、Flash 沒鎖 */
	oc_cmd("data %s", d);
	if (cal_arm(nx, next)) {
		kv_set(d, sizeof(d), "end", "error");
		kv_set(d, sizeof(d), "why", "kernel");
		cal_finish(o, d);
		return 1;
	}
	oc_log("校準：自動繼續，熱重開確認 %d MHz（%s）", next, nx == NX_CONFIRM ? "1 小時" : "往上找");
	oc_reboot_now();
	return 1;
}

/* ---------- 開機早期（init_router，syslogd 之前） ---------- */

/*
 * 回傳 1＝校準模式開機（init 要精簡開機、之後啟動 tw-oc calrun）；0＝正常開機。
 * 需要換頻率時直接熱重開，不會回來
 */
int tw_oc_boot_early(void)
{
	struct oc_info o;
	int desired, newfreq, bounce, to;
	int is_step, is_finish;

	mkdir(OC_DIR, 0755);
	oc_early = 1;
	if (oc_read(&o) < 0) {
		oc_early = 0;
		return 0;
	}
	if (!o.enabled) {
		if (!o.usable)
			oc_log("這次開機不能調整 CPU 頻率（%s），使用開機程式設定的頻率", o.reason);
		else
			oc_log("沒有可用的保留記憶體頁（dts 的 tw_oc_addr），只用 %d MHz", o.base);
		oc_early = 0;
		return 0;
	}

	is_step = !strcmp(o.purpose, "cal_step") || !strcmp(o.purpose, "cal_confirm");
	is_finish = !strcmp(o.purpose, "cal_finish");

	/* 1. 校準進行中 */
	if (is_step) {
		if (!strcmp(o.state, "running") && o.applied == o.target && o.target > o.base) {
			create_file(OC_CAL_FLAG);
			oc_log("校準模式開機：測試 %d MHz（Flash 寫入已鎖住、精簡開機、黑潮暫停）", o.applied);
			oc_early = 0;
			return 1;
		}
		if (!strcmp(o.state, "failed") && !strcmp(o.fail, "tries")) {
			cal_after_crash(&o);
			oc_early = 0;
			return 0;
		}
		/* 其他（頻率超出範圍等）：結束校準 */
		{
			char d[4100];

			snprintf(d, sizeof(d), "%s", o.data);
			kv_set(d, sizeof(d), "end", "error");
			kv_set(d, sizeof(d), "why", o.fail[0] && strcmp(o.fail, "none") ? o.fail : o.reason);
			cal_finish(&o, d);
			oc_early = 0;
			return 0;
		}
	}
	if (is_finish && strcmp(o.state, "failed") && strcmp(o.state, "idle")) {
		if (kv_int(o.data, "relay"))
			cal_relay(&o);
		else
			cal_finish(&o, o.data);
		oc_early = 0;
		return 0;
	}

	/* 2. nvram 說在校準，保留頁卻不是：中途斷電或被打斷。冷開機而且有進度紀錄 → 記下是哪一級、自動繼續 */
	if (nvram_match("tw_oc_state", "cal") && o.cold && nvram_safe_get("tw_oc_cald")[0] &&
	    cal_resume_after_power(&o)) {
		oc_early = 0;
		return 0;
	}
	if (nvram_match("tw_oc_state", "cal")) {
		int prev = nvram_get_int("tw_oc_prev");

		if (prev < o.base || prev > o.max || (prev - o.base) % o.step)
			prev = o.base;
		nvram_set_int("tw_cpu_mhz", prev);
		nvram_set("tw_oc_state", nvram_get_int("tw_oc_stablemax") ? "done" : "");
		nvram_set("tw_oc_last", "interrupted");
		nvram_set_int("tw_oc_date", oc_now());
		nvram_unset("tw_oc_prev");
		nvram_unset("tw_oc_cald");
		nvram_commit();
		oc_log("上次的校準在中途被打斷（斷電或重開），回到原本的 %d MHz", prev);
	}

	/* 3. 設定是從別台路由器還原的：結果不適用這台 */
	if (nvram_get_int("tw_cpu_mhz") > o.base &&
	    strcasecmp(nvram_safe_get("tw_oc_dev"), nvram_safe_get("il0macaddr"))) {
		oc_reset_results("moved");
		nvram_commit();
		oc_log("超頻結果是別台路由器的（設定是還原來的），這台改用 %d MHz，需要重新校準", o.base);
	}

	desired = oc_desired(&o);
	if (nvram_get_int("tw_cpu_mhz") > o.base && desired == o.base) {
		oc_log("設定的 %d MHz 不在這台能用的範圍（每級 %d MHz、最高 %d MHz），改用 %d MHz",
		       nvram_get_int("tw_cpu_mhz"), o.step, o.max, o.base);
		oc_reset_results("range");
		nvram_commit();
	}
	newfreq = nvram_get_int("tw_oc_newfreq");
	bounce = nvram_get_int("tw_oc_bounce");

	/* 4. 冷開機（斷電、第一次）：一律先用基準頻率 */
	if (o.cold) {
		if (bounce) {
			/* 上次冷開機後熱重開要套用目標頻率，結果保留頁沒留下來：開機程式會清記憶體，這台不能用 */
			nvram_set("tw_oc_bounce", "0");
			nvram_commit();
			create_file(OC_NOPAGE);
			oc_log("保留記憶體頁在熱重開後沒有留下來（開機程式可能會清記憶體），這次維持 %d MHz", o.base);
			oc_early = 0;
			return 0;
		}
		if (desired <= o.base) {
			oc_early = 0;
			return 0;
		}
		to = desired;
		if (newfreq == 1) {
			/* 換頻率後 10 分鐘內就斷電：算一次當機；再一次（核心嘗試次數 1）就降頻 */
			nvram_set("tw_oc_newfreq", "2");
			oc_log("換成 %d MHz 後 10 分鐘內就斷電重開，算一次當機", desired);
		} else if (newfreq >= 2) {
			to = desired - 2 * o.step;
			if (to < o.base)
				to = o.base;
			down_append(0, desired, to, "power");
			nvram_set_int("tw_cpu_mhz", to);
			nvram_set("tw_oc_newfreq", to > o.base ? "1" : "0");
			oc_log("換成 %d MHz 後又在 10 分鐘內斷電或當機，自動降到 %d MHz", desired, to);
		}
		if (to <= o.base) {
			nvram_commit();
			oc_early = 0;
			return 0;
		}
		nvram_set("tw_oc_bounce", "1");
		nvram_commit();
		oc_cmd("data ");
		oc_arm_daily(&o, to, newfreq == 1 ? 1 : 2);
		oc_log("冷開機用 %d MHz，熱重開一次套用 %d MHz", o.base, to);
		oc_reboot_now();
		return 0;
	}

	/* 5. 熱開機 */
	if (!strcmp(o.state, "failed")) {
		if (!strcmp(o.purpose, "daily") && !strcmp(o.fail, "tries") && o.target > o.base) {
			to = o.target - 2 * o.step;
			if (to < o.base)
				to = o.base;
			down_append(0, o.target, to, "crash");
			nvram_set_int("tw_cpu_mhz", to);
			nvram_set("tw_oc_newfreq", to > o.base ? "1" : "0");
			nvram_set("tw_oc_bounce", "0");
			nvram_commit();
			oc_log("%d MHz 在開機 10 分鐘內連續當機，自動降到 %d MHz", o.target, to);
			oc_cmd("data ");
			if (to > o.base) {
				oc_arm_daily(&o, to, 2);
				oc_reboot_now();
			}
			oc_cmd("idle");
		} else {
			oc_log("核心沒有套用 %d MHz（%s），改用 %d MHz", o.target, o.fail, o.base);
			if (nvram_get_int("tw_cpu_mhz") > o.base) {
				oc_reset_results(o.fail);
				nvram_commit();
			}
			oc_cmd("idle");
		}
		oc_early = 0;
		return 0;
	}

	/* 保留頁有效但 nvram 的熱重開旗標還在：等第一次背景驗算通過再清（現在的頻率還沒證明） */
	if (o.applied == desired || kv_int(o.data, "dnto") == o.applied) {
		if (o.applied > o.base)
			oc_log("使用 %d MHz（熱開機）", o.applied);
		oc_early = 0;
		return 0;
	}
	/* 現在的頻率跟設定不同（剛冷開機後的熱重開以外，例如設定被改、還原預設） */
	if (desired > o.base) {
		oc_cmd("data ");
		oc_arm_daily(&o, desired, 2);
		oc_log("設定是 %d MHz，現在是 %d MHz，熱重開套用", desired, o.applied);
		oc_reboot_now();
	} else if (o.applied > o.base) {
		oc_cmd("idle");
		oc_cmd("data ");
		oc_log("設定是 %d MHz，現在是 %d MHz，熱重開回到 %d MHz", desired, o.applied, o.base);
		oc_reboot_now();
	}
	oc_cmd("idle");
	oc_early = 0;
	return 0;
}

/* syslogd 起來之後補記開機早期的紀錄 */
void tw_oc_early_log(void)
{
	char line[600];
	FILE *fp = fopen(OC_EARLY_LOG, "r");

	if (!fp)
		return;
	while (fgets(line, sizeof(line), fp)) {
		line[strcspn(line, "\n")] = 0;
		if (line[0])
			logmessage(OC_LOG, "%s", line);
	}
	fclose(fp);
	unlink(OC_EARLY_LOG);
}

int tw_oc_cal_mode(void)
{
	return access(OC_CAL_FLAG, F_OK) == 0;
}

/* init 在校準模式開機、服務都起來之後呼叫 */
void tw_oc_start_calrun(void)
{
	doSystem("/sbin/tw-oc calrun >/dev/null 2>&1 &");
}

/* ---------- 跑 tw-octest ---------- */

/* 回傳 tw-octest 的結束碼；被訊號殺掉回傳 100＋訊號。out（outlen ≥ 2）收到 key=value 輸出 */
static int run_octest(char *const argv[], char *out, size_t outlen, int watch_cancel)
{
	int pfd[2], st = 0;
	size_t n = 0;
	ssize_t r;
	pid_t p;

	out[0] = 0;
	if (pipe(pfd) < 0)
		return 5;
	p = fork();
	if (p < 0) {
		close(pfd[0]);
		close(pfd[1]);
		return 5;
	}
	if (p == 0) {
		int nul = open("/dev/null", O_RDWR);

		dup2(nul, 0);
		dup2(pfd[1], 1);
		dup2(nul, 2);
		close(pfd[0]);
		execv(argv[0], argv);
		_exit(5);
	}
	close(pfd[1]);
	fcntl(pfd[0], F_SETFL, O_NONBLOCK);
	for (;;) {
		char junk[256];

		if (n < outlen - 1)
			r = read(pfd[0], out + n, outlen - 1 - n);
		else
			r = read(pfd[0], junk, sizeof(junk));
		if (r > 0) {
			if (n < outlen - 1)
				n += r;
		} else if (r == 0)
			break;
		else if (errno != EAGAIN && errno != EINTR)
			break;
		if (watch_cancel && access(OC_CANCEL, F_OK) == 0) {
			kill(p, SIGTERM);
			watch_cancel = 0;
		}
		if (r <= 0)
			usleep(500000);
	}
	close(pfd[0]);
	out[n] = 0;
	while (waitpid(p, &st, 0) < 0 && errno == EINTR)
		;
	if (WIFSIGNALED(st))
		return 100 + WTERMSIG(st);
	return WIFEXITED(st) ? WEXITSTATUS(st) : 5;
}

static void out_get(const char *out, const char *k, char *v, size_t len)
{
	size_t kl = strlen(k);
	const char *p = out;

	v[0] = 0;
	while (p && *p) {
		if (!strncmp(p, k, kl) && p[kl] == '=') {
			p += kl + 1;
			snprintf(v, len, "%.*s", (int)strcspn(p, "\n"), p);
			return;
		}
		p = strchr(p, '\n');
		if (p)
			p++;
	}
}

/* 核心訊息裡「CPU 可能算錯」的強烈訊號數（不含驅動的一般警告，避免誤判） */
static int klog_bad_count(void)
{
	static const char *const pat[] = { "Oops", "BUG:", "Unhandled kernel unaligned access", "Cache error",
					   "Reserved instruction in kernel", "Kernel bug detected", NULL };
	int size = klogctl(10, NULL, 0), n, i, cnt = 0;
	char *buf, *p;

	if (size <= 0)
		size = 1 << 17;
	if (!(buf = malloc(size + 1)))
		return 0;
	n = klogctl(3, buf, size);
	if (n > 0) {
		buf[n] = 0;
		for (i = 0; pat[i]; i++)
			for (p = buf; (p = strstr(p, pat[i])); p++)
				cnt++;
	}
	free(buf);
	return cnt;
}

/* ---------- 日常背景驗算 ---------- */

static int oc_lock(void)
{
	int fd;

	mkdir(OC_DIR, 0755);
	fd = open(OC_LOCK, O_RDWR | O_CREAT, 0644);
	if (fd < 0)
		return -1;
	if (flock(fd, LOCK_EX | LOCK_NB) < 0) {
		close(fd);
		return -1;
	}
	return fd;	/* 程式結束自動解鎖 */
}

/* 目前頻率算錯：降一級（只改保留頁，熱重開；新頻率開機後第一次驗算通過才寫 nvram） */
static void daily_calc_error(const struct oc_info *o, const char *detail)
{
	char d[200];
	int to = o->applied - o->step;

	if (to < o->base)
		to = o->base;
	oc_log("背景檢查發現計算錯誤（%s），自動從 %d 降到 %d MHz", detail, o->applied, to);
	snprintf(d, sizeof(d), "dnfrom=%d;dnto=%d;dnt=%ld;dnwhy=calc", o->applied, to, oc_now());
	oc_cmd("data %s", d);
	oc_arm_daily(o, to, 2);
	/* 不經過關機流程（不在算錯的頻率寫 Flash） */
	oc_reboot_now();
}

static int cmd_bgcheck(int inject)
{
	struct oc_info o;
	char *argv[6], out[1024], res[16], detail[256], js[700];
	int rc, commit = 0, lockfd;
	long up = uptime();

	if ((lockfd = oc_lock()) < 0)
		return 0;
	if (oc_read(&o) < 0 || !o.enabled || tw_oc_cal_mode())
		return 0;
	argv[0] = OC_OCTEST;
	argv[1] = "--bg";
	argv[2] = inject ? "--inject-calc" : NULL;
	argv[3] = inject ? "0" : NULL;
	argv[4] = NULL;
	rc = run_octest(argv, out, sizeof(out), 0);
	out_get(out, "result", res, sizeof(res));
	out_get(out, "detail", detail, sizeof(detail));
	snprintf(js, sizeof(js), "{\"t\":%ld,\"up\":%ld,\"mhz\":%d,\"rc\":%d,\"result\":\"%s\"}\n",
		 oc_now(), up, o.applied, rc, res[0] ? res : "error");
	write_text(OC_BG_JSON, js);

	if (rc == 1 || rc == 2 || rc == 4 || (rc >= 100 && rc != 100 + SIGTERM && rc != 100 + SIGKILL)) {
		if (o.applied > o.base)
			daily_calc_error(&o, rc >= 100 ? "測試程式異常結束" : detail);
		else
			oc_log("背景檢查在 %d MHz 發現錯誤（%s）。已經是最低頻率，沒有再降；若一直出現，可能是硬體問題",
			       o.applied, rc >= 100 ? "測試程式異常結束" : detail);
		return 1;
	}
	if (rc != 0)
		return 0;	/* 記憶體不足等：這次不算 */

	/* 通過：這個頻率證明算得對，待寫的 nvram 現在寫 */
	if (kv_int(o.data, "dnto") == o.applied && o.applied != nvram_get_int("tw_cpu_mhz")) {
		down_append(kv_int(o.data, "dnt"), kv_int(o.data, "dnfrom"), o.applied, "calc");
		nvram_set_int("tw_cpu_mhz", o.applied);
		nvram_set("tw_oc_newfreq", o.applied > o.base ? "1" : "0");
		commit = 1;
	}
	if (kv_int(o.data, "dnto"))
		oc_cmd("data ");
	if (nvram_get_int("tw_oc_bounce")) {
		nvram_set("tw_oc_bounce", "0");
		commit = 1;
	}
	if (up >= OC_GOOD_UP) {
		oc_cmd("good");
		if (nvram_get_int("tw_oc_newfreq")) {
			nvram_set("tw_oc_newfreq", "0");
			commit = 1;
		}
		if (commit || nvram_get("tw_oc_down"))
			commit |= down_fix_time();
	}
	if (commit)
		nvram_commit();
	return 0;
}

/* rc watchdog 每 10 秒呼叫 */
void tw_oc_check(void)
{
	static long next_at = -1;
	static int checked, need;
	struct oc_info o;
	long up;

	if (tw_oc_cal_mode() || access(OC_PROC, F_OK))
		return;
	up = uptime();
	if (!checked) {
		/* 開機後第一次：有待確認的降頻或冷開機旗標，1 分鐘後就驗算；否則只有超頻時才需要 */
		if (oc_read(&o) < 0 || !o.enabled) {
			checked = 1;
			need = 0;
			return;
		}
		checked = 1;
		need = o.applied > o.base ? 1 : 0;
		if (kv_int(o.data, "dnto") || nvram_get_int("tw_oc_bounce"))
			need = 2;
	}
	if (!need)
		return;
	if (next_at < 0)
		next_at = need == 2 ? 60 : OC_GOOD_UP;
	if (up < next_at)
		return;
	/* 第一次在 60 秒跑的話，10 分鐘時要再跑一次（確認開機成功）；之後每 10 分鐘 */
	next_at = up < OC_GOOD_UP ? OC_GOOD_UP : up + OC_BG_EVERY;
	doSystem("/sbin/tw-oc bgcheck >/dev/null 2>&1 &");
}

/* ---------- 開始校準 ---------- */

static int cmd_start(int quick, const char *inj)
{
	struct oc_info o;
	char *argv[4], out[1024], v[64], d[1024];
	int rc, lockfd, desired, first;
	long hb, bpm;

	mkdir(OC_DIR, 0755);
	unlink(OC_CANCEL);
	if ((lockfd = oc_lock()) < 0) {
		start_status("error", "busy");
		return 1;
	}
	if (oc_read(&o) < 0 || !o.enabled) {
		start_status("error", access(OC_NOPAGE, F_OK) == 0 ? "nopage" : "disabled");
		return 1;
	}
	if (tw_oc_cal_mode()) {
		start_status("error", "running");
		return 1;
	}
	if (o.base + o.step > o.max) {
		start_status("error", "range");
		return 1;
	}

	/* 1. 目前的頻率先快速檢查一次（也量效能基準） */
	start_status("check", "");
	oc_log("開始自動超頻校準：先檢查目前的 %d MHz", o.applied);
	argv[0] = OC_OCTEST;
	argv[1] = "--quick";
	argv[2] = NULL;
	rc = run_octest(argv, out, sizeof(out), 1);
	if (access(OC_CANCEL, F_OK) == 0) {
		unlink(OC_CANCEL);
		start_status("cancel", "");
		oc_log("校準在開始前取消，什麼都沒改");
		return 1;
	}
	if (rc != 0) {
		out_get(out, "detail", v, sizeof(v));
		start_status("error", rc == 1 || rc == 2 || rc == 4 || rc >= 100 ? "precheck" : "setup");
		oc_log("開始前的檢查沒通過（%s），不開始校準", v[0] ? v : "測試程式無法執行");
		if ((rc == 1 || rc == 4) && o.applied > o.base) {
			close(lockfd);
			daily_calc_error(&o, v);
		}
		return 1;
	}
	out_get(out, "hash_bps", v, sizeof(v));
	hb = atol(v);
	bpm = o.applied > 0 ? hb / o.applied : 0;

	/* 2. 停黑潮（它停的時候會存快取，現在的頻率證明算得對，可以寫） */
	start_status("stop", "");
	if (access("/usr/bin/kuroshio.sh", X_OK) == 0)
		doSystem("/usr/bin/kuroshio.sh stop >/dev/null 2>&1");

	if (access(OC_CANCEL, F_OK) == 0) {
		unlink(OC_CANCEL);
		start_status("cancel", "");
		oc_log("校準在開始前取消，什麼都沒改");
		if (access("/usr/bin/kuroshio.sh", X_OK) == 0)
			doSystem("/usr/bin/kuroshio.sh start >/dev/null 2>&1 &");
		return 1;
	}

	/* 3. 記下原本的頻率與「校準中」，寫 nvram（現在的頻率證明算得對） */
	desired = oc_desired(&o);
	first = o.base + o.step;
	snprintf(d, sizeof(d), "m=%s;ph=up;cur=%d;pass=%d;t0=%ld;el=%ld;bpm=%ld;prev=%d%s%s",
		 quick ? "quick" : "full", first, o.base, oc_now(), 0L, bpm, desired,
		 inj && *inj ? ";inj=" : "", inj && *inj ? inj : "");
	nvram_set_int("tw_oc_prev", desired);
	nvram_set("tw_oc_state", "cal");
	nvram_set("tw_oc_cald", d);	/* 斷電後知道正在試哪一級（cal_record） */
	nvram_commit();

	if (oc_cmd("data %s", d) || oc_cmd("arm cal_step %d 1", first)) {
		nvram_set("tw_oc_state", nvram_get_int("tw_oc_stablemax") ? "done" : "");
		nvram_unset("tw_oc_prev");
		nvram_unset("tw_oc_cald");
		nvram_commit();
		start_status("error", "kernel");
		oc_log("核心不接受校準設定，不開始校準");
		return 1;
	}
	start_status("reboot", "");
	oc_log("校準開始：熱重開進校準模式，測試 %d MHz（每級約 15 分鐘，找到極限後再確認 1 小時）", first);
	close(lockfd);
	sleep(2);	/* 讓網頁拿到「重開中」 */
	sys_exit();	/* 正常關機（存設定）後重開 */
	return 0;
}

/* ---------- 校準模式：測這一級 ---------- */

static int cmd_calrun(void)
{
	struct oc_info o;
	char d[4100], ph[16], inj[128], f[16], warm_s[16], dur_s[16], bpm_s[24], inj_s[16], out[1024], why[64];
	char *argv[16];
	int F, quick, rc, kind, nx, next = 0, k0, k1, i = 0, crash_inj = 0;
	pid_t cp = -1;

	if (oc_read(&o) < 0 || !tw_oc_cal_mode())
		return 1;
	if (strcmp(o.purpose, "cal_step") && strcmp(o.purpose, "cal_confirm"))
		return 1;
	snprintf(d, sizeof(d), "%s", o.data);
	F = o.applied;
	kv_seti(d, sizeof(d), "cur", F);
	kv_get(d, "ph", ph, sizeof(ph));
	kv_get(d, "m", f, sizeof(f));
	quick = !strcmp(f, "quick");
	kv_get(d, "inj", inj, sizeof(inj));

	/* 開機 40 秒內服務可能還在起來，等一下再開始熱機（壓力測試本身是低優先權） */
	while (uptime() < 40)
		sleep(2);

	snprintf(f, sizeof(f), "%d", F);
	snprintf(warm_s, sizeof(warm_s), "%d", quick ? OC_Q_WARM : OC_UP_WARM);
	snprintf(dur_s, sizeof(dur_s), "%d", !strcmp(ph, "confirm") ? (quick ? OC_Q_CF : OC_CF_DUR) : (quick ? OC_Q_UP : OC_UP_DUR));
	snprintf(bpm_s, sizeof(bpm_s), "%ld", kv_int(d, "bpm"));
	argv[i++] = OC_OCTEST;
	argv[i++] = "--cal";
	argv[i++] = "--warmup";
	argv[i++] = warm_s;
	argv[i++] = "--duration";
	argv[i++] = dur_s;
	argv[i++] = "--freq";
	argv[i++] = f;
	argv[i++] = "--bpm";
	argv[i++] = bpm_s;
	argv[i++] = "--status";
	argv[i++] = OC_TEST_JSON;
	/* 故障注入（實機測試狀態機用）：inj=calc@1060,crash@1080 */
	{
		char pat[24];

		snprintf(pat, sizeof(pat), "calc@%d", F);
		if (strstr(inj, pat)) {
			snprintf(inj_s, sizeof(inj_s), "%d", atoi(warm_s) + 10);
			argv[i++] = "--inject-calc";
			argv[i++] = inj_s;
		}
		snprintf(pat, sizeof(pat), "crash@%d", F);
		crash_inj = strstr(inj, pat) != NULL;
	}
	argv[i] = NULL;

	oc_log("校準：開始測試 %d MHz（%s，熱機 %s 秒＋測試 %s 秒）", F, strcmp(ph, "confirm") ? "往上找" : "確認候選", warm_s, dur_s);
	k0 = klog_bad_count();
	if (crash_inj) {
		cp = fork();
		if (cp == 0) {
			sleep(atoi(warm_s) + 10);
			oc_log("故障注入：在 %d MHz 模擬當機", F);
			sleep(1);
			write_text("/proc/sys/kernel/sysrq", "1");
			write_text("/proc/sysrq-trigger", "c");
			_exit(0);
		}
	}
	rc = run_octest(argv, out, sizeof(out), 1);
	if (cp > 0) {
		kill(cp, SIGKILL);
		waitpid(cp, NULL, 0);
	}
	k1 = klog_bad_count();

	/* 累計經過時間（沒對時的時候網頁用這個）：這次開機到現在 */
	kv_seti(d, sizeof(d), "el", kv_int(d, "el") + uptime());

	why[0] = 0;
	if (access(OC_CANCEL, F_OK) == 0) {
		kv_set(d, sizeof(d), "end", "cancel");
		kv_set(d, sizeof(d), "ph", "finish");
		oc_log("校準已取消（測試 %d MHz 時），熱重開回到 %d MHz", F, o.base);
		oc_cmd("data %s", d);
		cal_arm(NX_FINISH, o.base);
		oc_reboot_now();
		return 0;
	}
	if (rc == 0 && k1 > k0) {
		kind = 1;
		snprintf(why, sizeof(why), "核心出現錯誤訊息");
	} else if (rc == 0)
		kind = 0;
	else if (rc == 1 || rc == 2 || rc == 3) {
		kind = 1;
		out_get(out, "detail", why, sizeof(why));
	} else if (rc == 4 || rc == 100 + SIGSEGV || rc == 100 + SIGILL || rc == 100 + SIGBUS || rc == 100 + SIGFPE) {
		kind = 2;
		snprintf(why, sizeof(why), "程式異常結束");
	} else {
		/* 測試程式無法執行：結束校準（回到原本的頻率） */
		kv_set(d, sizeof(d), "end", "error");
		kv_set(d, sizeof(d), "why", "setup");
		kv_set(d, sizeof(d), "ph", "finish");
		oc_log("校準：測試程式無法執行（%d），結束校準", rc);
		oc_cmd("data %s", d);
		cal_arm(NX_FINISH, o.base);
		oc_reboot_now();
		return 1;
	}
	if (kind)
		oc_log("校準：%d MHz %s（%s）", F, kind == 1 ? "算錯" : "當機類錯誤", why);
	else
		oc_log("校準：%d MHz 通過", F);
	nx = cal_next(&o, d, sizeof(d), kind, &next);
	if (kind == K_OK) {
		/* 剛通過測試的頻率：把「接下來要試的頻率」記到 nvram（斷電型當機後才知道是哪一級） */
		cal_record(&o, d);
	} else if (nx == NX_CONFIRM) {
		/* 算錯的頻率不寫 Flash：先回基準頻率記錄進度，再進確認階段（cal_relay） */
		kv_set(d, sizeof(d), "relay", "1");
		nx = NX_FINISH;
		next = o.base;
	}
	if (oc_cmd("data %s", d) || cal_arm(nx, next)) {
		/* 核心不接受（不應該發生）：回到基準頻率；下次開機發現 nvram 還是「校準中」會當成被打斷，回到原本的頻率 */
		oc_log("校準：核心不接受下一步的設定，結束校準");
		oc_cmd("idle");
	}
	oc_reboot_now();
	return 0;
}

/* ---------- 取消 ---------- */

static int cmd_cancel(void)
{
	char b[256];

	if (tw_oc_cal_mode() || (read_text(OC_START_JSON, b, sizeof(b)) &&
				 (strstr(b, "\"check\"") || strstr(b, "\"stop\"")))) {
		create_file(OC_CANCEL);
		return 0;
	}
	return 1;
}

/* ---------- 網頁用的狀態 ---------- */

static void js_str(FILE *fp, const char *k, const char *v)
{
	fprintf(fp, "\"%s\":\"", k);
	for (; v && *v; v++) {
		if (*v == '"' || *v == '\\')
			fputc('\\', fp);
		if ((unsigned char)*v >= 0x20)
			fputc(*v, fp);
	}
	fputs("\",", fp);
}

static int cmd_status_json(void)
{
	struct oc_info o;
	char b[2048], v[3000];
	FILE *fp = stdout;
	int have = oc_read(&o) == 0;
	int cal = tw_oc_cal_mode();

	fputc('{', fp);
	fprintf(fp, "\"ok\":1,\"have\":%d,\"enabled\":%d,\"cal\":%d,\"nopage\":%d,", have, have && o.enabled, cal,
		access(OC_NOPAGE, F_OK) == 0);
	if (have) {
		js_str(fp, "reason", o.reason);
		fprintf(fp, "\"xtal\":%d,\"step\":%d,\"base\":%d,\"max\":%d,\"cpu\":%d,\"applied\":%d,"
			"\"cold\":%d,\"locked\":%d,\"wdt_early\":%d,\"target\":%d,\"tries\":%d,",
			o.xtal, o.step, o.base, o.max, o.cpu, o.applied, o.cold, o.locked, o.wdt_early, o.target, o.tries);
		js_str(fp, "pstate", o.state);
		js_str(fp, "purpose", o.purpose);
		if (cal || !strncmp(o.purpose, "cal_", 4)) {
			/* 校準進度（保留頁）：cur、ph、pass、F、Ft、err、cand、log、el、t0、m */
			static const char *const keys[] = { "ph", "cur", "pass", "F", "Ft", "err", "cand", "log", "el", "t0", "m", "prev", NULL };
			int i;

			fputs("\"calp\":{", fp);
			for (i = 0; keys[i]; i++) {
				kv_get(o.data, keys[i], v, sizeof(v));
				js_str(fp, keys[i], v);
			}
			fprintf(fp, "\"up\":%ld,\"warm\":%d,\"dur_up\":%d,\"dur_cf\":%d},",
				uptime(), OC_UP_WARM, OC_UP_DUR, OC_CF_DUR);
		}
		if (kv_int(o.data, "dnto"))
			fprintf(fp, "\"dn\":{\"from\":%ld,\"to\":%ld,\"t\":%ld},", kv_int(o.data, "dnfrom"),
				kv_int(o.data, "dnto"), kv_int(o.data, "dnt"));
	}
	js_str(fp, "want", nvram_safe_get("tw_cpu_mhz"));
	js_str(fp, "state", nvram_safe_get("tw_oc_state"));
	js_str(fp, "stablemax", nvram_safe_get("tw_oc_stablemax"));
	js_str(fp, "errmin", nvram_safe_get("tw_oc_errmin"));
	js_str(fp, "date", nvram_safe_get("tw_oc_date"));
	js_str(fp, "last", nvram_safe_get("tw_oc_last"));
	js_str(fp, "hist", nvram_safe_get("tw_oc_hist"));
	js_str(fp, "down", nvram_safe_get("tw_oc_down"));
	if (read_text(OC_TEST_JSON, b, sizeof(b)) && b[0] == '{' && cal)
		fprintf(fp, "\"test\":%s,", b);
	if (read_text(OC_START_JSON, b, sizeof(b)) && b[0] == '{')
		fprintf(fp, "\"start\":%s,", b);
	if (read_text(OC_BG_JSON, b, sizeof(b)) && b[0] == '{')
		fprintf(fp, "\"bg\":%s,", b);
	fprintf(fp, "\"now\":%ld,\"uptime\":%ld}\n", oc_now(), uptime());
	return 0;
}

/* ---------- 進入點 ---------- */

static int api_out(int ok, const char *err)
{
	printf("{\"ok\":%d%s%s%s}\n", ok, err ? ",\"err\":\"" : "", err ? err : "", err ? "\"" : "");
	return ok ? 0 : 1;
}

int tw_oc_main(int argc, char **argv)
{
	const char *cmd = argc > 1 ? argv[1] : "";

	mkdir(OC_DIR, 0755);
	if (!strcmp(cmd, "status-json"))
		return cmd_status_json();
	if (!strcmp(cmd, "bgcheck"))
		return cmd_bgcheck(argc > 2 && !strcmp(argv[2], "inject"));
	if (!strcmp(cmd, "calrun")) {
		if (daemon(0, 0) < 0)
			return 1;
		return cmd_calrun();
	}
	if (!strcmp(cmd, "cancel") || !strcmp(cmd, "api-cancel")) {
		int r = cmd_cancel();

		if (!strcmp(cmd, "api-cancel"))
			return api_out(r == 0, r ? "not-running" : NULL);
		return r;
	}
	if (!strcmp(cmd, "start") || !strcmp(cmd, "api-start")) {
		struct oc_info o;
		const char *inj = NULL;
		char b[256];
		int quick = 0, i;

		for (i = 2; i < argc; i++) {
			if (!strcmp(argv[i], "quick") || !strcmp(argv[i], "--quick"))
				quick = 1;
			else if (!strcmp(argv[i], "--inject") && i + 1 < argc)
				inj = argv[++i];
		}
		if (inj && (strlen(inj) > 100 || strspn(inj, "0123456789@,calcrsh") != strlen(inj)))
			inj = NULL;
		if (!strcmp(cmd, "api-start")) {
			if (oc_read(&o) < 0 || !o.enabled)
				return api_out(0, access(OC_NOPAGE, F_OK) == 0 ? "nopage" : "disabled");
			if (tw_oc_cal_mode())
				return api_out(0, "running");
			if (read_text(OC_START_JSON, b, sizeof(b)) &&
			    (strstr(b, "\"check\"") || strstr(b, "\"stop\"") || strstr(b, "\"reboot\"")))
				return api_out(0, "running");
			start_status("check", "");
			if (fork() == 0) {
				setsid();
				daemon(0, 0);
				_exit(cmd_start(quick, NULL));
			}
			return api_out(1, NULL);
		}
		return cmd_start(quick, inj);
	}
	fprintf(stderr, "用法：tw-oc status-json | start [--quick] [--inject calc@MHz,crash@MHz] | cancel | bgcheck [inject]\n");
	return 1;
}
