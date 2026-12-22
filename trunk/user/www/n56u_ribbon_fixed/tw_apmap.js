/*
 * padavan-tw：AP 拓樸圖（docs/MULTI-AP.md）。總覽與「多台 AP」共用；頁面要提供 AP.draw（重畫）
 */
var AP = { r: null, w: null, scan: null, sel: null, draw: null };

function ap_list() { return (AP.r && AP.r.aps) || []; }
function ap_self() { return ap_list().filter(function (a) { return a.self; })[0]; }
function ap_main() { return ap_list().filter(function (a) { return a.role == 'router'; })[0]; }
function ap_by(id) { return ap_list().filter(function (a) { return a.id == id; })[0]; }

/* ---------- 狀態判斷 ---------- */
function ap_issue(a) {
	if (!a.online) return { s: 'bad', t: '離線', d: '超過 20 秒沒有回報。檢查電源與網路線。' };
	if (a.failover) return { s: 'warn', t: '改用備援', d: '網路線斷了，' + TW.fmtDur(a.failover) + '前自動改用 Wi-Fi 接到「' + (ap_by(a.parent) || {}).name + '」。線接好約 30 秒後會自動換回來。' };
	if (a.loop) return { s: 'warn', t: '已擋下迴圈', d: '網路線和 Wi-Fi 接到同一個網路，已自動停用 Wi-Fi 那條。' };
	if (a.uplink == 'wifi' && a.up_rssi < -70) return { s: 'warn', t: '接回訊號弱', d: '接回的訊號只有 ' + a.up_rssi + ' dBm。往上一台移近一點，或改用網路線。' };
	if (a.same_ssid === false) return { s: 'warn', t: '名稱不同', d: 'Wi-Fi 名稱跟主路由器不同，手機不會自動換到這台。' };
	return null;
}
/* ---------- 拓樸圖：位置用百分比，線用 SVG（隨寬度縮放，不用重算） ---------- */
function ap_tree() {
	var l = ap_list().slice(), root = ap_main();
	if (!root) { root = { id: '_gw', name: '主路由器', ip: AP.r.gateway || '', role: 'router', online: true, foreign: true }; l.unshift(root); }
	var kids = function (id) { return l.filter(function (a) { return a !== root && (a.parent || root.id) == id; }); };
	var leaf = 0, out = [], seen = {};
	(function put(a, d) {
		seen[a.id] = 1;
		var k = kids(a.id).filter(function (x) { return !seen[x.id]; }), n = { a: a, d: d, k: [] };
		k.forEach(function (x) { n.k.push(put(x, d + 1)); });
		n.x = n.k.length ? (n.k[0].x + n.k[n.k.length - 1].x) / 2 : leaf++ + 0.5;
		out.push(n);
		return n;
	})(root, 0);
	return { n: out, w: Math.max(1, leaf), d: Math.max.apply(null, out.map(function (n) { return n.d; })) };
}
function ap_map() {
	var U = TW, t = ap_tree(), ROW = 190, TOP = 92, h = '', s = '';
	var X = function (n) { return (n.x / t.w * 100).toFixed(2) + '%'; }, Y = function (n) { return TOP + n.d * ROW; };
	var line = function (x1, y1, x2, y2, c) { return '<line x1="' + x1 + '" y1="' + y1 + '" x2="' + x2 + '" y2="' + y2 + '" class="' + c + '"/>'; };
	t.n.forEach(function (n) {
		var a = n.a, is = a.role == 'router' ? null : ap_issue(a), st = is ? is.s : 'ok';
		if (!n.d) s += line(X(n), 40, X(n), Y(n), 'cable ok');
		n.k.forEach(function (c) {
			var b = c.a, i = ap_issue(b), cls = (b.uplink == 'wifi' ? 'air' : 'cable') + ' ' + (i ? i.s : 'ok'), m = Y(n) + 104;
			s += line(X(n), Y(n) + (n.d ? 86 : 94), X(n), m, cls) + line(X(n), m, X(c), m, cls) + line(X(c), m, X(c), Y(c), cls);
			h += '<span class="tw-ap-via tw-v-' + (i ? i.s : 'none') + '" style="left:' + X(c) + ';top:' + (Y(c) - 58) + 'px">' + (b.online ? b.uplink == 'wifi' ? U.icon('wifi', 14) + '<span class="tw-num">' + b.up_rssi + ' dBm</span>' : U.icon('link', 14) + '網路線' : '離線') + '</span>';
		});
		var cnt = (a.clients_24 || 0) + (a.clients_5 || 0);
		h += '<button type="button" class="tw-ap-dot' + (n.d ? '' : ' root') + ' tw-s-' + st + (a.online ? '' : ' off') + '" style="left:' + X(n) + ';top:' + Y(n) + 'px" aria-pressed="' + (AP.sel == a.id) + '" onclick="ap_sel(\'' + U.esc(a.id) + '\')">' +
			'<span class="tw-ap-ring">' + U.icon('router', n.d ? 28 : 34) + (a.foreign || !a.online ? '' : '<span class="tw-ap-cnt tw-num" title="連著的裝置">' + cnt + '</span>') + '</span>' +
			'<span class="tw-ap-name">' + U.esc(a.name) + '</span><span class="tw-ap-tag">' + (n.d ? (is ? is.t : '正常') : a.foreign ? '不是 padavan-tw' : '主路由器') + (a.self ? '（這台）' : '') + '</span></button>';
	});
	var root = t.n[t.n.length - 1];
	h += '<span class="tw-ap-net0 ' + (AP.r.internet === false ? 'tw-v-bad' : '') + '" style="left:' + X(root) + '">' + U.icon('globe', 18) + (AP.r.internet === false ? '網際網路斷線' : '網際網路') + '</span>';
	return '<div class="tw-ap-scroll"><div class="tw-ap-map" style="height:' + (TOP + t.d * ROW + 104) + 'px;min-width:' + t.w * 104 + 'px"><svg aria-hidden="true">' + s + '</svg>' + h + '</div></div>' +
		'<div class="tw-ap-legend"><span><i class="cable"></i>網路線</span><span><i class="air"></i>Wi-Fi</span><span><b class="tw-ap-cnt">3</b>連著的裝置</span></div>';
}
function ap_sel(id) {
	AP.sel = AP.sel == id ? null : id;
	AP.draw();
	var d = TW.$('ap-detail');
	if (AP.sel && d && d.getBoundingClientRect().bottom > window.innerHeight - 70) d.scrollIntoView({ block: 'end', behavior: 'smooth' });
}
function ap_detail() {
	var U = TW, a = AP.sel && ap_by(AP.sel);
	if (AP.sel == '_gw') return '<div class="tw-ap-panel"><h3>主路由器</h3><p class="tw-muted">' + U.esc(AP.r.gateway || '') + ' 不是 padavan-tw，看不到它的細節。AP 之間照樣會互相交換資訊。</p></div>';
	if (!a) return '';
	var is = a.role == 'router' ? null : ap_issue(a), kv = [];
	if (a.role != 'router') kv.push(['接回方式', a.uplink == 'wifi' ? 'Wi-Fi ' + a.up_band + 'G → ' + U.esc((ap_by(a.parent) || {}).name || '主路由器') + '，訊號' + U.signal(a.up_rssi).label + '（' + a.up_rssi + ' dBm）' : '網路線']);
	if (a.backup) kv.push(['Wi-Fi 備援', a.backup.on ? (a.failover ? '使用中' : '待命，會接到 ' + U.esc((ap_by(a.backup.to) || {}).name || '訊號最好的 AP')) : '關閉']);
	kv.push(['Wi-Fi 頻道', '2.4G：' + a.ch24 + '、5G：' + a.ch5], ['IP', '<span class="tw-num">' + U.esc(a.ip) + '</span>'], ['機型／韌體', U.esc(a.model) + (a.fw ? ' · ' + U.esc(a.fw) : '')]);
	var devs = a.devs || [];
	return '<div class="tw-ap-panel"><div class="tw-ap-panel-h"><h3>' + U.esc(a.name) + '</h3>' + (is ? U.chip(is.s, is.t) : U.chip('ok', '正常')) +
		(a.self ? '' : '<span class="tw-ap-open">' + U.button('進入這台的後台', { primary: true, href: 'http://' + a.ip + '/', disabled: !a.online }) + '</span>') + '</div>' +
		(is ? '<div class="tw-note tw-s-' + is.s + '">' + U.esc(is.d) + '</div>' : '') +
		'<div class="tw-ap-cols"><dl class="tw-kv">' + kv.map(function (k) { return '<dt>' + k[0] + '</dt><dd>' + k[1] + '</dd>'; }).join('') + '</dl>' +
		'<div><div class="tw-small tw-muted">連著的裝置（' + devs.length + '）</div>' + (devs.length ? '<ul class="tw-ap-devs">' + devs.map(function (d) { var s = U.signal(d.rssi); return '<li><span>' + U.esc(d.name) + '</span><span class="tw-muted">' + (d.band == 5 ? '5G' : '2.4G') + '</span><span class="tw-v-' + s.state + '">' + s.label + '</span></li>'; }).join('') + '</ul>' : '<p class="tw-muted">沒有裝置</p>') + '</div></div></div>';
}

