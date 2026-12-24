/*
 * padavan-tw：斷線自動處理（docs/WAN-BACKUP.md）：依序修網路線（重新連線、重開 ONU、重開路由器），背後一直監控網路線恢復了沒、一直找手機熱點
 * 放在「網際網路」頁的「網路線斷了怎麼辦」。判斷與動作都在 rc 的 tw_wanbk.c。
 * 狀態與名單從 /tw_api.asp?q=wanbk 讀，修改用 POST /tw_bk_api.cgi；密碼只寫不讀，頁面拿不到已存的密碼。
 */
var BK = { r: null, scan: null };
var BK_MAX = 8;

function bk_min(s) { return s < 60 ? '不到 1 分鐘' : Math.floor(s / 60) + ' 分鐘'; }
function bk_busy() { return BK.r && BK.r.on && /^(search|up|back|verify)$/.test(BK.r.state); }

function bk_load() { return TW.api('wanbk').then(function (r) { BK.r = r; bk_draw(); in_status(); }); }

/* 頁面最上面的結論：備援動作中才蓋過原本的「正在用網路線上網」 */
function bk_now() {
	var U = TW, r = BK.r, h;
	if (!bk_busy()) return '';
	if (r.state == 'up') h = U.conclusion({ state: 'warn', title: '網路線斷了，正在用「' + r.cur + '」的網路', sub: '已經用了 ' + bk_min(r.used_s) + '。網路線恢復後' + (r.hold_min < 0 ? '由你決定什麼時候切回' : '會自動切回') });
	else if (r.state == 'verify') h = U.conclusion({ state: 'warn', title: '網路線好了，正在切回', sub: '通常半分鐘內完成。不通的話會退回「' + r.cur + '」' });
	else if (r.state == 'back') h = U.conclusion({ state: 'ok', title: '網路線好了，目前仍用「' + r.cur + '」', sub: r.back_s < 0 ? '你設定成不自動切回，準備好再按「現在就切回」' : r.back_s > 0 ? '約 ' + Math.ceil(r.back_s / 60) + ' 分鐘後切回，切換時網路會斷一下' : '馬上切回，切換時網路會斷一下' });
	else if (!r.sw.phone) h = U.conclusion({ state: 'bad', title: '網路線斷了，正在自動處理', sub: '沒有開手機備援，要等網路線恢復' });
	else h = U.conclusion({ state: 'bad', title: '網路線斷了，正在搶修，也在找手機熱點', sub: '會一直找到接上或網路線恢復為止。現在打開手機熱點也來得及，通常 1～2 分鐘會接上' });
	return h + bk_steps(r);
}
var BK_STEP = { redial: '重新連線', port: '重開網路孔', onu: '重開 ONU', reboot: '重開路由器' };
/* 三件事同時進行：修一次做一件；監控、找手機一直不停 */
function bk_steps(r) {
	var U = TW, back = r.state == 'back' || r.state == 'verify', up = r.state == 'up' || back, s = [
		[back ? 'ok' : 'bad', '修網路線', back ? '修好了' : r.wire.why, back ? '' : '斷線 ' + bk_min(r.wire.down_s),
			(r.wire.steps || []).map(function (x) { return U.chip({ fail: 'off', run: 'info', ok: 'ok' }[x[1]], BK_STEP[x[0]] + { fail: '：沒用', run: '：進行中', ok: '：有效' }[x[1]]); }).join('')],
		[back ? 'ok' : 'run', '監控恢復', back ? '背景測試過，可以上網' : r.wire.probe, back || !r.wire.next_s ? '' : r.wire.next_s + ' 秒後再看', '']];
	if (r.sw.phone) s.push([up ? 'ok' : 'run', '找手機', up ? '接上「' + r.cur + '」，' + (r.band == 5 ? '5G' : '2.4G') + '，訊號' + U.signal(r.rssi).label : '還沒看到：' + r.list.map(function (a) { return a.ssid; }).join('、'), up ? '' : r.tries ? '找過 ' + r.tries + ' 次' : r.phone_min + ' 分鐘後開始', '']);
	s.push([up ? 'ok' : 'wait', '連著的設備', up ? '可以上網' : '等網路線或手機，哪個先通就用哪個', '', '']);
	return '<ul class="tw-bk-steps">' + s.map(function (x) {
		return '<li class="tw-bk-' + x[0] + '"><span class="tw-bk-ico">' + U.icon({ ok: 'check', bad: 'x', run: 'search', wait: 'clock' }[x[0]], 16) + '</span><div><b>' + x[1] + '</b><span>' + U.esc(x[2]) + '</span>' + (x[4] ? '<p>' + x[4] + '</p>' : '') + '</div><small>' + U.esc(x[3]) + '</small></li>'; }).join('') + '</ul>' +
		(r.state == 'back' ? '<div class="tw-actions">' + U.button('現在就切回', { small: true, icon: 'link', onclick: "bk_do('wire')" }) + '</div>' : '');
}

function bk_card() {
	return TW.card({ id: 'backup', title: '網路線斷了怎麼辦', bodyId: 'bk-body', body: '' });
}
function bk_sel(id, v, l, js) {
	return '<select id="' + id + '"' + (js ? ' onchange="' + js + '"' : '') + '>' + l.map(function (o) { return '<option value="' + o[0] + '"' + (v == o[0] ? ' selected' : '') + '>' + o[1] + '</option>'; }).join('') + '</select>';
}
/* 一個可以單獨開關的步驟 */
function bk_sec(k, title, when, desc, more) {
	var r = BK.r;
	return '<li><div class="tw-bk-h"><label class="tw-switch"><input type="checkbox"' + (r.sw[k] ? ' checked' : '') + ' onchange="bk_sw(\'' + k + '\',this.checked)"><span class="tw-track"></span>' + title + '</label><small>' + when + '</small></div><p>' + desc + '</p>' + (r.sw[k] && more ? more : '') + '</li>';
}
function bk_phones(r) {
	var U = TW, n = r.list.length, h;
	h = '<ul class="tw-bk-list">' + r.list.map(function (a, i) {
		var cur = (r.state == 'up' || r.state == 'back') && r.cur == a.ssid;
		return '<li' + (cur ? ' class="on"' : '') + '><span class="tw-bk-phone">' + U.icon('phone', 20) + '</span><div class="tw-bk-n"><b>' + U.esc(a.ssid) + '</b>' + (cur ? U.chip('info', '使用中') : r.testing == i + 1 ? U.chip('info', '試連中') : /^(join|noinet|subnet)$/.test(a.test) ? U.chip('bad', '不能用') : '') +
			'<span>' + (r.testing == i + 1 ? '約 1 分鐘，先別關熱點' : a.test == 'join' ? '找得到但接不上，密碼不對或訊號太弱' : a.test == 'noinet' ? '接得上，但手機沒有網路' : a.test == 'subnet' ? '手機的網段跟這台路由器一樣，請換一支或改區網 IP' : a.test == 'none' ? '剛才沒找到，確認熱點有打開、名稱一樣' : a.test == 'ok' ? '試連成功過' + (a.last_ts ? ' · 上次備援 ' + U.fmtTime(a.last_ts, true) : '') : '還沒試連過，建議先試一次') + '</span></div>' +
			'<div class="tw-bk-act">' + (i && !bk_busy() ? '<button type="button" class="tw-btn tw-btn-sm tw-btn-ghost" onclick="bk_up(' + i + ')" title="往前移，先找這一支">優先</button>' : '') +
			(bk_busy() ? '' : U.button('試連', { small: true, disabled: !!r.testing, onclick: 'bk_test(' + i + ')' })) + U.button('修改', { small: true, onclick: 'bk_edit(' + i + ')' }) + '</div></li>'; }).join('') + '</ul>' +
		'<div class="tw-actions">' + U.button('新增手機熱點', { icon: 'plus', small: true, disabled: n >= BK_MAX, onclick: 'bk_edit(-1)' }) + (n > 1 ? '<span class="tw-small tw-muted">同時找到好幾支時，先用排在前面的</span>' : '') + '</div>' +
		'<div class="tw-field"><label for="bk-hold">網路線恢復後</label>' + bk_sel('bk-hold', r.hold_min, [[0, '立刻切回（建議）'], [5, '手機至少用滿 5 分鐘再切回'], [-1, '不自動切回，我自己按']], "BK.r.hold_min=+this.value;bk_do('hold',{min:this.value})") + '<div class="tw-help">切回前會先在背景測試，連續兩次都能上網才切，約 10 秒。切回後不通會退回手機</div></div>' +
		'<div class="tw-note tw-s-info"><b>斷線時你只要做一件事：打開手機熱點。</b><br>iPhone 要先打開「最大化相容性」，並停在個人熱點的畫面等它接上。在門外能不能接上，先站在那裡按「試連」確認。</div>';
	return h;
}
var BK_PLUG = { shelly: 'Shelly', tasmota: 'Tasmota', ha: 'Home Assistant' };
function bk_plug(r) {
	var U = TW, o = r.onu;
	return '<ul class="tw-bk-list"><li><span class="tw-bk-phone">' + U.icon('power', 20) + '</span><div class="tw-bk-n"><b>' + (BK_PLUG[o.kind] || '') + '</b><span>' + U.esc(o.host) + ' · ' + (o.test == 'run' ? '測試中，正在關掉插座' : o.test == 'nolink' ? '插座有動作，但網路孔的訊號沒有斷，請確認 ONU 真的接在這顆' : '測試成功過') + (o.last_ts ? ' · 上次重開 ' + U.fmtTime(o.last_ts, true) : '') + '</span></div><div class="tw-bk-act">' +
		(bk_busy() ? '' : U.button('測試', { small: true, onclick: 'bk_onutest()' })) + U.button('修改', { small: true, onclick: 'bk_onu()' }) + '</div></li></ul>';
}
function bk_draw() {
	var U = TW, r = BK.r, h, o;
	if (!U.$('bk-body')) return;
	if ((h = U.guard(r, { unavailable: '這版韌體還沒有斷線自動處理' }))) return U.set('bk-body', h);
	o = r.onu;
	h = '<label class="tw-switch"><input type="checkbox" id="bk-on"' + (r.on ? ' checked' : '') + ' onchange="bk_toggle(this.checked)"><span class="tw-track"></span>斷線自動處理</label>' +
		'<p class="tw-lead">確認斷線後，路由器依序修網路線，背後同時監控恢復了沒、也找手機，哪個先通就用哪個。平常有網路時不動作，也不搜尋 Wi-Fi。</p>';
	if (r.on && r.na) h += '<div class="tw-note tw-s-info">現在不是用網路線上網，所以先不動作。換回網路線後會自動開始。</div>';
	if (r.on && r.sw.phone && ul_alloff()) h += ul_offbox('斷線時接不上手機熱點');
	if (r.on) h += '<h4 class="tw-bk-t">修網路線<small>一次做一件，沒好才換下一個</small></h4><ul class="tw-bk-sec">' +
		bk_sec('wire', '重新連線', '馬上', '先掛斷重撥，1 分鐘沒好再把網路孔關掉重開。') +
		bk_sec('onu', '重開 ONU', o.after + ' 分鐘後', o.ok ? '用智慧插座關 ' + o.off + ' 秒再打開，最多等 ' + o.wait + ' 分鐘開機。一次斷線最多 ' + o.max + ' 次。' : '要有 Shelly、Tasmota 插座或 Home Assistant，讓 ONU 接在上面。打開後先設定。', o.ok || o.test == 'run' ? bk_plug(r) : '') +
		(!o.ok && o.host && (o.test == 'run' || o.test == 'fail') ? '<li><div class="tw-note ' + (o.test == 'run' ? 'tw-s-info">正在測試插座，約 20 秒' : 'tw-s-bad">上次測試失敗：控制不到插座。' + U.button('重新設定', { small: true, onclick: 'bk_onu()' })) + '</div></li>' : '') +
		bk_sec('reboot', '重開路由器', '最後才用', '一次斷線只做 1 次。店裡 Wi-Fi 會斷 1～2 分鐘，已接上手機就不做。') +
		'</ul><h4 class="tw-bk-t">背後一直做<small>不管修到哪一步都不停</small></h4><ul class="tw-bk-sec">' +
		'<li><div class="tw-bk-h"><b>監控網路線恢復了沒</b><small>每 30 秒</small></div><p>PPPoE、自動取得 IP 都在背景測，不影響手機的網路。一恢復就停止後面的修復。</p></li>' +
		bk_sec('phone', '改用手機熱點', r.phone_min ? r.phone_min + ' 分鐘後' : '馬上', r.list.length ? '約每 40 秒找一次，直到接上或網路線恢復。' : '先登記一支手機，斷線時打開熱點就會接上。', r.list.length ? bk_phones(r) : '') + '</ul>';
	U.set('bk-body', h);
}
function bk_sw(k, on) {
	var r = BK.r;
	if (on && k == 'phone' && !r.list.length) { bk_draw(); return bk_edit(-1); }
	if (k == 'onu' && r.onu.test == 'run') return bk_draw();
	if (on && k == 'onu' && !r.onu.ok) { bk_draw(); return bk_onu(); }
	r.sw[k] = on; bk_draw(); bk_do('sw', { k: k, on: on ? 1 : 0 });
}

/* ---------- ONU 的插座 ---------- */
var BK_HA = 'reboot_onu:\n  sequence:\n    - service: switch.turn_off\n      target:\n        entity_id: switch.你的插座\n    - delay: "00:00:30"\n    - service: switch.turn_on\n      target:\n        entity_id: switch.你的插座';
function bk_onu() {
	var U = TW, o = BK.r.onu;
	U.dialog({ title: '重開 ONU 的插座', ok: '儲存並測試', body:
		'<div class="tw-field"><label for="bk-kind">用什麼控制</label>' + bk_sel('bk-kind', o.kind || 'shelly', [['shelly', 'Shelly 插座'], ['tasmota', 'Tasmota 插座'], ['ha', 'Home Assistant（塗鴉、Matter 也走這裡）']], 'bk_kind()') + '</div><div id="bk-kf"></div>' +
		'<div class="tw-field"><label for="bk-after">斷線多久後重開</label>' + bk_sel('bk-after', o.after, [[3, '3 分鐘'], [5, '5 分鐘（建議）'], [10, '10 分鐘'], [30, '30 分鐘']]) + '</div>' +
		'<div class="tw-field"><label for="bk-max">一次斷線最多重開幾次</label>' + bk_sel('bk-max', o.max, [[1, '1 次'], [2, '2 次'], [3, '3 次（建議）']]) + '</div>' +
		'<div class="tw-note tw-s-warn"><b>只有 ONU 接這顆插座。</b>路由器和 Home Assistant 主機不能接，不然會把自己關掉。</div><div id="bk-err" role="alert"></div>',
		onOk: function () { return bk_onusave(); } });
	bk_kind();
}
function bk_kind() {
	var U = TW, o = BK.r.onu, k = U.$('bk-kind').value, ha = k == 'ha', same = k == o.kind;
	U.set('bk-kf', '<div class="tw-field"><label for="bk-host">' + (ha ? 'Home Assistant 網址' : '插座 IP') + '</label><input type="text" id="bk-host" maxlength="63" value="' + U.esc(same ? o.host : '') + '" placeholder="' + (ha ? '例如：http://192.168.2.60:8123' : '例如：192.168.2.50') + '"><div class="tw-help">先到「裝置」把它設成固定 IP</div></div>' +
		(ha ? '<div class="tw-field"><label for="bk-script">腳本名稱</label><input type="text" id="bk-script" maxlength="63" value="' + U.esc(o.script || 'script.reboot_onu') + '"><details class="tw-help"><summary>沒有腳本？貼這段到 scripts.yaml</summary><pre class="tw-bk-pre">' + U.esc(BK_HA) + '</pre></details></div>' : '') +
		'<div class="tw-field"><label for="bk-key">' + (ha ? '長期存取權杖' : '插座密碼（沒有就留空白）') + '</label><div class="tw-pwd"><input type="password" id="bk-key" maxlength="255" autocomplete="new-password"' + (same && o.key ? ' placeholder="不改就留空白"' : '') + '><button type="button" class="tw-btn tw-btn-sm" onclick="TW.reveal(\'bk-key\',this)">顯示</button></div></div>');
}
function bk_onusave() {
	var U = TW, o = BK.r.onu, k = U.$('bk-kind').value, h = U.$('bk-host').value.replace(/^\s+|\s+$/g, ''), key = U.$('bk-key').value, sc = U.$('bk-script') ? U.$('bk-script').value : '', e = '';
	if (k == 'ha' ? !/^https?:\/\/[\w.-]+(:\d+)?\/?$/.test(h) : !/^\d{1,3}(\.\d{1,3}){3}$/.test(h)) e = k == 'ha' ? '網址要像 http://192.168.2.60:8123' : '請輸入插座的 IP';
	else if (k == 'ha' && !/^script\.[a-z0-9_]+$/.test(sc)) e = '腳本名稱要像 script.reboot_onu';
	else if (k == 'ha' && !key && !(k == o.kind && o.key)) e = '請貼上存取權杖';
	U.set('bk-err', e ? '<div class="tw-note tw-s-bad">' + e + '</div>' : '');
	if (e) return false;
	bk_do('onu', { kind: k, host: h, key: key, script: sc, after: U.$('bk-after').value, max: U.$('bk-max').value }).then(function (ok) { if (ok) setTimeout(bk_onutest, 300); });
}
function bk_onutest() {
	TW.dialog({ title: '現在重開 ONU 測試？', body: '<p>會真的關掉 ONU 30 秒再打開，確認插座控制得到。測試成功才會打開這個步驟。</p>', impacts: ['網路會斷幾分鐘，等 ONU 開機完成', 'ONU 上接的電話、電視盒也會一起斷'], ok: '開始測試', onOk: function () { bk_do('onutest'); } });
}

/* ---------- 名單 ---------- */
function bk_do(act, o) {
	o = o || {}; o.act = act;
	var b = Object.keys(o).map(function (k) { return k + '=' + encodeURIComponent(o[k]); }).join('&');
	return fetch('/tw_bk_api.cgi', { method: 'POST', credentials: 'same-origin', cache: 'no-store', headers: { 'Content-Type': 'application/x-www-form-urlencoded', 'X-TW-Request': '1' }, body: b })
		.then(function (x) { return x.json(); }).catch(function () { return null; })
		.then(function (r) { var ok = !!(r && r.ok); if (!ok) TW.toast((r && r.msg) || '沒有存成功，請再試一次', 'bad'); return bk_load().then(function () { return ok; }); });
}
function bk_toggle(on) { BK.r.on = on; bk_draw(); bk_do(on ? 'on' : 'off'); }
function bk_up(i) { var l = BK.r.list; l.splice(i - 1, 0, l.splice(i, 1)[0]); bk_draw(); bk_do('up', { i: i }); }
function bk_test(i) {
	var a = BK.r.list[i];
	TW.dialog({ title: '試連「' + a.ssid + '」？', body: '<p>先打開這支手機的熱點。確認名稱、密碼和手機的網路，不會動到現在的網路線。</p>', impacts: ['2.4G Wi-Fi 會斷一下，約 40 秒內自動恢復', '用掉手機一點點流量'], ok: '開始試連', onOk: function () { bk_do('test', { i: i }); } });
}
function bk_edit(i) {
	var U = TW, a = i < 0 ? { ssid: '' } : BK.r.list[i];
	BK.scan = null;
	U.dialog({ title: i < 0 ? '新增手機熱點' : '修改「' + a.ssid + '」', ok: i < 0 ? '加入' : '儲存',
		body: '<div class="tw-field"><label for="bk-ssid">熱點名稱（大小寫、空格要一樣）</label><input type="text" id="bk-ssid" maxlength="32" value="' + U.esc(a.ssid) + '" placeholder="例如：小明的 iPhone">' +
			'<div id="bk-near"><button type="button" class="tw-btn tw-btn-sm" onclick="bk_near()">' + U.icon('search', 16) + '<span>手機就在旁邊，幫我找</span></button></div></div>' +
			'<div class="tw-field"><label for="bk-psk">熱點密碼</label><div class="tw-pwd"><input type="password" id="bk-psk" maxlength="63" autocomplete="new-password"' + (i < 0 ? '' : ' placeholder="不改就留空白"') + '><button type="button" class="tw-btn tw-btn-sm" onclick="TW.reveal(\'bk-psk\',this)">顯示</button></div>' +
			'<div class="tw-help">在手機的「個人熱點」或「行動熱點」設定裡看得到</div></div>' +
			(i < 0 ? '' : '<div>' + U.button('刪除這支手機', { small: true, ghost: true, icon: 'x', onclick: 'bk_del(' + i + ')' }) + '</div>') + '<div id="bk-err" role="alert"></div>',
		onOk: function () { return bk_save(i); } });
}
function bk_near() {
	var U = TW;
	if (ul_alloff()) return U.set('bk-near', '<div class="tw-help">這台的 Wi-Fi 是關的，沒辦法搜尋，請直接輸入名稱。</div>');
	U.set('bk-near', U.stateBox('loading', '搜尋附近的 Wi-Fi，約 10 秒'));
	Promise.all([U.api('apscan', { b: 2 }), U.api('apscan', { b: 5 })]).then(function (rs) {
		var seen = {}, l = [];
		rs.forEach(function (r) { ((r && r.list) || []).forEach(function (a) { if (a.ssid && !a.bad && !seen[a.ssid]) { seen[a.ssid] = 1; l.push(a); } }); });
		l.sort(function (a, b) { return b.rssi - a.rssi; });
		BK.scan = l.slice(0, 6);
		U.set('bk-near', BK.scan.length ? '<div class="tw-bk-near">' + BK.scan.map(function (a, i) { return '<button type="button" class="tw-btn tw-btn-sm" onclick="TW.$(\'bk-ssid\').value=BK.scan[' + i + '].ssid;TW.$(\'bk-psk\').focus()">' + U.esc(a.ssid) + '</button>'; }).join('') + '</div>' : U.stateBox('error', '沒找到，確認熱點有打開'));
	});
}
function bk_save(i) {
	var U = TW, s = U.$('bk-ssid').value, p = U.$('bk-psk').value, e = '';
	if (!s) e = '請輸入熱點名稱';
	else if (ul_bytes(s) > 32) e = '熱點名稱太長';
	else if (BK.r.list.some(function (a, k) { return k != i && a.ssid == s; })) e = '這個名稱已經登記過了';
	else if (i < 0 && !p) e = '請輸入熱點密碼';
	else if (p && (p.length < 8 || p.length > 63)) e = '密碼要 8 到 63 個字';
	else if (/[^\x20-\x7e]/.test(p)) e = '密碼只能用英文字母、數字與一般符號';
	U.set('bk-err', e ? '<div class="tw-note tw-s-bad">' + e + '</div>' : '');
	if (e) return false;
	bk_do(i < 0 ? 'add' : 'edit', { i: i, ssid: s, psk: p });
}
function bk_del(i) { TW.closeDialog(false); bk_do('del', { i: i }); }
