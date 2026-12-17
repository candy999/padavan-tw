#!/usr/bin/env python3
"""產生 docs/mockup-cpu-freq.html：系統頁「CPU 頻率」卡片（自動超頻）的靜態樣張

不需要路由器、也不需要 serve.py：把 tw.css、tw_ui.js 與 tw_p_system.js 裡的 CPU 頻率卡片程式碼
直接嵌進一個 HTML，用假資料把各種狀態並排畫出來（未校準、校準中、完成、有降頻紀錄、出錯／中斷，
另外加上確認階段、重新開機中、超過 15 分鐘沒回應、開始前檢查沒通過）。按鈕可以按（只會跳出對話框與提示，不會送出任何東西）。

用法：python3 tools/ui-preview/mockup-cpu-freq.py
卡片程式碼改了要重新產生一次（tw_p_system.js 是唯一的來源，這個檔不要手改）。
"""
import os
import re

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
WEBUI = os.path.join(ROOT, 'trunk', 'user', 'www', 'n56u_ribbon_fixed')
OUT = os.path.join(ROOT, 'docs', 'mockup-cpu-freq.html')


def rd(p):
    return open(os.path.join(WEBUI, p), encoding='utf-8').read().replace('\r\n', '\n')


css = rd('bootstrap/css/tw.css')
ui = rd('tw_ui.js')
sysjs = rd('tw_p_system.js')
m = re.search(r'\n/\* ---------- CPU 頻率.*', sysjs, re.S)
if not m:
    raise SystemExit('tw_p_system.js 找不到 CPU 頻率卡片的程式碼')
card = m.group(0)

MOCK = r'''
/* ---------- 假資料（相對現在的時間） ---------- */
var NOW = Math.floor(Date.now() / 1000), H = 3600, D = 86400;
var BASE = { ok: 1, have: 1, enabled: 1, cal: 0, nopage: 0, xtal: 40, step: 20, base: 1000, max: 2560, cold: 0, locked: 0,
	pstate: 'good', purpose: 'daily', state: '', stablemax: '', errmin: '', date: '', last: '', hist: '', down: '', now: NOW, uptime: 3 * D };
function S(o) { var r = {}, k; for (k in BASE) r[k] = BASE[k]; for (k in o) r[k] = o[k]; return r; }
var HIST = '1020:ok,1040:ok,1060:ok,1080:ok,1100:ok,1120:ok,1140:calc,1120:c-ok';
var STATES = [
	{ name: '1. 還沒校準', r: S({ cpu: 1000, applied: 1000, pstate: 'idle', purpose: 'none' }) },
	{ name: '2. 校準中（往上找，第 4 級）', r: S({ cal: 1, cpu: 1080, applied: 1080, locked: 1, pstate: 'running', purpose: 'cal_step', uptime: 460,
		calp: { ph: 'up', cur: '1080', pass: '1060', F: '', Ft: '', err: '', cand: '', log: '1020:ok,1040:ok,1060:ok', el: '2290', t0: String(NOW - 2750), m: 'full', prev: '1000', up: 460, warm: 180, dur_up: 600, dur_cf: 3600 },
		test: { phase: 'load', elapsed: 420, total: 780, done: false, result: 'pass' } }) },
	{ name: '3. 完成', r: S({ cpu: 1120, applied: 1120, state: 'done', stablemax: '1120', errmin: '1140', date: String(NOW - 20 * H), last: 'ok', hist: HIST,
		bg: { t: NOW - 300, result: 'pass', mhz: 1120 } }) },
	{ name: '4. 有降頻紀錄', r: S({ cpu: 1080, applied: 1080, state: 'done', stablemax: '1120', errmin: '1140', date: String(NOW - 9 * D), last: 'ok', hist: HIST,
		down: (NOW - 6 * D) + ':1120:1100:calc ' + (NOW - 5 * H) + ':1100:1080:calc', bg: { t: NOW - 240, result: 'pass', mhz: 1080 } }) },
	{ name: '5. 出錯：上次校準中途斷電', r: S({ cpu: 1100, applied: 1100, state: 'done', stablemax: '1100', errmin: '1120', date: String(NOW - 40 * 60), last: 'interrupted',
		hist: '1020:ok,1040:ok,1060:ok,1080:ok,1100:ok,1120:crash,1080:c-ok', uptime: 600 }) },
	{ name: '補充：校準中（確認階段）', r: S({ cal: 1, cpu: 1120, applied: 1120, locked: 1, pstate: 'running', purpose: 'cal_confirm', uptime: 1500,
		calp: { ph: 'confirm', cur: '1120', pass: '1140', F: '1160', Ft: 'calc', err: '1140', cand: '1120', log: '1020:ok,1040:ok,1060:ok,1080:ok,1100:ok,1120:ok,1140:ok,1160:calc,1140:c-calc', el: '9800', t0: String(NOW - 9800), m: 'full', prev: '1000', up: 1500, warm: 180, dur_up: 600, dur_cf: 3600 },
		test: { phase: 'idle', elapsed: 1440, total: 3780, done: false, result: 'pass' } }) },
	{ name: '補充：重新開機中（讀不到狀態）', r: S({ cal: 1, calp: { ph: 'up', cur: '1060' } }), net: { down: 75 } },
	{ name: '補充：超過 15 分鐘沒有回應', r: S({ cal: 1, calp: { ph: 'up', cur: '1180' } }), net: { down: 1150 } },
	{ name: '補充：開始前檢查沒通過', r: S({ cpu: 1000, applied: 1000, start: { stage: 'error', msg: 'precheck', t: 3 * D - 60 } }) },
	{ name: '補充：這台不能自動超頻（保留頁沒留下來）', r: S({ enabled: 0, nopage: 1, cpu: 1000, applied: 1000 }) }
];

/* 樣張：不送出任何東西 */
sy_oc_post = function (op) { return Promise.resolve({ ok: 1 }); };
sy_oc_fetch = function () { return Promise.reject(new Error('mockup')); };

window.addEventListener('DOMContentLoaded', function () {
	var h = '';
	STATES.forEach(function (s, i) {
		h += '<div class="mk-item"><div class="mk-label">' + TW.esc(s.name) + '</div>' +
			TW.card({ title: 'CPU 頻率', body: '<div onclick="SY_OC.r = STATES[' + i + '].r">' + sy_oc_render(s.r, s.net) + '</div>' }) + '</div>';
	});
	document.getElementById('tw-page').innerHTML += h;
});
'''

HTML = '''<!DOCTYPE html>
<html lang="zh-Hant-TW">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<title>樣張：系統頁「CPU 頻率」卡片（自動超頻）</title>
<!-- 由 tools/ui-preview/mockup-cpu-freq.py 產生，不要手改 -->
<style>
%(css)s
/* 樣張自己的版面 */
body { background: var(--bg, #f4f6f8); margin: 0; }
.tw-page { max-width: 880px; margin: 0 auto; padding: 24px 16px 64px; }
.mk-item { display: flex; flex-direction: column; gap: 6px; }
.mk-label { font-size: 13px; font-weight: 600; color: var(--muted); }
</style>
<script>
%(ui)s
</script>
<script>
%(card)s
%(mock)s
</script>
</head>
<body>
<div id="tw-page" class="tw-page">
<header class="tw-head"><div class="tw-head-text"><h1>樣張：CPU 頻率卡片</h1>
<p class="tw-sub">系統頁新增的卡片，所有狀態並排。資料是假的，按鈕只會跳出對話框，不會送出任何東西。</p></div></header>
</div>
</body>
</html>
'''

out = HTML % {'css': css, 'ui': ui, 'card': card, 'mock': MOCK}
if '<%' in card or '<#' in card:
    raise SystemExit('卡片程式碼含有 httpd 的樣板標記')
os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, 'w', encoding='utf-8', newline='\n').write(out)
print('已產生', os.path.relpath(OUT, ROOT))
