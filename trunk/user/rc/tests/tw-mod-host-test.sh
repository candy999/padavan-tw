#!/bin/sh
# padavan-tw：MOD 機上盒自動設孔的模擬測試（假的交換器 MAC 表、假時鐘，不到 1 秒）。用法：sh trunk/user/rc/tests/tw-mod-host-test.sh
set -eu
SRC=$(cd "$(dirname "$0")/../src" && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
cp "$SRC/tw_mod.c" "$W/"
cat > "$W/switch.h" <<'H'
H
cat > "$W/rc.h" <<'H'
#include <stdio.h>
#include <time.h>
#include <sys/socket.h>
#define USE_MTK_GSW 1
#define TW_ESW_PORT_LAN1 0
#define TW_ESW_PORT_LAN2 1
#define TW_ESW_PORT_LAN3 2
#define TW_ESW_PORT_LAN4 3
#define IFNAME_BR "lo"
#define RCN_RESTART_SWITCH_VLAN "v"
char *nvram_safe_get(const char *n);
int nvram_get_int(const char *n);
int nvram_set(const char *n, const char *v);
int nvram_set_int(const char *n, int v);
int nvram_commit(void);
int get_ap_mode(void);
int notify_rc(const char *n);
void logmessage(char *h, char *f, ...);
time_t fake_time(time_t *t);
FILE *fake_popen(const char *c, const char *m);
void tw_mod_check(void);
#ifndef TW_MOD_TEST_MAIN
#define time fake_time
#define popen fake_popen
#define pclose fclose
#define socket(a, b, c) (-1)
#endif
H
cat > "$W/main.c" <<'C'
#define TW_MOD_TEST_MAIN
#include "rc.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
static char nv[16][2][256]; static time_t now = 1000; static const char *table = ""; static int notified, bad;
static char *slot(const char *n) { int i; for (i = 0; i < 16; i++) { if (!strcmp(nv[i][0], n)) return nv[i][1]; if (!nv[i][0][0]) { strcpy(nv[i][0], n); return nv[i][1]; } } abort(); }
char *nvram_safe_get(const char *n) { return slot(n); }
int nvram_get_int(const char *n) { return atoi(slot(n)); }
int nvram_set(const char *n, const char *v) { snprintf(slot(n), 256, "%s", v); return 0; }
int nvram_set_int(const char *n, int v) { snprintf(slot(n), 256, "%d", v); return 0; }
int nvram_commit(void) { return 0; }
int get_ap_mode(void) { return 0; }
int notify_rc(const char *n) { (void)n; notified++; return 0; }
void logmessage(char *h, char *f, ...) { va_list a; va_start(a, f); printf("  [%s] ", h); vprintf(f, a); puts(""); va_end(a); }
time_t fake_time(time_t *t) { if (t) *t = now; return now; }
FILE *fake_popen(const char *c, const char *m) { FILE *f = tmpfile(); (void)c; (void)m; fputs("hash  port(0:6)   fid   vid  age   mac-address     filter my_mac\n", f); fputs(table, f); rewind(f); return f; }
static void run(int sec) { for (; sec > 0; sec -= 10) { now += 10; tw_mod_check(); } }
static void want(const char *what, int port) { int v = nvram_get_int("wan_stb_x"); printf("%s %s（MOD 孔 %d）\n", v == port ? "通過" : "失敗", what, v); if (v != port) bad = 1; }
static void reset(int port) { nvram_set_int("wan_stb_x", port); nvram_set("tw_mod_mac", "58c41e000001"); nvram_set("tw_mod_auto", "1"); nvram_set_int("link_wan", 1); now += 1000; notified = 0; }
#define STB(p) "138:   " p "    0     1  148  58c41e000001     -     -\n"
#define PC(p, age) "51c:   " p "    0     1  " age "  30c599000002     -     -\n"
int main(void)
{
	reset(0); table = STB("--1- ----") PC("-1-- ----", "149"); run(90); want("直接接在 LAN3，別的裝置在 LAN2", 3);
	reset(0); table = STB("1--- ----") PC("1--- ----", "149"); run(600); want("接在 LAN1 後面的 AP：不設", 0);
	if (notified) { puts("失敗 不該動交換器"); bad = 1; }
	if (!strstr(nvram_safe_get("tw_mod_auto_last"), "LAN1 後面")) { puts("失敗 沒有提醒"); bad = 1; }
	table = STB("--1- ----") PC("1--- ----", "149"); run(90); want("從 AP 後面改成直接接 LAN3", 3);
	reset(0); table = STB("---1 ----") PC("---1 ----", " 80"); run(90); want("LAN4 剛拔掉別的裝置超過 2 分鐘", 4);
	reset(3); table = STB("1--- ----") PC("1--- ----", "149"); run(600); want("已設 LAN3、機上盒跑到 LAN1 的 AP 後面：不跟過去", 3);
	reset(3); table = STB("-1-- ----"); run(90); want("從 LAN3 換到 LAN2", 2);
	reset(3); table = "138:   --1- ----    0     2  100  58c41e000001     -     -\n" STB("-1-- ----") PC("--1- ----", "149") PC("-1-- ----", " 70"); run(90); want("MOD 和電腦的線對調，舊孔的紀錄還在：馬上跟到 LAN2", 2);
	reset(3); table = PC("--1- ----", "149"); run(900); want("LAN3 改接別的裝置超過 10 分鐘：取消", 0);
	reset(0); nvram_set_int("link_wan", 0); table = STB("--1- ----"); run(900); want("WAN 沒插線（當交換器用）：不設專用孔", 0);
	return bad;
}
C
${CC:-gcc} -O1 -Wall -Wno-unused-function -Wno-format-truncation -include "$W/rc.h" -I"$W" -c -o "$W/m.o" "$W/tw_mod.c"
${CC:-gcc} -O1 -Wall -I"$W" -o "$W/t.exe" "$W/main.c" "$W/m.o"
"$W/t.exe"
