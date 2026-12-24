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
	var U = TW, ap = NV.sw_mode == '3';
	U.mount(U.pageHead({ title: ap ? '這台 AP' : '多台 AP', sub: ap ? U.esc(NV.ap_name || NV.name) : '家裡的 AP 會自動互相找到，點一台看細節' }) + '<div id="ap-body" class="tw-page">' + U.stateBox('loading') + '</div>');
	U.poll(function () {
		return U.api('roam').then(function (r) {
			AP.r = r;
			if (!AP.w && !AP.drag) ap_render();	/* 拖曳地圖中先不重畫 */
		});
	}, 5000);
}
function ap_render() {
	var U = TW, r = AP.r, g = U.guard(r), role = ap_role(), h = '';
	if (g) h = g;
	else {
		h = ap_conclusion(role) + '<section class="tw-card tw-ap-mapcard" id="map" aria-label="AP 拓樸圖">' + ap_map() + '<div id="ap-detail">' + ap_detail() + '</div></section>';
		h += as_plan_card();
		if (role != 'router') h += ap_uplink();
		h += as_card(role);
	}
	h += role == 'router' ? U.card({ id: 'role', title: '這台的角色', body: ap_roles(role) }) : ap_this(role);
	U.set('ap-body', h);
}

/* ---------- 結論 ---------- */
function ap_conclusion(role) {
	var U = TW, l = ap_list(), kids = l.filter(function (a) { return a.role != 'router'; }), bad = kids.filter(ap_issue), me = ap_self(), is;
	if (NV.reverted == '1') return U.conclusion({ state: 'warn', title: '已自動改回原本的設定', sub: '剛才的切換 5 分鐘內連不到主路由器。常見原因是密碼錯、訊號太弱或網路線沒接好。<a href="tw_uplink.asp">再試一次</a>' });
	if (role != 'router') {
		is = ap_issue(me);
		if (is) return U.conclusion({ state: is.s, title: is.t, sub: U.esc(is.d) });
		return U.conclusion({ state: 'ok', title: '已接上' + (ap_main() ? '主路由器「' + ap_main().name + '」' : '主路由器，可以上網'), sub: me.uplink == 'wifi' ? '用 Wi-Fi 接回，訊號' + U.signal(me.up_rssi).label : '用網路線接回' });
	}
	if (l.filter(function (a) { return a.role == 'router' && a.online; }).length > 1) return U.conclusion({ state: 'bad', title: '家裡有兩台主路由器', sub: '兩台都在分配 IP，裝置可能連不上網路。請把其中一台改成 AP。' });
	if (!kids.length) return U.conclusion({ state: 'off', title: '目前只有這一台', sub: '把另一台 padavan-tw 設成 AP，接上後約 10 秒會自動出現在圖上。' });
	if (bad.length) return U.conclusion({ state: U.worst(bad.map(function (a) { return ap_issue(a).s; })), title: bad.length + ' 台 AP 需要注意', sub: bad.map(function (a) { return U.esc(a.name) + '：' + ap_issue(a).t; }).join('、') });
	return U.conclusion({ state: 'ok', title: l.length + ' 台都正常', sub: l.reduce(function (n, a) { return n + a.clients_24 + a.clients_5; }, 0) + ' 台裝置用 Wi-Fi 連著' });
}

/* ---------- AP 模式：接回方式與備援 ---------- */
function ap_uplink() {
	var U = TW, me = ap_self(), b = me.backup || {}, mode = me.role == 'wifi' ? 'wifi' : b.on ? 'both' : 'wire';
	var row = function (ico, t, st, tx, d) { return '<li><span class="tw-dev-ico">' + U.icon(ico, 20) + '</span><span class="tw-ap-up-t"><b>' + t + '</b><span class="tw-dev-sub">' + d + '</span></span>' + U.chip(st, tx) + '</li>'; };
	var h = '<ul class="tw-ap-up">';
	if (mode != 'wifi') h += row('link', '網路線', me.failover != null ? 'bad' : 'ok', me.failover != null ? '斷線' : '使用中', me.failover != null ? '等它恢復，穩定 30 秒後換回來' : '主要');
	if (mode != 'wire') h += row('wifi', 'Wi-Fi', me.uplink == 'wifi' ? 'ok' : 'info', me.uplink == 'wifi' ? '使用中' : '待命', me.uplink == 'wifi' ? '接到 ' + U.esc(ap_up(me)) + '，' + me.up_rssi + ' dBm' : '網路線斷了就自動接上');
	h += '</ul>';
	if (mode != 'wire' && AP.r.cands && AP.r.cands.length) h += '<details><summary class="tw-small">可以接的 AP（' + AP.r.cands.length + '）</summary><ul class="tw-ap-devs">' + AP.r.cands.map(function (c, i) {
		var s = U.signal(c.rssi); return '<li><span>' + (i + 1) + '. ' + U.esc(c.name) + '（' + c.band + 'G）</span><span class="' + (c.inet ? 'tw-muted' : 'tw-v-bad') + '">' + (c.inet ? '有網路' : '沒有網路，略過') + '</span><span class="tw-v-' + s.state + '">' + s.label + '</span></li>'; }).join('') + '</ul></details>';
	h += '<div class="tw-actions">' + U.button('改接法或換 Wi-Fi', { href: 'tw_uplink.asp', small: true }) + '</div>';
	return U.card({ id: 'uplink', title: '怎麼接回主路由器', body: h });
}
function ap_this(role) {
	var U = TW;
	return '<div class="tw-grid-2">' + U.card({ title: 'Wi-Fi', body: '<dl class="tw-kv"><dt>名稱</dt><dd>' + U.esc(NV.rt_ssid) + '</dd><dt>漫遊</dt><dd>' + ((ap_self() || {}).same_ssid === false ? '名稱跟主路由器不同，不會自動換' : '跟主路由器同名，會自動換') + '</dd></dl><div class="tw-actions">' + U.button('修改 Wi-Fi', { href: 'tw_wifi.asp', small: true }) + '</div>' }) +
		U.card({ title: '這台', body: '<p class="tw-small tw-muted">上網、防火牆、連接埠轉送、DNS（含黑潮）都由主路由器負責，這台已停用。設定還在，改回主路由器就會恢復。</p><div class="tw-actions">' +
			U.button('系統與更新', { href: 'tw_system.asp', small: true }) + U.button('重新開機', { small: true, onclick: 'TW.rebootRouter()' }) + U.button('改回主路由器', { small: true, onclick: 'ap_to_router()' }) + '</div>' }) + '</div>';
}
function ap_roles(role) {
	var U = TW;
	return '<div class="tw-options" role="group" aria-label="這台的角色">' + ['router', 'wire', 'wifi'].map(function (k) {
		var o = AP_ROLE[k], on = k == role;
		return '<button type="button" class="tw-option" aria-pressed="' + on + '"' + (on ? '' : ' onclick="location.href=\'tw_uplink.asp#' + (k == 'wire' ? 'both' : k) + '\'"') + '><span class="tw-option-title"><span class="tw-inline">' + U.icon(o.ico, 18) + o.t + '</span>' + (on ? U.chip('info', '目前') : '') + '</span><span class="tw-option-desc">' + o.d + '</span></button>';
	}).join('') + '</div>';
}

/* ---------- 切換角色：變成 AP 在 tw_uplink.asp；改回主路由器在這裡 ---------- */
function ap_to_router() {
	var U = TW;
	U.dialog({ title: '改回主路由器？', body: '<p><b>先拔掉接到其他路由器的線</b>，避免兩台都在分配 IP。</p>', ok: '改回主路由器',
		impacts: ['重新開機，約 2 分鐘不能上網', '這台會開始負責上網、分配 IP、防火牆與 DNS，用原本保留的設定', '後台網址變回 http://' + NV.lan_ip] }).then(function (y) {
		if (!y) return;
		U.hiddenForm({ current_page: '', next_page: '', group_id: '', action_script: '', action_mode: ' Apply ', sid_list: 'WLANConfig11a;WLANConfig11b;IPConnection;', sw_mode: '1', tw_uplink: '', wl_mode_x: '0', rt_mode_x: '0' }).submit();
		window.showLoading = function () {};
		AP.w = 1;
		U.set('ap-body', U.card({ title: '正在改回主路由器', body: U.stateBox('loading', '重新開機中，約 2 分鐘') + '<p>完成後打開 <b>http://' + U.esc(NV.lan_ip) + '</b></p>' }));
	});
}
