/* padavan-tw 系統：路由器本身（docs/HANDOFF-UI.md 5.5） */
var SY = { repo: 'candy999/padavan-tw' };
var SY_DAYS = ['日', '一', '二', '三', '四', '五', '六'];

function page_init() {
	var U = TW;
	var h = U.pageHead({ title: '系統', sub: U.esc(U.unent(NV.productid)) + ' · 韌體 ' + U.esc(U.unent(NV.firmver)),
		actions: U.button('重開機', { icon: 'restart', onclick: 'TW.rebootRouter()' }) + U.button('登出', { icon: 'power', onclick: 'logout()' }) });
	h += '<div class="tw-grid-2">' + sy_fw_card() + sy_backup_card() + '</div>';
	h += sy_cpu_card();
	h += '<div class="tw-grid-2">' + sy_pwd_card() + sy_reboot_card() + '</div>';
	h += '<div class="tw-grid-2">' + sy_time_card() + sy_misc_card() + '</div>';
	if (NV.zram !== '') h += sy_mem_card();	// 4.4 版沒有
	U.mount(h);
	sy_fw_show(null);
	sy_oc_init();
	U.api('router').then(function (r) {
		var e = U.$('sy-uptime');
		if (e && r && r.uptime_s != null) e.textContent = U.fmtUp(r.uptime_s);
	});
}

/* ---------- 韌體更新 ---------- */
function sy_fw_card() {
	var U = TW;
	return U.card({ id: 'firmware', title: '韌體更新', body: '<dl class="tw-kv"><dt>目前版本</dt><dd>' + U.esc(U.unent(NV.firmver)) + '</dd><dt>已運作</dt><dd id="sy-uptime">--</dd></dl>' +
		'<div id="sy-fw"></div><div class="tw-actions">' + U.button('檢查更新', { icon: 'search', id: 'sy-fw-btn', onclick: 'sy_fw_check()' }) +
		U.button('選擇檔案更新', { icon: 'upload', href: 'tw_firmware.asp' }) + '</div>' +
		'<div class="tw-small tw-muted">「檢查更新」由這個瀏覽器向 GitHub 查詢，路由器本身不需要連外。更新前請先備份設定。</div>' });
}
function sy_fw_show(r) {
	var U = TW, h = '';
	if (!r) h = '';
	else if (r.loading) h = U.stateBox('loading', '正在向 GitHub 查詢…');
	else if (r.error) h = U.stateBox('error', '無法連到 GitHub（' + r.error + '）。這台電腦要能上網才查得到。');
	else if (r.none) h = U.stateBox('empty', '還沒有發布正式版本。測試版可以在 GitHub Actions 下載。') + '<div class="tw-actions">' + U.button('開啟 GitHub', { small: true, href: 'https://github.com/' + SY.repo + '/actions' }) + '</div>';
	else {
		// 版本字串是「核心版本-編號_提交」，沒有發布日期：用發布檔名裡的提交編號（-<7 碼>.trx）判斷是不是同一版
		var cur = U.unent(NV.firmver), tag = r.tag_name || '', m = /_([0-9a-f]{7})$/.exec(cur), sha = m && m[1];
		var same = !!tag && (cur.indexOf(tag.replace(/^v/, '')) >= 0 || !!sha && (r.assets || []).some(function (a) { return String(a.name || '').indexOf('-' + sha + '.trx') >= 0; }));
		// 測試版（GitHub Actions 編的）比最新正式版還新時不叫人「更新」回舊版（12/16 CR6608 刷 cc83912 後顯示「有新版本」）
		if (!same && (r.ahead == 'ahead' || r.ahead == 'identical')) {
			U.set('sy-fw', U.conclusion({ state: 'ok', title: r.ahead == 'identical' ? '已經是最新版本' : '目前是測試版，比最新正式版還新',
				sub: U.esc('最新正式版：' + tag + (r.published_at ? ' · ' + r.published_at.slice(0, 10) : '')) }));
			return;
		}
		h = U.conclusion({ state: same ? 'ok' : 'warn', title: same ? '已經是最新版本' : '有新版本：' + tag, sub: U.esc((r.name || '') + (r.published_at ? ' · ' + r.published_at.slice(0, 10) : '')) });
		if (!same && r.body) h += '<details><summary class="tw-small">更新說明</summary><pre style="white-space:pre-wrap;background:var(--surface-2);color:var(--text);border:0;border-radius:8px;padding:12px;font-size:12.5px;max-height:240px;overflow:auto">' + U.esc(r.body) + '</pre></details>';
		if (!same) h += '<div class="tw-actions">' + U.button('下載新版本', { small: true, href: r.html_url }) + U.button('先備份設定', { small: true, href: 'Settings_' + U.unent(NV.productid) + '.CFG' }) + '</div>';
	}
	U.set('sy-fw', h);
}
function sy_fw_check() {
	var b = TW.$('sy-fw-btn'); b.disabled = true;
	sy_fw_show({ loading: true });
	TW.latestRelease(SY.repo).then(function (r) {
		// 目前的提交跟最新正式版比（GitHub compare：ahead／identical／behind／diverged）；查不到就照舊只比檔名
		var m = /_([0-9a-f]{7})$/.exec(TW.unent(NV.firmver)), tag = r && r.tag_name;
		if (!m || !tag) return r;
		return fetch('https://api.github.com/repos/' + SY.repo + '/compare/' + encodeURIComponent(tag) + '...' + m[1], { cache: 'no-store', credentials: 'omit' })
			.then(function (x) { return x.ok ? x.json() : null; }).then(function (c) { if (c && c.status) r.ahead = c.status; return r; }, function () { return r; });
	}).then(function (r) { b.disabled = false; sy_fw_show(r); }, function (e) { b.disabled = false; sy_fw_show({ error: e.message || '連線失敗' }); });
}

/* ---------- 備份與還原 ---------- */
function sy_backup_card() {
	var U = TW;
	return U.card({ id: 'backup', title: '備份與還原', body: '<p class="tw-small">設定檔包含 Wi-Fi 密碼、PPPoE 帳號密碼等，請妥善保存。</p><div class="tw-actions">' +
		U.button('下載設定檔', { primary: true, icon: 'download', href: 'Settings_' + U.unent(NV.productid) + '.CFG' }) + U.button('從設定檔還原', { icon: 'upload', href: 'Advanced_SettingBackup_Content.asp' }) + '</div>' +
		'<div class="tw-small tw-muted">恢復原廠設定也在 <a href="Advanced_SettingBackup_Content.asp">備份與還原頁</a>：會清除所有設定，Wi-Fi 與管理密碼都會變回預設。</div>' });
}

/* ---------- 管理密碼 ---------- */
function sy_pwd_card() {
	var U = TW;
	var b = '<div class="tw-small">登入帳號：<b>' + U.esc(U.unent(NV.http_user)) + '</b></div>' +
		'<div class="tw-field"><label for="sy-p1">新的管理密碼</label><div class="tw-pwd"><input type="password" id="sy-p1" maxlength="64" autocomplete="new-password"></div></div>' +
		'<div class="tw-field"><label for="sy-p2">再輸入一次</label><div class="tw-pwd"><input type="password" id="sy-p2" maxlength="64" autocomplete="new-password"></div>' +
		'<div class="tw-help">至少 8 個字元。這是登入這個後台與 SSH 的密碼，不是 Wi-Fi 密碼。</div></div><div id="sy-p-err" class="tw-small" style="color:var(--bad)"></div>' +
		'<div class="tw-actions">' + U.button('變更密碼', { onclick: 'sy_pwd_apply()' }) + U.button('遠端管理、SSH 等存取設定', { small: true, ghost: true, href: 'Advanced_Services_Content.asp' }) + '</div>';
	return U.card({ id: 'admin-pw', title: '管理密碼', body: b });
}
function sy_pwd_apply() {
	var U = TW, a = U.$('sy-p1').value, b = U.$('sy-p2').value, err = U.$('sy-p-err');
	err.textContent = '';
	if (a.length < 8) { err.textContent = '至少 8 個字元'; return; }
	if (a != b) { err.textContent = '兩次輸入的密碼不一樣'; return; }
	if (/[^\x21-\x7e]/.test(a)) { err.textContent = '只能用英文字母、數字與符號（不能有空白或中文）'; return; }
	U.apply({ sid: 'General;', fields: { http_passwd: a }, title: '變更管理密碼？', danger: true, ok: '變更密碼',
		impacts: ['套用後要用新密碼重新登入這個後台', 'SSH 登入密碼也會一起改', '忘記密碼只能按路由器的 Reset 鍵恢復原廠設定'],
		confirmText: '我已經記下新密碼' });
}

/* ---------- 定時重開機 ---------- */
function sy_reboot_card() {
	var U = TW, s = NV.rb || '11111110400', on = NV.rb_on == '1';
	var hh = s.substr(7, 2) || '04', mm = s.substr(9, 2) || '00';
	var b = '<label class="tw-switch"><input type="checkbox" id="sy-rb"' + (on ? ' checked' : '') + '><span class="tw-track"></span>定時重新開機</label>' +
		'<div class="tw-field"><span class="tw-field-label">哪幾天</span><div class="tw-inline">' + SY_DAYS.map(function (d, i) {
			return '<label class="tw-small" style="display:inline-flex;gap:4px;align-items:center;min-height:36px"><input type="checkbox" id="sy-rb-d' + i + '"' + (s.charAt(i) == '1' ? ' checked' : '') + '>週' + d + '</label>';
		}).join('') + '</div></div>' +
		'<div class="tw-field"><label for="sy-rb-t">時間</label><input type="time" id="sy-rb-t" value="' + hh + ':' + mm + '" style="width:140px"></div>' +
		'<div class="tw-help">長時間運作偶爾會變慢的話可以開。重開機約 1～2 分鐘不能上網，建議挑半夜。</div>' +
		'<div class="tw-actions">' + U.button('套用', { onclick: 'sy_reboot_apply()' }) + '</div>';
	return U.card({ id: 'reboot-sched', title: '定時重開機', body: b });
}
function sy_reboot_apply() {
	var U = TW, on = U.$('sy-rb').checked, days = '', t = (U.$('sy-rb-t').value || '04:00').split(':');
	for (var i = 0; i < 7; i++) days += U.$('sy-rb-d' + i).checked ? '1' : '0';
	if (on && days == '0000000') { U.toast('請至少選一天', 'bad'); return; }
	var v = days + ('0' + t[0]).slice(-2) + ('0' + t[1]).slice(-2);
	U.apply({ sid: 'General;', fields: { reboot_schedule_enable: on ? '1' : '0', reboot_schedule: v }, title: '套用定時重開機？',
		impacts: [on ? '每週' + SY_DAYS.filter(function (d, i) { return days.charAt(i) == '1'; }).join('、') + ' ' + t.join(':') + ' 自動重開機，約 1～2 分鐘不能上網' : '關閉定時重開機', '套用時不會重開機'] });
}

/* ---------- 時間 ---------- */
function sy_time_card() {
	var U = TW, now = typeof uptimeStr == 'string' ? uptimeStr.split('(')[0] : '';
	return U.card({ id: 'time', title: '時間', body: '<dl class="tw-kv"><dt>路由器時間</dt><dd>' + U.esc(now) + '</dd><dt>時區</dt><dd>' + U.esc(NV.tz == 'CCT-8' ? '台北（UTC+8）' : NV.tz) + '</dd>' +
		'<dt>自動對時</dt><dd>' + U.esc([NV.ntp0, NV.ntp1].filter(Boolean).join('、') || '--') + '</dd></dl>' +
		'<div class="tw-small tw-muted">時間會自動和國家時間與頻率標準實驗室（time.stdtime.gov.tw）同步。</div>' +
		'<div class="tw-actions">' + U.button('時區與對時設定', { small: true, ghost: true, href: 'Advanced_System_Content.asp' }) + '</div>' });
}

/* ---------- 燈號、語言、電源 ---------- */
function sy_misc_card() {
	var U = TW;
	var b = '<label class="tw-switch"><input type="checkbox" id="sy-led"' + (NV.led != '0' ? ' checked' : '') + ' onchange="sy_led(this)"><span class="tw-track"></span>路由器燈號</label>' +
		'<div class="tw-help" style="margin-top:-8px">放在臥室嫌亮可以關掉；不影響網路。</div>' +
		'<div class="tw-field"><label for="select_lang">語言（原始設定頁）</label><div class="tw-inline"><select id="select_lang" style="width:auto">' + LANG_OPTS + '</select>' +
		'<input type="hidden" id="preferred_lang" value="' + U.esc(NV.lang) + '">' + U.button('切換', { small: true, onclick: 'submit_language()' }) + '</div>' +
		'<div class="tw-help">新介面目前只有繁體中文；切換語言會影響「進階設定」裡的原始頁面。</div></div>' +
		'<hr class="tw-sep"><div class="tw-actions">' + U.button('重開機', { icon: 'restart', onclick: 'TW.rebootRouter()' }) + U.button('關機', { icon: 'power', onclick: 'shutdown()' }) + U.button('登出', { onclick: 'logout()' }) + '</div>';
	return U.card({ id: 'led', title: '燈號、語言與電源', body: b });
}
function sy_led(el) {
	var v = el.checked ? '1' : '0';
	TW.apply({ sid: 'General;', fields: { front_led_all: v }, title: v == '1' ? '打開燈號？' : '關閉燈號？', impacts: ['只影響路由器前面的燈，網路不會中斷'] })
		.then(function (y) { if (!y) el.checked = !el.checked; });
}

/* ---------- 壓縮記憶體（zram，5.10；rc 的 tw_zram.c） ---------- */
var SY_ZRAM = [['0', '關閉（預設）'], ['2', '自動：記憶體快滿才開'], ['1', '一直開']];
function sy_mem_card() {
	var U = TW, on = NV.zram_st == '1';
	return U.card({ id: 'memory', title: '記憶體', body: '<div class="tw-field"><label for="sy-zram">壓縮記憶體</label><div class="tw-inline"><select id="sy-zram" style="width:auto">' +
		SY_ZRAM.map(function (o) { return '<option value="' + o[0] + '"' + (NV.zram == o[0] ? ' selected' : '') + '>' + o[1] + '</option>'; }).join('') + '</select>' +
		U.button('套用', { small: true, onclick: 'sy_zram_apply()' }) + '</div>' +
		(NV.zram != '0' || on ? '<div class="tw-small">目前：<b>' + (on ? '開著' : '沒開') + '</b>' + (NV.zram == '0' ? '（等空間足夠把資料搬回來就會關）' : NV.zram == '2' && !on ? '（記憶體還夠用）' : '') + '</div>' : '') +
		'<div class="tw-help">把很久沒用到的資料壓縮後留在記憶體裡，騰出空間。裝了很多外掛、記憶體常常不夠時才需要；壓縮要多用一點 CPU。<br>「自動」：可用記憶體低於 10% 才開；關之前會先算資料搬回來放不放得下，要能剩 20% 以上並維持 10 分鐘才關，不會一直開開關關。</div></div>' });
}
function sy_zram_apply() {
	var v = TW.$('sy-zram').value;
	if (v == NV.zram) { TW.toast('設定沒有改變'); return; }
	TW.apply({ sid: 'General;', fields: { tw_zram: v }, title: v == '2' ? '壓縮記憶體改成自動？' : v == '1' ? '一直開著壓縮記憶體？' : '關閉壓縮記憶體？',
		impacts: ['網路不會中斷', v == '2' ? '平常不會開，可用記憶體低於 10% 才自動打開' : v == '1' ? '馬上打開；記憶體不夠用時會多用一些 CPU' : '壓縮的資料會搬回記憶體；放不下時會等到有空間才關'] });
}

/* ---------- CPU 頻率（自動超頻，docs/AUTO-OC.md） ---------- */
/*
 * 狀態：/tw_api.asp?q=cpuoc（rc 的 tw-oc status-json）；開始／取消：POST /tw_oc_api.cgi op=start|cancel。
 * 校準時路由器會重開好幾次：讀不到狀態時顯示「重新開機中」，每 3 秒自動重試，回來後接著顯示進度。
 * sy_oc_render(r) 只把資料變成 HTML，docs/mockup-cpu-freq.html 用假資料呼叫它
 */
var SY_OC = { r: null, fail: 0, failSince: 0, busy: false, poller: null };

function sy_cpu_card() {
	return TW.card({ id: 'cpu-freq', title: 'CPU 頻率', body: '<div id="sy-oc">' + TW.stateBox('loading') + '</div>' });
}
function sy_oc_fetch() {
	return fetch('/tw_api.asp?q=cpuoc' + (TW.scenario ? '&scenario=' + encodeURIComponent(TW.scenario) : ''), { cache: 'no-store', credentials: 'same-origin', headers: { 'X-TW-Request': '1' } })
		.then(function (x) { if (!x.ok) throw new Error('HTTP ' + x.status); return x.json(); });
}
function sy_oc_post(op) {
	return fetch('/tw_oc_api.cgi', { method: 'POST', credentials: 'same-origin', cache: 'no-store',
		headers: { 'Content-Type': 'application/x-www-form-urlencoded', 'X-TW-Request': '1' }, body: 'op=' + op })
		.then(function (x) { return x.json(); });
}
function sy_oc_init() {
	SY_OC.poller = TW.poll(function () {
		return sy_oc_fetch().then(function (r) {
			SY_OC.r = r; SY_OC.fail = 0; SY_OC.failSince = 0;
			TW.set('sy-oc', sy_oc_render(r));
		}, function () {
			SY_OC.fail++;
			if (!SY_OC.failSince) SY_OC.failSince = Date.now();
			TW.set('sy-oc', sy_oc_render(SY_OC.r, { down: (Date.now() - SY_OC.failSince) / 1000 }));
		});
	}, 3000);
}

/* 頻率與時間的小工具 */
function sy_oc_mhz(v) { return v ? v + ' MHz' : '--'; }
function sy_oc_date(ts) {
	if (!ts || ts < 1600000000) return '時間不明';
	var d = new Date(ts * 1000), p = function (n) { return (n < 10 ? '0' : '') + n; };
	return (d.getFullYear() != new Date().getFullYear() ? d.getFullYear() + '/' : '') + (d.getMonth() + 1) + '/' + d.getDate() + ' ' + p(d.getHours()) + ':' + p(d.getMinutes());
}
function sy_oc_dur(sec) {
	if (sec == null || isNaN(sec)) return '--';
	sec = Math.max(0, Math.round(sec));
	if (sec < 90) return '不到 2 分鐘';
	return TW.fmtDur(Math.round(sec / 60) * 60);
}
/* 降頻紀錄「時間:從:到:原因」→ 句子 */
function sy_oc_downs(s) {
	var why = { calc: '背景檢查發現計算錯誤', crash: '開機後 10 分鐘內連續當機兩次', power: '剛換頻率不久又斷電或當機' };
	return String(s || '').split(' ').filter(Boolean).map(function (e) {
		var a = e.split(':');
		return { ts: +a[0], text: sy_oc_date(+a[0]) + ' ' + (why[a[3]] || '偵測到不穩定') + '，自動從 ' + a[1] + ' 降到 ' + a[2] + ' MHz' };
	}).reverse();
}
/* 校準紀錄「1020:ok,1040:calc,1040:c-ok」→ 小標籤 */
function sy_oc_hist(s) {
	var name = { ok: '通過', calc: '算錯', crash: '當機', hang: '當機（整台停住，拔電後才恢復）',
		'c-ok': '確認通過', 'c-calc': '確認時算錯', 'c-crash': '確認時當機', 'c-hang': '確認時當機（整台停住，拔電後才恢復）' };
	var it = String(s || '').split(',').filter(Boolean);
	if (!it.length) return '';
	return '<ol class="tw-steps" aria-label="每一級的結果">' + it.map(function (e) {
		var a = e.split(':'), ok = /ok$/.test(a[1]);
		return '<li' + (ok ? '' : ' style="background:var(--warn-soft);color:var(--text)"') + '>' + TW.esc(a[0] + ' MHz ' + (name[a[1]] || a[1])) + '</li>';
	}).join('') + '</ol>';
}
/* 上一次校準沒有正常完成時的說明：發生什麼、現在安不安全、可以怎麼做 */
function sy_oc_last_note(r) {
	var cur = sy_oc_mhz(r.applied || r.cpu), last = r.last || '';
	var m = {
		interrupted: ['warn', '上次的自動超頻在中途被打斷（可能是停電或拔了電源）。', '已經回到原本的 ' + cur + '，現在可以正常使用。想要的話可以挑沒人用網路的時候再測一次。'],
		cancel: ['', '上次的自動超頻已經取消。', '已經回到原本的 ' + cur + '，什麼都不用做。'],
		moved: ['warn', '設定檔是從別台路由器還原的，那台的超頻結果不適用這台。', '已經改用 1000 MHz，可以正常使用；需要的話請重新測試。'],
		range: ['warn', '設定的頻率不在這台能用的範圍內。', '已經改用 1000 MHz，可以正常使用；需要的話請重新測試。'],
		tries: ['warn', '超頻後的頻率開機不穩定。', '已經改用 1000 MHz，可以正常使用；需要的話請重新測試。']
	}[last];
	if (!m && last.indexOf('error') === 0) m = ['warn', '上次的自動超頻沒有完成（' + (last.split(':')[1] == 'setup' ? '測試程式無法執行，可能是記憶體不夠' : '原因：' + last.slice(6)) + '）。', '已經回到原本的 ' + cur + '，可以正常使用；可以稍後再試一次。'];
	if (!m) return '';
	return '<div class="tw-note' + (m[0] ? ' tw-s-' + m[0] : '') + '"><b>' + TW.esc(m[1]) + '</b>' + TW.esc(m[2]) + '</div>';
}

function sy_oc_render(r, net) {
	var U = TW, h = '';
	net = net || {};

	/* 讀不到狀態 */
	if (net.down != null) {
		var wasCal = r && (r.cal || (r.start && /check|stop|reboot/.test(r.start.stage)));
		if (!wasCal) return U.stateBox('error', '讀不到 CPU 頻率的狀態，稍後會自動重試');
		if (net.down < 900)
			return U.conclusion({ state: 'unknown', title: '路由器正在重新開機（自動超頻的一部分）',
				sub: '每測一級都會重開一次，約 1～2 分鐘。這個頁面會自己重新連線，不用關掉。已經等了 ' + U.esc(sy_oc_dur(net.down)) }) +
				'<div class="tw-bar" style="margin-top:12px" aria-hidden="true"><i style="width:' + Math.min(100, net.down / 1.2) + '%"></i></div>';
		return U.conclusion({ state: 'warn', title: '路由器已經 ' + sy_oc_dur(net.down) + ' 沒有回應',
			sub: '可能是測試的頻率太高，整台停住了。頻率太高時連負責自動重開的看門狗也會跟著停，這時燈會全暗、機身摸起來是涼的，不會自己回來。' }) +
			'<div class="tw-note tw-s-warn" style="margin-top:12px"><b>怎麼辦：</b>拔掉電源 10 秒再插回去。路由器會先用安全的 1000 MHz 開機，記得剛剛在測哪一級，把那一級記成「當機」，' +
			'自動往下退兩級做 1 小時確認，然後完成測試，不用再按一次「開始」。設定不會受影響。</div>';
	}
	if (!r) return U.stateBox('loading');
	if (!r.ok) return U.stateBox('unavailable', '這個韌體沒有提供 CPU 頻率資訊');

	/* 不能自動超頻 */
	if (!r.enabled) {
		if (r.nopage)
			return U.conclusion({ state: 'warn', title: '這台暫時不能自動超頻，固定使用 ' + sy_oc_mhz(r.cpu),
				sub: '換頻率需要在重新開機時記住一小段資料，但這台的開機程式會把它清掉，所以沒辦法安全地換頻率。目前運作正常，不用處理。' });
		return U.conclusion({ state: 'off', title: '目前使用 ' + sy_oc_mhz(r.cpu),
			sub: '這台路由器（或這個韌體）不支援自動超頻' + (r.reason ? '（' + U.esc(r.reason) + '）' : '') + '。' });
	}

	/* 校準中（校準模式開機） */
	if (r.cal && r.calp) return sy_oc_render_cal(r);

	/* 按了開始，還在檢查、準備重開 */
	if (r.start && /check|stop|reboot/.test(r.start.stage) && r.uptime - r.start.t < 300) {
		var st = { check: '正在檢查目前的頻率（約 15 秒）', stop: '正在暫停黑潮 DNS、儲存設定', reboot: '準備重新開機，進入校準模式' }[r.start.stage];
		return U.conclusion({ state: 'unknown', title: '自動超頻準備中', sub: U.esc(st) }) +
			'<ol class="tw-steps" style="margin-top:12px">' + ['check', 'stop', 'reboot'].map(function (k, i) {
				return '<li' + (k == r.start.stage ? ' class="on"' : '') + '>' + ['檢查目前頻率', '暫停黑潮', '重新開機'][i] + '</li>';
			}).join('') + '</ol><div class="tw-actions">' + (r.start.stage != 'reboot' ? U.button('取消', { onclick: 'sy_oc_cancel()' }) : '') + '</div>';
	}

	/* 一般狀態 */
	var done = r.state == 'done', cur = r.applied || r.cpu, stable = +r.stablemax || 0, err = +r.errmin || 0;
	if (!done)
		h += U.conclusion({ state: 'off', title: '目前使用 ' + sy_oc_mhz(cur) + '（還沒測試）',
			sub: '按「開始自動超頻」，路由器會自己找出這台能長期穩定運作的最高頻率，之後一直用那個頻率。' });
	else if (cur < stable)
		h += U.conclusion({ state: 'warn', title: '這台的穩定極限原本是 ' + stable + ' MHz，後來自動降到 ' + cur + ' MHz',
			sub: '背景檢查發現不穩定時會自動往下降，不會自己往上調。想重新找出極限可以按「再次完整測試」。' });
	else
		h += U.conclusion({ state: 'ok', title: err ? '這台的穩定極限是 ' + stable + ' MHz，從 ' + err + ' MHz 開始出錯，現在使用 ' + cur + ' MHz'
				: '這台測到 ' + stable + ' MHz 都沒有出錯，現在使用 ' + cur + ' MHz',
			sub: '每 10 分鐘會在背景檢查一次（只要幾秒、不影響上網），發現算錯會自動降一級。' });

	if (r.dn) h += '<div class="tw-note tw-s-warn" style="margin-top:12px"><b>剛剛自動降頻：</b>背景檢查在 ' + r.dn.from + ' MHz 發現計算錯誤，已經改用 ' + r.dn.to + ' MHz。確認新頻率正常後會記錄下來。</div>';
	if (r.start && r.start.stage == 'error' && r.uptime - r.start.t < 900) {
		var em = { precheck: '開始前檢查目前的頻率時發現計算錯誤，所以沒有開始測試' + (cur > r.base ? '，並且已經自動降一級' : '') + '。',
			setup: '測試程式無法執行（可能是記憶體不夠），沒有開始。可以稍後再試。', busy: '背景檢查正在進行，請過一分鐘再按一次。',
			nopage: '這台暫時不能自動超頻。', kernel: '核心不接受設定，沒有開始。' }[r.start.msg] || '沒有開始（' + U.esc(r.start.msg) + '）。';
		h += '<div class="tw-note tw-s-warn" style="margin-top:12px"><b>上次按的「開始」沒有執行：</b>' + U.esc(em) + '目前頻率不變，網路正常。</div>';
	} else if (r.start && r.start.stage == 'cancel' && r.uptime - r.start.t < 600)
		h += '<div class="tw-note" style="margin-top:12px">已經取消，什麼都沒有改。</div>';
	h += sy_oc_last_note(r) ? '<div style="margin-top:12px">' + sy_oc_last_note(r) + '</div>' : '';

	h += '<dl class="tw-kv" style="margin-top:16px"><dt>目前頻率</dt><dd>' + sy_oc_mhz(r.cpu || cur) + '</dd>' +
		'<dt>晶振</dt><dd>' + r.xtal + ' MHz（每調一級 ' + r.step + ' MHz，最低 ' + r.base + ' MHz）</dd>' +
		'<dt>最高穩定頻率</dt><dd>' + (stable ? stable + ' MHz' : '還沒測試') + '</dd>' +
		'<dt>最低出錯頻率</dt><dd>' + (err ? err + ' MHz' : (done ? '沒有找到' : '還沒測試')) + '</dd>' +
		'<dt>上次測試</dt><dd>' + (r.date && +r.date ? U.esc(sy_oc_date(+r.date)) : '從未') + '</dd>' +
		(r.bg && r.bg.t ? '<dt>背景檢查</dt><dd>' + U.esc(sy_oc_date(r.bg.t)) + ' · ' + (r.bg.result == 'pass' ? '正常' : '發現問題') + '</dd>' : '') + '</dl>';

	if (done && r.hist) h += '<details style="margin-top:12px"><summary class="tw-small">上次測試每一級的結果</summary><div style="margin-top:8px">' + sy_oc_hist(r.hist) + '</div></details>';

	var downs = sy_oc_downs(r.down);
	if (downs.length)
		h += '<h3 class="tw-small" style="margin:16px 0 6px;font-weight:600">自動降頻紀錄</h3><ul class="tw-small" style="margin:0;padding-left:18px">' +
			downs.map(function (d) { return '<li>' + U.esc(d.text) + '</li>'; }).join('') + '</ul>';

	h += '<div class="tw-actions" style="margin-top:16px">' + U.button(done ? '再次完整測試' : '開始自動超頻', { primary: !done, icon: 'gauge', onclick: 'sy_oc_start()' }) + '</div>' +
		'<div class="tw-small tw-muted">整個測試約 2～4 小時，路由器會重開好幾次、網路斷斷續續。頻率只會在發現不穩定時自動往下降，不會自己往上調。</div>';
	return h;
}

/* 校準進行中的畫面 */
function sy_oc_render_cal(r) {
	var U = TW, p = r.calp, t = r.test || {}, q = p.m == 'quick';
	var cur = +p.cur, pass = +p.pass, base = r.base, step = r.step;
	var warm = q ? 30 : p.warm, durUp = q ? 90 : p.dur_up, durCf = q ? 240 : p.dur_cf, boot = 90;
	var confirm = p.ph == 'confirm';
	var stepNo = String(p.log || '').split(',').filter(Boolean).length + 1;
	var el = (r.now && +p.t0) ? r.now - p.t0 : (+p.el || 0) + (r.uptime || 0);
	var total = t.total || (warm + (confirm ? durCf : durUp)), done = t.elapsed || 0;
	var left = Math.max(0, total - done) + 60 + (confirm ? 0 : durCf + warm + boot) + 2 * boot;
	var title = confirm ? '正在確認 ' + cur + ' MHz 能長時間穩定' : '正在測試 ' + cur + ' MHz';
	var sub = confirm ? '已經找到極限附近：' + (p.F ? p.F + ' MHz 出錯，' : '') + '現在用 1 小時確認 ' + cur + ' MHz 沒問題'
		: (pass > base ? '已通過 ' + pass + ' MHz，' : '從 ' + base + ' MHz 開始，') + '這是第 ' + stepNo + ' 級';
	var ph = { warmup: '熱機中（讓晶片熱起來，最容易出問題的時候）', load: '壓力測試與驗算中', mixed: '壓力測試與驗算中（加上加密連線）', idle: '閒置一段時間再檢查', toggle: '忙碌與閒置快速切換中', done: '這一級測完了，準備重新開機' }[t.phase] || '正在開機、準備測試';
	var pct = total ? Math.min(100, Math.round(done * 100 / total)) : 0;
	var h = U.conclusion({ state: 'unknown', title: title, sub: U.esc(sub) });
	h += '<div style="margin-top:14px"><div class="tw-small" style="display:flex;justify-content:space-between;gap:8px"><span>' + U.esc(ph) + '</span><span class="tw-num">' + pct + '%</span></div>' +
		'<div class="tw-bar" role="progressbar" aria-valuemin="0" aria-valuemax="100" aria-valuenow="' + pct + '" aria-label="這一級的進度"><i style="width:' + pct + '%"></i></div></div>';
	h += '<dl class="tw-kv" style="margin-top:16px"><dt>測試頻率</dt><dd>' + cur + ' MHz' + (confirm ? '（確認階段）' : '（第 ' + stepNo + ' 級）') + '</dd>' +
		'<dt>已經過</dt><dd>' + U.esc(sy_oc_dur(el)) + '</dd>' +
		'<dt>預估還要</dt><dd>' + (confirm ? '約 ' + U.esc(sy_oc_dur(left)) : '至少 ' + U.esc(sy_oc_dur(left)) + '（往上還能過幾級不知道，每多一級約 ' + Math.round((boot + warm + durUp) / 60) + ' 分鐘）') + '</dd>' +
		(p.F ? '<dt>開始出錯</dt><dd>' + p.F + ' MHz（' + ({ crash: '當機', hang: '當機，整台停住、拔電後才恢復' }[p.Ft] || '計算錯誤') + '）</dd>' : '') + '</dl>';
	if (p.log) h += '<div style="margin-top:12px">' + sy_oc_hist(p.log) + '</div>';
	h += '<div class="tw-note" style="margin-top:12px"><b>測試期間：</b>網路會斷斷續續，黑潮 DNS 暫停（改用網路業者的 DNS），每測一級路由器會自己重開一次，這個頁面會自動重新連線。請不要拔電源；中途停電的話，正在測的那一級會被當成當機，開機後自動往下退兩級接著做完。</div>';
	h += '<div class="tw-actions">' + U.button('取消', { danger: true, onclick: 'sy_oc_cancel()' }) + '</div>' +
		'<div class="tw-small tw-muted">取消後會重開一次，回到測試前的頻率。</div>';
	return h;
}

function sy_oc_start() {
	var U = TW, r = SY_OC.r || {};
	var again = r.state == 'done';
	U.dialog({ title: again ? '再次完整測試 CPU 頻率？' : '開始自動超頻？', ok: '開始', danger: true,
		body: '<p>路由器會從 ' + (r.base || 1000) + ' MHz 開始一級一級往上試，每一級都會重新開機、壓力測試約 15 分鐘，找到開始出錯的頻率後，再往下退一兩級確認 1 小時。' +
			'最後用這台能長期穩定的最高頻率。</p><p class="tw-small tw-muted">' + (again ? '目前的結果會在測完後被新的結果取代；中途取消會回到現在的 ' + (r.applied || r.cpu) + ' MHz。' : '中途取消會回到現在的頻率。') +
			'中途停電的話，正在測的那一級會被當成當機，開機後自動往下退兩級接著做完。' + '</p>',
		impacts: ['整個過程約 2～4 小時，路由器會重新開機好幾次', '這段時間網路斷斷續續，視訊、遊戲、下載都會中斷', '黑潮 DNS 暫停，測完會自動恢復', '請挑沒有人用網路的時候（例如半夜），也不要拔電源'],
		confirmText: '現在沒有人需要用網路' }).then(function (yes) {
		if (!yes) return;
		sy_oc_post('start').then(function (x) {
			if (x && x.ok) { U.toast('已開始：先檢查目前的頻率'); if (SY_OC.r) SY_OC.r.start = { stage: 'check', t: SY_OC.r.uptime }; TW.set('sy-oc', sy_oc_render(SY_OC.r)); return; }
			var em = { running: '測試已經在進行中', nopage: '這台暫時不能自動超頻', disabled: '這台不支援自動超頻', safe: '只能從區網或 VPN 登入後操作', origin: '請重新整理頁面後再試', post: '請重新整理頁面後再試' }[x && x.err];
			U.toast(em || '無法開始（' + ((x && x.err) || '未知原因') + '）', 'bad');
		}, function () { U.toast('連不到路由器，請稍後再試', 'bad'); });
	});
}
function sy_oc_cancel() {
	var U = TW;
	U.dialog({ title: '取消自動超頻？', ok: '取消測試', cancel: '繼續測試', danger: true,
		impacts: ['路由器會在這一級停下來，重新開機一次（約 1～2 分鐘）', '回到測試前的頻率，黑潮 DNS 會自動恢復', '這次測到的結果不會保留'] }).then(function (yes) {
		if (!yes) return;
		sy_oc_post('cancel').then(function (x) {
			U.toast(x && x.ok ? '已送出取消，路由器會在幾秒內重開' : '現在沒有在測試（可能正在重新開機，請稍後再按一次）', x && x.ok ? 'ok' : 'warn');
		}, function () { U.toast('連不到路由器（可能正在重新開機），請稍後再按一次', 'warn'); });
	});
}
