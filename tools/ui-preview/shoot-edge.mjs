// padavan-tw 後台截圖（不用裝 Playwright）：用系統內建的 Edge（或 Chrome）headless，經 DevTools Protocol 設定裝置尺寸
// 用法：node tools/ui-preview/shoot-edge.mjs <輸出資料夾> <頁面[#錨點]>...
// 環境變數：PREVIEW_URL（預設 http://127.0.0.1:8088/）、SIZES（預設 desktop,mobile）、SCHEME（light／dark）、
//           FULL=1 截整頁、BROWSER（瀏覽器執行檔路徑）
// 需要先執行 serve.py。Node 22 起內建 WebSocket。
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const out = process.argv[2] || 'ui-shots';
const pages = process.argv.slice(3);
if (!pages.length) { console.error('要給頁面，例如 index.asp tw_wifi.asp'); process.exit(2); }
const base = process.env.PREVIEW_URL || 'http://127.0.0.1:8088/';
const scheme = process.env.SCHEME || 'light';
const full = process.env.FULL === '1';
const SIZES = {
  desktop: { width: 1440, height: 900, scale: 1, mobile: false },
  mobile: { width: 390, height: 844, scale: 2, mobile: true,
    ua: 'Mozilla/5.0 (iPhone; CPU iPhone OS 17_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Mobile/15E148 Safari/604.1' },
};
const sizes = (process.env.SIZES || 'desktop,mobile').split(',');
const candidates = [process.env.BROWSER,
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe',
  'C:/Program Files/Microsoft/Edge/Application/msedge.exe',
  'C:/Program Files/Google/Chrome/Application/chrome.exe',
  '/usr/bin/chromium', '/usr/bin/google-chrome'].filter(Boolean);
const exe = candidates.find((p) => fs.existsSync(p));
if (!exe) { console.error('找不到 Edge／Chrome，請用 BROWSER 指定'); process.exit(2); }

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const prof = fs.mkdtempSync(path.join(os.tmpdir(), 'twshot-'));
const port = 9300 + Math.floor(Math.random() * 500);
const br = spawn(exe, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--no-first-run',
  `--user-data-dir=${prof}`, `--remote-debugging-port=${port}`, 'about:blank'], { stdio: 'ignore' });

async function target() {
  for (let i = 0; i < 50; i++) {
    try {
      const list = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
      const t = list.find((x) => x.type === 'page');
      if (t) return t.webSocketDebuggerUrl;
    } catch { /* 還沒起來 */ }
    await sleep(200);
  }
  throw new Error('瀏覽器沒有回應');
}

const ws = new WebSocket(await target());
await new Promise((r) => ws.addEventListener('open', r, { once: true }));
let seq = 0; const wait = new Map(); const errors = [];
ws.addEventListener('message', (ev) => {
  const m = JSON.parse(ev.data);
  if (m.id && wait.has(m.id)) { wait.get(m.id)(m); wait.delete(m.id); }
  if (m.method === 'Runtime.exceptionThrown') errors.push(m.params.exceptionDetails?.exception?.description || m.params.exceptionDetails?.text);
});
const cdp = (method, params = {}) => new Promise((res, rej) => {
  const id = ++seq; wait.set(id, (m) => (m.error ? rej(new Error(`${method}: ${m.error.message}`)) : res(m.result)));
  ws.send(JSON.stringify({ id, method, params }));
});

fs.mkdirSync(out, { recursive: true });
await cdp('Page.enable'); await cdp('Runtime.enable');
await cdp('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: scheme }] });
for (const sn of sizes) {
  const s = SIZES[sn];
  await cdp('Emulation.setDeviceMetricsOverride', { width: s.width, height: s.height, deviceScaleFactor: s.scale, mobile: s.mobile });
  await cdp('Emulation.setTouchEmulationEnabled', { enabled: s.mobile });
  await cdp('Emulation.setUserAgentOverride', { userAgent: s.ua || '' });
  for (const p of pages) {
    errors.length = 0;
    await cdp('Page.navigate', { url: base + p });
    await sleep(2500);	// 等模擬資料、圖表畫完
    const { result } = await cdp('Runtime.evaluate', { expression: 'JSON.stringify([document.documentElement.scrollWidth, document.documentElement.scrollHeight])', returnByValue: true });
    const [sw, sh] = JSON.parse(result.value);
    const opt = { format: 'png' };
    if (full) opt.clip = { x: 0, y: 0, width: s.width, height: sh, scale: 1 }, opt.captureBeyondViewport = true;
    const shot = await cdp('Page.captureScreenshot', opt);
    const file = path.join(out, `${p.replace(/[^A-Za-z0-9_.-]/g, '_')}.${sn}.${scheme}.png`);
    fs.writeFileSync(file, Buffer.from(shot.data, 'base64'));
    console.log(`${file}  寬 ${sw}${sw > s.width ? '  ⚠ 橫向溢出' : ''}${errors.length ? '  JS 錯誤：' + [...new Set(errors)].join(' | ') : ''}`);
  }
}
ws.close(); br.kill();
await sleep(500);
try { fs.rmSync(prof, { recursive: true, force: true }); } catch { /* Edge 可能還鎖著，留在暫存區 */ }
