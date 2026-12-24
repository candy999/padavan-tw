#!/bin/sh
# padavan-tw：tw-roamd 在一般 Linux 上的模擬測試（TWR_TEST：假的訊號表，不碰 Wi-Fi 驅動）
# 用法：sh trunk/user/rc/tests/tw-roamd-host-test.sh（需要 gcc；CI 每次編譯前會跑）
#
# 情境（2026-11-25 D3 長測）：手機從 5G 換到 2.4G 之後，驅動的 5G 表還留著它的舊紀錄幾分鐘。
# 以前每次讀表兩邊都看到它，就來回記「換頻段」；現在同一次讀表只認連線時間比較短的那筆。
# 2026-11-25 確認過：v2026.11.24 的 tw-roamd 在這個情境每 2 秒來回記一次（跟 D3 長測一樣），這裡會失敗。
set -eu
SRC=${TWR_SRC:-$(cd "$(dirname "$0")/../src" && pwd)}
W=$(mktemp -d)
trap 'kill $PID 2>/dev/null || true; rm -rf "$W"' EXIT
PID=

cp "$SRC/tw_roamd.c" "$SRC/tw_roam_drv.c" "$SRC/tw_roam.h" "$SRC/tw_sync.c" "$SRC/tw_sync.h" "$SRC/tw_crypt.h" "$W/"
cat > "$W/rc.h" <<'H'
/* 測試用的 rc.h：只放 tw-roamd 用到的部分 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <netinet/in.h>
#define IFNAME_BR		"lo"
#define IFNAME_2G_MAIN		"ra0"
#define IFNAME_5G_MAIN		"rai0"
#define BOARD_NAME		"TEST"
#define BOARD_HAS_5G_RADIO	1
static inline char *nvram_safe_get(const char *n) { char k[128]; char *v; snprintf(k, sizeof(k), "NV_%s", n); v = getenv(k); return v ? v : ""; }
static inline int nvram_get_int(const char *n) { return atoi(nvram_safe_get(n)); }
static inline char *nvram_wlan_get(int a, const char *p) { char k[64]; snprintf(k, sizeof(k), "%s_%s", a ? "wl" : "rt", p); return nvram_safe_get(k); }
static inline int nvram_wlan_get_int(int a, const char *p) { return atoi(nvram_wlan_get(a, p)); }
static inline void nvram_set(const char *n, const char *v) { (void)n; (void)v; }
static inline void nvram_commit(void) {}
static inline void notify_rc(const char *n) { (void)n; }
static inline int sys_exit(void) { return 0; }
static inline int pids(const char *n) { (void)n; return 0; }
#define RCN_RESTART_WIFI2	"2"
#define RCN_RESTART_WIFI5	"5"
static inline void logmessage(char *h, char *fmt, ...) { va_list ap; va_start(ap, fmt); fprintf(stderr, "[%s] ", h); vfprintf(stderr, fmt, ap); fputc('\n', stderr); va_end(ap); }
int tw_roamd_main(int argc, char **argv);
H
echo 'int tw_roamd_main(int argc, char **argv); int main(int c, char **v) { return tw_roamd_main(c, v); }' > "$W/main.c"
gcc -DTWR_TEST -O1 -Wall -Wno-unused-function -I"$W" -o "$W/tw-roamd" "$W/tw_roamd.c" "$W/tw_roam_drv.c" "$W/tw_sync.c" "$W/main.c"

cd "$W"
M=02:11:22:33:44:55
export TWR_FAKE="$W/twr" TWR_NODE=02:00:00:00:00:01 NV_tw_roam_enable=1 NV_lan_ipaddr=127.0.0.1 NV_computer_name=TEST
# 欄位：MAC 訊號 ApIdx 連線時間（秒）
step() { printf '%s' "$1" > twr.ra0; printf '%s' "$2" > twr.rai0; sleep "$3"; }

step "" "$M -55 0 3600
" 0
./tw-roamd > run.log 2>&1 &
PID=$!
sleep 5
# 1. 換到 2.4G；5G 表還留著舊紀錄（連線時間比較長）12 秒
step "$M -46 0 3
" "$M -60 0 3605
" 12
# 2. 5G 的舊紀錄消失
step "$M -46 0 20
" "" 6
# 3. 回到 5G；這次是 2.4G 留著舊紀錄
step "$M -48 0 40
" "$M -52 0 1
" 10
step "" "$M -52 0 15
" 6
kill $PID; wait $PID 2>/dev/null || true; PID=

echo "---- 事件 ----"; cat tw-roamd.events
n=$(grep -c "換頻段" tw-roamd.events || true)
if [ "$n" != 2 ]; then
	echo "失敗：換頻段應該記 2 筆（5G→2.4G、2.4G→5G），實際 $n 筆"; cat run.log; exit 1
fi
grep -q "換頻段.*5G → 2.4G" tw-roamd.events && grep -q "換頻段.*2.4G → 5G" tw-roamd.events || { echo "失敗：方向不對"; exit 1; }
echo "通過：同一台兩個頻段都在表裡時只記真的換頻段（2 筆）"

# 情境（2026-12-02 04:01 D3）：每日選頻掃描 5G 時，手機從 5G 掉到 2.4G。
# 上面的換頻段沒有掃描通知，不能被當成掃描掉下來的；有 tw-roamd.scan5 通知之後掉下來的才算（掃完請回 5G）。
if grep -q "5G 掃描時" tw-roamd.events; then
	echo "失敗：沒有掃描通知的換頻段被當成掃描時掉下來的"; exit 1
fi
rm -f tw-roamd.events
step "" "$M -40 0 3600
" 0
./tw-roamd > run2.log 2>&1 &
PID=$!
sleep 5
: > tw-roamd.scan5
sleep 3
[ ! -e tw-roamd.scan5 ] || { echo "失敗：tw-roamd 沒有讀走掃描通知"; cat run2.log; exit 1; }
step "$M -45 0 2
" "" 8
kill $PID; wait $PID 2>/dev/null || true; PID=
echo "---- 事件（掃描） ----"; cat tw-roamd.events
grep -q "5G 掃描時.*掉到 2.4G" tw-roamd.events || { echo "失敗：掃描期間掉到 2.4G 沒有記下來"; cat run2.log; exit 1; }
echo "通過：5G 掃描期間掉到 2.4G 的裝置有記下來（掃完會請回 5G）；沒有掃描通知的不算"

# 多台 AP（docs/MULTI-AP.md）：假裝有第二台 AP（名稱跟這台一樣、用 Wi-Fi 接到這台），檢查交換、離線保留、移除
kill $PID 2>/dev/null || true; wait $PID 2>/dev/null || true; PID=
rm -f tw-roamd.events tw-roamd.json
step "" "$M -40 0 3600
" 0
NV_sw_mode=1 NV_tw_ap_name='客廳 "A"' ./tw-roamd > run3.log 2>&1 &
PID=$!
sleep 4
cat > peer.py <<'PY'
import json, socket, sys, time
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
def send(extra=''):
    s.sendto(('TWR2 02:00:00:00:00:02 127.0.0.2 6 149\nN 二樓\nI ap wifi 02:00:00:00:00:99 5 -61 1 0 CR660x v1\n'
              'R 5 02:00:00:00:00:22 149 80 1 00000000 kv\n' + extra + 'C 02:AA:BB:CC:DD:EE 5 -50\n').encode(), ('127.0.0.1', 27330))
def load():
    return json.load(open('tw-roamd.json', encoding='utf-8'))
def peer(d):
    return [a for a in d['aps'] if a['id'] == '02:00:00:00:00:02']
def check(ok, what):
    print(('通過：' if ok else '失敗：') + what)
    if not ok:
        print(open('tw-roamd.json', encoding='utf-8').read()); sys.exit(1)
for i in range(4):
    send(); time.sleep(2)
d = load(); me = [a for a in d['aps'] if a['self']][0]; p = peer(d)
check(me['name'] == '客廳 "A"' and me['role'] == 'router', '這台的名稱（中文、引號）與角色')
check(len(p) == 1 and p[0]['online'] and p[0]['role'] == 'wifi' and p[0]['uplink'] == 'wifi' and p[0]['up_rssi'] == -61
      and p[0]['name'] == '二樓' and p[0]['model'] == 'CR660x' and len(p[0]['devs']) == 1, '收到另一台的角色、接回方式、機型、裝置')
open('tw-roamd.forget', 'w').write('02:00:00:00:00:02'); time.sleep(4); send(); time.sleep(6)
check(len(peer(load())) == 1, '還在線上的不會被移除')
time.sleep(22)
p = peer(load()); check(len(p) == 1 and not p[0]['online'], '離線後留在圖上')
open('tw-roamd.forget', 'w').write('02:00:00:00:00:02'); time.sleep(8)
check(not peer(load()), '離線的可以移除')
send(); time.sleep(6); check(len(peer(load())) == 1, '再接上來會自動出現')
PY
python3 peer.py || { cat run3.log; exit 1; }
kill $PID; wait $PID 2>/dev/null || true; PID=
