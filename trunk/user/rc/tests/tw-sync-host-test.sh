#!/bin/sh
# padavan-tw：多台 AP 的 Wi-Fi 同步（tw_sync.c）在一般 Linux 上的測試：三台各一個行程，nvram 用檔案代替
# 用法：sh trunk/user/rc/tests/tw-sync-host-test.sh（需要 gcc、python3；約 1 分鐘）
set -eu
SRC=${TWR_SRC:-$(cd "$(dirname "$0")/../src" && pwd)}
W=$(mktemp -d)
trap 'kill $(cat "$W"/*/pid 2>/dev/null) 2>/dev/null || true; rm -rf "$W"' EXIT
cp "$SRC/tw_sync.c" "$SRC/tw_sync.h" "$SRC/tw_crypt.h" "$W/"
cat > "$W/rc.h" <<'H'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define BOARD_HAS_5G_RADIO	1
#define RCN_RESTART_WIFI2	"wifi2"
#define RCN_RESTART_WIFI5	"wifi5"
/* nvram：目前資料夾的 nv/<名稱> */
static inline char *nvram_safe_get(const char *n) {
	static char v[16][256]; static int at; char p[128]; FILE *f; size_t l;
	char *b = v[at++ & 15]; b[0] = 0; snprintf(p, sizeof(p), "nv/%s", n);
	if ((f = fopen(p, "r"))) { l = fread(b, 1, 255, f); b[l] = 0; fclose(f); }
	return b; }
static inline void nvram_set(const char *n, const char *v) { char p[128], q[140]; FILE *f; snprintf(p, sizeof(p), "nv/%s", n); snprintf(q, sizeof(q), "%s.t", p);
	if ((f = fopen(q, "w"))) { fputs(v, f); fclose(f); rename(q, p); } }
static inline void nvram_commit(void) {}
static inline void logf_(const char *s) { FILE *f = fopen("log", "a"); if (f) { fprintf(f, "%s\n", s); fclose(f); } }
static inline void notify_rc(const char *s) { logf_(s); }
static inline int sys_exit(void) { logf_("reboot"); return 0; }
static inline int pids(const char *s) { (void)s; return 1; }
H
cat > "$W/main.c" <<'C'
#include <poll.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "rc.h"
#include "tw_sync.h"
#include "tw_crypt.h"
void twr_note(const char *m) { char b[256]; snprintf(b, sizeof(b), "note %s", m); logf_(b); }
static int vec(void) {
	unsigned char o[32]; char h[65];
	twc_hmac("Jefe", 4, "what do ya want for nothing?", 28, o); twc_hex(o, 32, h);
	if (strcmp(h, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843")) return puts("失敗：HMAC-SHA256"), 1;
	twc_pbkdf2("password", "salt", 4, 4096, o); twc_hex(o, 32, h);
	if (strcmp(h, "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a")) return puts("失敗：PBKDF2"), 1;
	return puts("通過：加密的標準測試向量"), 0; }
int main(int c, char **v) {
	struct sockaddr_in a = { .sin_family = AF_INET }; unsigned char n[6] = { 2, 0, 0, 0, 0, 0 }; int s; long nj = 0; char b[1500];
	if (c < 2) return vec();
	if (!strcmp(v[1], "before")) { tw_sync_before_wifi(); return 0; }
	a.sin_port = htons(atoi(v[1])); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); n[5] = atoi(v[1]) % 100;
	s = socket(AF_INET, SOCK_DGRAM, 0); if (bind(s, (void *)&a, sizeof(a))) return 1;
	tw_sync_init(n);
	for (;;) { struct pollfd p = { s, POLLIN, 0 }; struct timespec t; long now; clock_gettime(CLOCK_MONOTONIC, &t); now = t.tv_sec;
		tw_sync_step(s, "", now);
		if (now >= nj) { FILE *f = fopen("json.t", "w"); fputc('{', f); tw_sync_json(f, now); fputc('}', f); fclose(f); rename("json.t", "json"); nj = now + 1; }
		if (poll(&p, 1, 300) > 0) { struct sockaddr_in fr; socklen_t l = sizeof(fr); int r = recvfrom(s, b, sizeof(b) - 1, 0, (void *)&fr, &l);
			if (r > 0) { FILE *f = fopen("pkt", "a"); b[r] = 0; fprintf(f, "%s\n", b); fclose(f); tw_sync_recv(s, b, &fr, now); } } } }
C
gcc -DTWR_TEST -O1 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-format-truncation -fsanitize=address,undefined -I"$W" -o "$W/tws" "$W/tw_sync.c" "$W/main.c"
"$W/tws"
cat > "$W/t.py" <<'P'
import json, os, socket, subprocess, sys, time
W = os.getcwd(); P = {'a': 28001, 'b': 28002, 'c': 28003}; procs = {}
def nv(n, k, v=None):
    f = f'{W}/{n}/nv/{k}'
    if v is None: return open(f, encoding='utf-8').read() if os.path.exists(f) else ''
    open(f, 'w', encoding='utf-8').write(v)
def run(n):
    env = dict(os.environ, TWS_PEERS=','.join(str(p) for k, p in P.items() if k != n))
    procs[n] = subprocess.Popen([W + '/tws', str(P[n])], cwd=f'{W}/{n}', env=env, stderr=open(f'{W}/{n}/err', 'a')); open(f'{W}/{n}/pid', 'w').write(str(procs[n].pid))
def js(n): return json.load(open(f'{W}/{n}/json', encoding='utf-8'))['sync']
def log(n): return open(f'{W}/{n}/log', encoding='utf-8').read() if os.path.exists(f'{W}/{n}/log') else ''
def cmd(l): open(f'{W}/a/tw-sync.cmd', 'a').write(l + '\n')
def wait(f, t, what):
    e = time.time() + t
    while time.time() < e:
        try:
            if f(): print('通過：' + what); return
        except (OSError, ValueError, KeyError): pass
        time.sleep(.2)
    print('失敗：' + what); [print(n, js(n), log(n)) for n in P]; [print(open(f'{W}/{n}/err').read()) for n in P]; sys.exit(1)
def ok(c, what): wait(lambda: c, .1, what)
def wifi(n, s, p, **k):
    for b in ('rt', 'wl'):
        for a, v in dict(ssid=s, wpa_psk=p, auth_mode='psk', wpa_mode='2', crypto='aes', closed='0', **k).items(): nv(n, f'{b}_{a}', v)
A, B, C = '02:00:00:00:00:01', '02:00:00:00:00:02', '02:00:00:00:00:03'
for n in P: os.makedirs(f'{W}/{n}/nv')
wifi('a', '我家', 'oldpass-1'); wifi('b', '我家', 'oldpass-1'); wifi('c', 'other', 'wrongpass')
nv('b', 'wl_mode_x', '3'); nv('b', 'wl_sta_ssid', '我家'); nv('b', 'wl_sta_wpa_psk', 'oldpass-1')   # b 用 5G 接回 a
nv('a', 'tw_sync', 'src'); nv('b', 'tw_sync', 'follow'); nv('c', 'tw_sync', 'follow')
for n in P: run(n)
time.sleep(8); ok(not js('b')['joined'], '沒開配對時間時不能加入')
cmd('pair'); wait(lambda: js('b')['joined'], 12, '開配對之後，同名同密碼的加入')
time.sleep(7); ok(not js('c')['joined'], '密碼不同的加不進來')
nv('c', 'rt_sta_ssid', '我家'); nv('c', 'rt_sta_wpa_psk', 'oldpass-1')
wait(lambda: js('c')['joined'], 20, '自己的名稱不同、但接上層的密碼相同：也能加入')
wait(lambda: nv('c', 'rt_ssid') == '我家' and nv('c', 'wl_wpa_psk') == 'oldpass-1' and 'wifi2' in log('c') and 'wifi5' in log('c'), 15, '加入後名稱、密碼跟著來源')
wait(lambda: {m['id']: m['state'] for m in js('a')['members']} == {B: 'ok', C: 'ok'}, 45, '來源看得到兩台都已同步')
ok(nv('a', 'tw_sync_key') == nv('b', 'tw_sync_key') != '', '家庭金鑰一致')
old = [l for l in open(f'{W}/b/pkt', encoding='utf-8').read().split('\n') if l.startswith('TWS1 C ')][-1]
wifi('a', '新家 Wi-Fi', 'new pass "2"'); t = time.time(); subprocess.run([W + '/tws', 'before'], cwd=f'{W}/a', check=True); t = time.time() - t
ok(nv('b', 'wl_wpa_psk') == 'new pass "2"' and nv('c', 'rt_ssid') == '新家 Wi-Fi' and t < 5.5, f'改密碼：來源重新啟動 Wi-Fi 之前，兩台都已收到（{t:.1f} 秒）')
ok(nv('b', 'wl_sta_ssid') == '新家 Wi-Fi' and nv('b', 'wl_sta_wpa_psk') == 'new pass "2"', '用 Wi-Fi 接回的，接上層的名稱、密碼也換了')
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.sendto(old.encode(), ('127.0.0.1', P['b'])); time.sleep(2); ok(nv('b', 'wl_wpa_psk') == 'new pass "2"', '重放舊的設定沒有用')
bad = [l for l in open(f'{W}/b/pkt', encoding='utf-8').read().split('\n') if l.startswith('TWS1 C ')][-1].split(' ')
bad[5] = ('0' if bad[5][0] != '0' else '1') + bad[5][1:]; s.sendto(' '.join(bad).encode(), ('127.0.0.1', P['b'])); time.sleep(1); ok(nv('b', 'rt_ssid') == '新家 Wi-Fi', '改過的封包不收')
for junk in (b'TWS1 ', b'TWS1 C a b c', b'TWS1 J 02:00:00:00:00:09 * ' + b'0' * 39 + b' zz zz', b'TWS1 C 02:00:00:00:00:01 * ' + b'0' * 32 + b' ' + b'f' * 1300 + b' ' + b'0' * 32): s.sendto(junk, ('127.0.0.1', P['b']))
cmd(B + ' chan 5 36'); cmd(B + ' chan 2 11'); cmd(C + ' name ' + '二樓'.encode().hex())
wait(lambda: nv('b', 'rt_channel') == '11' and nv('c', 'tw_ap_name') == '二樓', 25, '統一管理：改頻道、改名')
ok(nv('b', 'wl_channel') == '', '拿來接上層的頻段，頻道不會被改')
cmd(C + ' reboot'); wait(lambda: log('c').count('reboot') == 1, 12, '重新開機的指令')
m = [l for l in open(f'{W}/c/pkt', encoding='utf-8').read().split('\n') if l.startswith('TWS1 M ')][-1]
s.sendto(m.encode(), ('127.0.0.1', P['c'])); time.sleep(5); ok(log('c').count('reboot') == 1, '重放重新開機的指令沒有用')
nv('b', 'rt_wpa_psk', 'local-change'); wait(lambda: nv('b', 'rt_wpa_psk') == 'new pass "2"', 70, '在跟隨的那台自己改掉，會被改回來')
for n in P: assert procs[n].poll() is None, open(f'{W}/{n}/err').read()
pk = open(f'{W}/b/pkt', encoding='utf-8').read(); ok('new pass' not in pk and nv('a', 'tw_sync_key') not in pk and '新家'.encode().hex() not in pk, '封包裡看不到名稱、密碼、金鑰')
print('全部通過')
P
cd "$W"; python3 t.py
