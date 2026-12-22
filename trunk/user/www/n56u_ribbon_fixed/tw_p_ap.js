/*
 * padavan-tw：多台 AP（docs/MULTI-AP.md）
 * 主路由器：拓樸圖＋點節點看細節、進後台＋這台的角色
 * AP 模式：精簡介面（拓樸圖、接回方式與備援、Wi-Fi、這台）；選單也只剩用得到的（state.js）
 */
var AP_ROLE = {
	router: { t: '主路由器', ico: 'globe', d: '負責上網、分配 IP，並協調所有 AP。家裡只要一台。' },
	wire: { t: '有線 AP', ico: 'link', d: '用網路線接回主路由器，最快最穩。線斷了可以自動改用 Wi-Fi。' },
	wifi: { t: '無線 AP', ico: 'wifi', d: '拉不到線時，用 Wi-Fi 接回訊號最好的 AP，再把訊號發出去。' }
};

function ap_role() {
	var s = ap_self();
	if (s && s.role) return s.role;
	if (NV.sw_mode != '3') return 'router';
	return (NV.wl_mode > '2' || NV.rt_mode > '2') ? 'wifi' : 'wire';
}

function page_init() {
	AP.draw = ap_render;
	var U = TW, ap = NV.sw_mode == '3', h = location.hash.slice(1);
	U.mount(U.pageHead({ title: ap ? '這台 AP' : '多台 AP', sub: ap ? U.esc(NV.name) : '家裡的 AP 會自動互相找到，點一台看細節' }) + '<div id="ap-body" class="tw-page">' + U.stateBox('loading') + '</div>');
	U.poll(function () {
		return U.api('roam').then(function (r) {
			AP.r = r;
			if (!AP.w && (h == 'wire' || h == 'wifi')) { ap_wizard(h); h = ''; }
			if (!AP.w) ap_render();
		});
	}, 5000);
}
function ap_render() {
	var U = TW, r = AP.r, g = U.guard(r), role = ap_role(), h = '';
	if (g) h = g;
	else {
		h = ap_conclusion(role) + '<section class="tw-card tw-ap-mapcard" id="map" aria-label="AP 拓樸圖">' + ap_map() + '<div id="ap-detail">' + ap_detail() + '</div></section>';
		if (role != 'router') h += ap_uplink();
	}
	h += role == 'router' ? U.card({ id: 'role', title: '這台的角色', body: ap_roles(role) }) : ap_this(role);
	U.set('ap-body', h);
}

/* ---------- 結論 ---------- */
function ap_conclusion(role) {
	var U = TW, l = ap_list(), kids = l.filter(function (a) { return a.role != 'router'; }), bad = kids.filter(ap_issue), me = ap_self(), is;
	if (role != 'router') {
		is = ap_issue(me);
		if (is) return U.conclusion({ state: is.s, title: is.t, sub: U.esc(is.d) });
		return U.conclusion({ state: 'ok', title: '已接上' + (ap_main() ? '主路由器「' + ap_main().name + '」' : '主路由器，可以上網'), sub: me.uplink == 'wifi' ? '用 Wi-Fi 接回，訊號' + U.signal(me.up_rssi).label : '用網路線接回' });
	}
	if (!kids.length) return U.conclusion({ state: 'off', title: '目前只有這一台', sub: '把另一台 padavan-tw 設成 AP，接上後約 10 秒會自動出現在圖上。' });
	if (bad.length) return U.conclusion({ state: U.worst(bad.map(function (a) { return ap_issue(a).s; })), title: bad.length + ' 台 AP 需要注意', sub: bad.map(function (a) { return U.esc(a.name) + '：' + ap_issue(a).t; }).join('、') });
	return U.conclusion({ state: 'ok', title: l.length + ' 台都正常', sub: l.reduce(function (n, a) { return n + a.clients_24 + a.clients_5; }, 0) + ' 台裝置用 Wi-Fi 連著' });
}

/* ---------- AP 模式：接回方式與備援 ---------- */
function ap_uplink() {
	var U = TW, me = ap_self(), b = me.backup || {}, mode = me.role == 'wifi' ? 'wifi' : b.on ? 'both' : 'wire';
	var row = function (ico, t, st, tx, d) { return '<li><span class="tw-dev-ico">' + U.icon(ico, 20) + '</span><span class="tw-ap-up-t"><b>' + t + '</b><span class="tw-dev-sub">' + d + '</span></span>' + U.chip(st, tx) + '</li>'; };
	var h = '<ul class="tw-ap-up">';
	if (mode != 'wifi') h += row('link', '網路線', me.failover ? 'bad' : 'ok', me.failover ? '斷線' : '使用中', me.failover ? '等它恢復，穩定 30 秒後換回來' : '主要');
	if (mode != 'wire') h += row('wifi', 'Wi-Fi', me.uplink == 'wifi' ? 'ok' : 'info', me.uplink == 'wifi' ? '使用中' : '待命', me.uplink == 'wifi' ? '接到 ' + U.esc((ap_by(me.parent) || {}).name || '主路由器') + '，' + me.up_rssi + ' dBm' : '網路線斷了就自動接上');
	h += '</ul>';
	if (mode != 'wire' && AP.r.cands && AP.r.cands.length) h += '<details><summary class="tw-small">可以接的 AP（' + AP.r.cands.length + '）</summary><ul class="tw-ap-devs">' + AP.r.cands.map(function (c, i) {
		var s = U.signal(c.rssi); return '<li><span>' + (i + 1) + '. ' + U.esc(c.name) + '（' + c.band + 'G）</span><span class="' + (c.inet ? 'tw-muted' : 'tw-v-bad') + '">' + (c.inet ? '有網路' : '沒有網路，略過') + '</span><span class="tw-v-' + s.state + '">' + s.label + '</span></li>'; }).join('') + '</ul></details>';
	h += '<div class="tw-field"><span class="tw-field-label">接回方式</span><div class="tw-seg" role="group" aria-label="接回方式">' + [['both', '有線，Wi-Fi 備援'], ['wire', '只用有線'], ['wifi', '只用 Wi-Fi']].map(function (o) {
		return '<button type="button" aria-pressed="' + (mode == o[0]) + '" onclick="ap_mode(\'' + o[0] + '\')">' + o[1] + '</button>'; }).join('') + '</div></div>';
	return U.card({ id: 'uplink', title: '怎麼接回主路由器', body: h });
}
function ap_mode(m) {}
function ap_this(role) {
	var U = TW;
	return '<div class="tw-grid-2">' + U.card({ title: 'Wi-Fi', body: '<dl class="tw-kv"><dt>名稱</dt><dd>' + U.esc(NV.rt_ssid) + '</dd><dt>漫遊</dt><dd>' + ((ap_self() || {}).same_ssid === false ? '名稱跟主路由器不同，不會自動換' : '跟主路由器同名，會自動換') + '</dd></dl><div class="tw-actions">' + U.button('修改 Wi-Fi', { href: 'tw_wifi.asp', small: true }) + '</div>' }) +
		U.card({ title: '這台', body: '<p class="tw-small tw-muted">上網、防火牆、連接埠轉送、DNS（含黑潮）都由主路由器負責，這台已停用。設定還在，改回主路由器就會恢復。</p><div class="tw-actions">' +
			U.button('系統與更新', { href: 'tw_system.asp', small: true }) + U.button('重新開機', { small: true, onclick: 'TW.rebootRouter()' }) + U.button('改回主路由器', { small: true, onclick: "ap_wizard('router')" }) + '</div>' }) + '</div>';
}
function ap_roles(role) {
	var U = TW;
	return '<div class="tw-options" role="group" aria-label="這台的角色">' + ['router', 'wire', 'wifi'].map(function (k) {
		var o = AP_ROLE[k], on = k == role;
		return '<button type="button" class="tw-option" aria-pressed="' + on + '"' + (on ? '' : ' onclick="ap_wizard(\'' + k + '\')"') + '><span class="tw-option-title"><span class="tw-inline">' + U.icon(o.ico, 18) + o.t + '</span>' + (on ? U.chip('info', '目前') : '') + '</span><span class="tw-option-desc">' + o.d + '</span></button>';
	}).join('') + '</div>';
}

/* ---------- 切換角色 ---------- */
function ap_wizard(kind) {
	AP.w = { kind: kind, step: 0, same: true, back: true, up: null, psk: '' };
	ap_step();
	window.scrollTo(0, 0);
	if (kind != 'router') ap_scan();
}
function ap_quit() { AP.w = null; if (location.hash) history.replaceState(null, '', location.pathname + location.search); ap_render(); }
function ap_step() {
	var U = TW, w = AP.w, n = w.kind == 'router' ? ['確認'] : ['選主路由器的 Wi-Fi', '確認'], last = w.step == n.length - 1;
	var b = n.length > 1 ? '<ol class="tw-steps" aria-label="步驟">' + n.map(function (t, i) { return '<li class="' + (i == w.step ? 'on' : '') + '"' + (i == w.step ? ' aria-current="step"' : '') + '>' + (i + 1) + '. ' + t + '</li>'; }).join('') + '</ol>' : '';
	b += '<div class="tw-ap-step">' + (last ? ap_w_confirm() : ap_w_pick()) + '</div><div id="ap-err" role="alert"></div><div class="tw-actions tw-ap-foot">' + U.button(w.step ? '上一步' : '取消', { onclick: w.step ? 'ap_go(-1)' : 'ap_quit()' }) +
		U.button(last ? '切換成' + AP_ROLE[w.kind].t : '下一步', { primary: true, onclick: last ? 'ap_apply()' : 'ap_go(1)' }) + '</div>';
	U.set('ap-body', U.card({ title: '切換成' + AP_ROLE[w.kind].t, body: b }));
}
function ap_keep() {
	['same', 'back'].forEach(function (k) { var e = TW.$('ap-' + k); if (e) AP.w[k] = e.checked; });
	if (TW.$('ap-psk')) AP.w.psk = TW.$('ap-psk').value;
}
function ap_go(d) {
	var w = AP.w, e = '';
	ap_keep();
	if (d > 0) {
		if (!w.up) e = '請先選主路由器的 Wi-Fi';
		else if (w.up.lock && (w.psk.length < 8 || w.psk.length > 63)) e = '密碼要 8 到 63 個字';
		if (e) return TW.set('ap-err', '<div class="tw-note tw-s-bad">' + e + '</div>');
	}
	w.step += d;
	ap_step();
}
function ap_scan() {
	AP.scan = null;
	ap_step();
	TW.api('apscan').then(function (r) { AP.scan = r; if (AP.w && !AP.w.step) ap_step(); });
}
function ap_w_pick() {
	var U = TW, w = AP.w, r = AP.scan, wire = w.kind == 'wire';
	var h = wire ? '<div class="tw-note tw-s-info">先用網路線把這台接到主路由器的 LAN 孔，這台插哪個孔都可以。</div>' : '';
	h += '<p>' + (wire ? '選主路由器的 Wi-Fi，用來統一名稱，並當作斷線時的備援。' : '選主路由器的 Wi-Fi。之後會自動接到同名、訊號最好的 AP。') + '</p>';
	if (!r) return h + U.stateBox('loading', '搜尋附近的 Wi-Fi，約 10 秒');
	if (U.guard(r)) return h + U.guard(r);
	/* 同名的 2.4G／5G 與多台 AP 合成一列，取最強的 */
	var by = {}, l = [];
	r.list.forEach(function (a) { var g = by[a.ssid]; if (!g) l.push(g = by[a.ssid] = { ssid: a.ssid, lock: a.lock, rssi: -999, bands: {} }); g.bands[a.band] = 1; g.known = g.known || a.known; if (a.rssi > g.rssi) g.rssi = a.rssi; });
	l.sort(function (a, b) { return (b.known ? 1 : 0) - (a.known ? 1 : 0) || b.rssi - a.rssi; });
	AP.nets = l;
	return h + '<div class="tw-ap-scan" role="radiogroup" aria-label="附近的 Wi-Fi">' + l.map(function (a, i) {
		var s = U.signal(a.rssi), on = w.up && w.up.ssid == a.ssid;
		var x = '<button type="button" role="radio" aria-checked="' + !!on + '" class="tw-ap-net" onclick="ap_keep();AP.w.up=AP.nets[' + i + '];ap_step()"><span class="tw-ap-net-n"><b>' + U.esc(a.ssid) + '</b>' + (a.known ? U.chip('ok', '主路由器') : '') + '</span>' +
			'<span class="tw-ap-net-m">' + [a.bands[2] ? '2.4G' : '', a.bands[5] ? '5G' : ''].filter(Boolean).join('＋') + (a.lock ? '' : ' · 沒有密碼') + '</span><span class="tw-ap-net-s tw-v-' + s.state + '">' + s.label + '</span></button>';
		if (on) x += '<div class="tw-ap-form">' + (a.lock ? '<div class="tw-field"><label for="ap-psk">Wi-Fi 密碼</label><div class="tw-pwd"><input type="password" id="ap-psk" maxlength="63" autocomplete="new-password" value="' + U.esc(w.psk) + '"><button type="button" class="tw-btn tw-btn-sm" onclick="TW.reveal(\'ap-psk\', this)">顯示</button></div></div>' : '') +
			ap_sw('same', '這台也用同樣的名稱和密碼', '手機走動時會自動換到比較近的 AP') + (wire ? ap_sw('back', '網路線斷了自動改用 Wi-Fi', '線恢復後會自動換回來') : '') + '</div>';
		return x;
	}).join('') + '</div><div class="tw-actions">' + U.button('重新搜尋', { small: true, icon: 'restart', onclick: 'ap_keep();ap_scan()' }) + '</div>';
}
function ap_sw(k, t, d) { return '<div class="tw-field"><label class="tw-switch"><input type="checkbox" id="ap-' + k + '"' + (AP.w[k] ? ' checked' : '') + '><span class="tw-track"></span>' + t + '</label><div class="tw-help">' + d + '</div></div>'; }
function ap_w_confirm() {
	var U = TW, w = AP.w, now = AP_ROLE[ap_role()].t, li;
	var rows = [['角色', now + ' → <b>' + AP_ROLE[w.kind].t + '</b>']];
	if (w.kind == 'router') li = ['重新開機，約 2 分鐘不能上網', '這台會開始分配 IP。<b>先拔掉接到其他路由器的線</b>，避免兩台都在分配', '後台網址變回 http://' + U.esc(NV.lan_ip)];
	else {
		rows.push(['接回主路由器', w.kind == 'wire' ? '網路線' + (w.back ? '，Wi-Fi 備援' : '') : 'Wi-Fi「' + U.esc(w.up.ssid) + '」'], ['這台的 Wi-Fi', w.same ? U.esc(w.up.ssid) + '（跟主路由器相同）' : '不變']);
		li = ['重新開機，約 2 分鐘不能上網', '上網、防火牆、連接埠轉送、DNS（含黑潮）改由主路由器負責，這台會停用。設定會保留', '<b>後台網址會變</b>。到主路由器的「多台 AP」點這台就能進來'];
	}
	return '<dl class="tw-kv">' + rows.map(function (r) { return '<dt>' + r[0] + '</dt><dd>' + r[1] + '</dd>'; }).join('') + '</dl><div class="tw-impacts"><div class="tw-impacts-title">切換後會發生</div><ul>' + li.map(function (x) { return '<li>' + x + '</li>'; }).join('') + '</ul></div>' +
		(w.kind == 'router' ? '' : '<div class="tw-note tw-s-info"><b>接不上會自動還原</b><br>5 分鐘內連不到主路由器（密碼打錯、線沒插好），就自動變回' + now + '，原本的網址就能再進來。</div>');
}
function ap_apply() {
	var U = TW, w = AP.w;
	U.set('ap-body', U.card({ title: '正在切換成' + AP_ROLE[w.kind].t, body: U.stateBox('loading', '重新開機中，約 2 分鐘') + (w.kind == 'router' ? '<p>完成後打開 <b>http://' + U.esc(NV.lan_ip) + '</b></p>' :
		'<h3 style="margin-top:16px">接下來怎麼找到這台</h3><ol class="tw-ap-next"><li>手機或電腦連回 <b>' + U.esc(w.same ? w.up.ssid : NV.rt_ssid) + '</b></li><li>打開主路由器後台的<b>「多台 AP」</b></li><li>約 10 秒後圖上會出現這台，點它就能進後台</li></ol>' +
		'<p class="tw-help">主路由器不是 padavan-tw 時，到它的裝置清單找「' + U.esc(NV.name) + '」的 IP。5 分鐘後還是找不到，這台會自動還原，用 http://' + U.esc(NV.lan_ip) + ' 進來。</p>') }));
	ap_submit(w);
}
/* 送出：後端做好才接（docs/MULTI-AP.md） */
function ap_submit(w) {}
