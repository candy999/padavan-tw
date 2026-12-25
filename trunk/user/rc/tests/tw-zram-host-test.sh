#!/bin/sh
# padavan-tw：壓縮記憶體自動開關的模擬測試（假的 /proc、假時鐘，不到 1 秒）。用法：sh trunk/user/rc/tests/tw-zram-host-test.sh
set -eu
SRC=$(cd "$(dirname "$0")/../src" && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
cp "$SRC/tw_zram.c" "$W/"
cat > "$W/rc.h" <<'H'
#include <time.h>
int nvram_get_int(const char *n);
int nvram_set_temp(const char *n, const char *v);
void logmessage(char *h, char *f, ...);
int doSystem(const char *f, ...);
int fake_clock(int id, struct timespec *t);
#define clock_gettime fake_clock
#define ZR_BIN		"/bin/sh"
#define ZR_MEMINFO	"meminfo"
#define ZR_SWAPS	"swaps"
#define ZR_MMSTAT	"mm"
H
cat > "$W/t.c" <<'C'
#include "tw_zram.c"
/* 模型：總共 240 MB。busy＝程式要用的量（KB）；開著時其中 cold 被壓縮成三分之一 */
#define TOTAL 245760L
static long T = 1000, busy, cold; static int on, mode, st, opens, closes, bad, fail_on;
int fake_clock(int id, struct timespec *t) { (void)id; t->tv_sec = T; t->tv_nsec = 0; return 0; }
int nvram_get_int(const char *n) { return !strcmp(n, "tw_zram") ? mode : st; }
int nvram_set_temp(const char *n, const char *v) { (void)n; st = v[0] == '1'; return 0; }
void logmessage(char *h, char *f, ...) { (void)h; (void)f; }
static long avail(void) { return TOTAL - busy + (on ? cold - cold / 3 : 0); }
static void wr(void) { FILE *f = fopen("meminfo", "w"); fprintf(f, "MemTotal:       %ld kB\nMemFree: 1 kB\nMemAvailable:   %ld kB\n", TOTAL, avail()); fclose(f);
	f = fopen("swaps", "w"); fputs("Filename Type Size Used Priority\n", f); if (on) fputs("/dev/zram0 partition 65532 0 -2\n", f); fclose(f);
	f = fopen("mm", "w"); fprintf(f, "%ld %ld %ld 0 0 0 0\n", cold * 1024, cold / 3 * 1024, cold / 3 * 1024); fclose(f); }
int doSystem(const char *f, ...) { if (strstr(f, " on")) { opens++; if (!fail_on) on = 1; } else { closes++; if (avail() - (cold - cold / 3) > 0) on = 0; } wr(); return 0; }
static void run(long sec, long b, long c) { busy = b * 1024; cold = c * 1024; for (; sec > 0; sec -= 10) { wr(); tw_zram_check(); T += 10; } }
static void ok(const char *w, int o, int a, int b) { int r = on == o && opens == a && closes == b && st == on; printf("%s %s（現在%s，開 %d 次、關 %d 次）\n", r ? "通過" : "失敗", w, on ? "開" : "關", opens, closes); if (!r) bad = 1; opens = closes = 0; }
int main(void)
{
	mode = 0; run(600, 235, 0); ok("設成關：再滿也不開", 0, 0, 0);
	mode = 2; run(600, 170, 0); ok("自動，還有 70 MB：不開", 0, 0, 0);
	run(20, 225, 0); run(60, 170, 0); ok("只滿 20 秒：不開", 0, 0, 0);
	run(40, 225, 45); ok("滿 30 秒：打開", 1, 1, 0);
	/* 開著看起來有 45 MB 可用，但資料搬回來只剩 15 MB */
	run(7200, 225, 45); ok("看起來有空間、搬回來會滿：2 小時都不關", 1, 0, 0);
	run(500, 170, 20); run(30, 215, 20); run(300, 170, 20); ok("空出來不到 10 分鐘又滿：不關", 1, 0, 0);
	run(400, 170, 20); ok("放得下而且維持 10 分鐘：關掉", 0, 0, 1);
	run(60, 225, 45); ok("馬上又滿：再開", 1, 1, 0);
	run(900, 170, 20); ok("一小時內第二次，要維持 20 分鐘：還不關", 1, 0, 0);
	run(400, 170, 20); ok("維持超過 20 分鐘：關掉", 0, 0, 1);
	{ int i; opens = closes = 0; for (i = 0; i < 144; i++) { run(40, 225, 45); run(560, 170, 20); } printf("%s 每 10 分鐘滿一次、連續 24 小時：開 %d 次、關 %d 次\n", opens <= 2 && closes <= 1 ? "通過" : "失敗", opens, closes); if (opens > 2 || closes > 1) bad = 1; }
	{ int i; run(30000, 100, 0); opens = closes = 0; for (i = 0; i < 48; i++) { run(60, 225, 45); run(1740, 100, 0); } printf("%s 每 30 分鐘滿一次、連續 24 小時：開 %d 次、關 %d 次\n", opens <= 4 ? "通過" : "失敗", opens, closes); if (opens > 4) bad = 1; }
	run(30000, 100, 0); run(60, 225, 45); opens = closes = 0;
	mode = 0; run(600, 236, 45); ok("改成關、放不下：先不關", 1, 0, 0);
	run(20, 170, 20); ok("改成關、放得下：馬上關", 0, 0, 1);
	mode = 1; wr(); tw_zram_apply(); run(600, 100, 0); ok("一直開", 1, 1, 0);
	mode = 0; wr(); tw_zram_apply(); ok("改回關：馬上關", 0, 0, 1);
	mode = 2; fail_on = 1; run(1800, 230, 0); ok("打不開：30 分鐘只試一次", 0, 1, 0);
	return bad;
}
C
cd "$W"
${CC:-cc} -Wall -Wno-unused-function -I. -o t t.c
./t
