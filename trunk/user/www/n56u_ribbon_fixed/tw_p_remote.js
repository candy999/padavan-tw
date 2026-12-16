/* padavan-tw 遠端與分享：外出怎麼連回家？外面怎麼連進來？（docs/HANDOFF-UI.md 5.5） */
var RM = { cgnat: null, devices: [], purpose: null };
var RM_PURPOSE = [
	{ id: 'ps', title: 'PlayStation', ports: '3478:3480', proto: 'BOTH', desc: 'PS5／PS4 線上對戰（NAT 類型 2）' },
	{ id: 'xbox', title: 'Xbox', ports: '3074', proto: 'BOTH', desc: 'Xbox Live 開放式 NAT' },
	{ id: 'switch', title: 'Nintendo Switch', ports: '45000:65535', proto: 'UDP', desc: '任天堂建議的 UDP 範圍' },
	{ id: 'nas', title: 'NAS 遠端存取', ports: '5001', proto: 'TCP', desc: 'Synology DSM HTTPS（QNAP 常用 8081）' },
	{ id: 'cam', title: '監視器／NVR', ports: '8000', proto: 'TCP', desc: '依機型而定，常見 8000、37777、554' },
	{ id: 'custom', title: '自訂', ports: '', proto: 'TCP', desc: '自己填連接埠' }
];

function page_init() {
	var U = TW;
	var h = U.pageHead({ title: '遠端與分享', sub: '外出連回家（VPN）、讓外面連到家裡的裝置（連接埠轉送）' });
	h += '<div id="rm-cgnat"></div>';
	h += U.card({ id: 'vpn', title: '外出連回家（WireGuard）', bodyId: 'rm-vpn', body: U.stateBox('loading'), extra: '<a href="Advanced_wireguard.asp">完整設定</a>' });
	h += U.card({ id: 'portfwd', title: '外面連進來的連線', lead: '路由器由上往下比對，第一個符合的就決定這個連線去哪裡。',
		body: rm_tier(1, '路由器自己用的', '這些連接埠由路由器自己處理，不能再轉給別台') + '<div id="rm-own"></div>' +
			rm_tier(2, '轉送給家裡的裝置', '指定的連接埠轉給指定的裝置（UPnP 自動開的也在這一層）') + '<div id="rm-pf">' + U.stateBox('loading') + '</div>' +
			'<div id="dmz">' + rm_tier(3, '其他所有連線', '上面都沒有符合的連線') + '<div id="rm-dmz">' + U.stateBox('loading') + '</div></div>',
		extra: '<a href="Advanced_VirtualServer_Content.asp">轉送完整清單</a> · <a href="Advanced_Exposed_Content.asp">DMZ</a>' });
	h += '<div class="tw-grid-2">' + U.card({ id: 'upnp', title: 'UPnP（自動開連接埠）', body: rm_upnp() }) +
		U.card({ id: 'domain', title: '網域與憑證', bodyId: 'rm-domain', body: U.stateBox('loading') }) + '</div>';
	U.mount(h);
	if (location.hash) { var t = U.$(location.hash.slice(1)); if (t) setTimeout(function () { t.scrollIntoView(); }, 50); }
	Promise.all([U.api('cgnat'), U.api('devices')]).then(function (a) {
		RM.cgnat = a[0]; RM.devices = (a[1].devices || []).filter(function (d) { return d.ip && d.conn != 'guest'; });
		rm_cgnat_note(); rm_own_render(); rm_pf_render(); rm_dmz_render();
	});
	U.api('dns').then(rm_domain);
	U.poll(function () { return U.api('vpn').then(rm_vpn); }, 10000);
}
function rm_cgnat_note() {
	var U = TW, c = RM.cgnat;
	if (!c || !c.cgnat) { U.set('rm-cgnat', ''); return; }
	U.set('rm-cgnat', '<div class="tw-note tw-s-' + (c.kind == 'double_nat' ? 'warn' : 'bad') + '"><b>' + (c.kind == 'double_nat' ? '前面還有一台路由器（雙層 NAT）' : '業者沒有給公網 IP（CGNAT）') +
		'：</b>從外面連回家（WireGuard、連接埠轉送）' + (c.kind == 'double_nat' ? '要先在前面那台設定 DMZ 或改成橋接模式' : '不會通，要向業者申請公網 IP') + '。<a href="tw_internet.asp#cgnat">看說明</a></div>');
}
function rm_endpoint() {
	if (NV.wgs_host) return NV.wgs_host;
	if (NV.kuro_on == '1' && NV.kuro_ddns == '1' && NV.kuro_domain) return NV.kuro_domain;
	if (NV.ddns_on == '1' && NV.ddns_host) return NV.ddns_host;
	return NV.wan_ip && NV.wan_ip != '0.0.0.0' ? NV.wan_ip : '';
}

/* ---------- WireGuard ---------- */
function rm_vpn(r) {
	var U = TW, on = NV.wgs_on == '1', h = '';
	if (typeof found_app_wireguard == 'function' && !found_app_wireguard()) { U.set('rm-vpn', U.stateBox('unavailable', '這個韌體沒有 WireGuard')); return; }
	/* 即時資料（/tw_api.asp?q=vpn）；down＝設定開著、但 wg1 沒有在執行 */
	var hasLive = !!(r && r.available !== false && r.peers), down = on && hasLive && r.running === false;
	h += '<div class="tw-inline">' + U.dot(down ? 'bad' : (on ? 'ok' : 'off')) + '<b>' + (down ? 'VPN 伺服器沒有在執行' : (on ? 'VPN 伺服器開啟中' : 'VPN 伺服器關閉')) + '</b>' +
		(on ? '<span class="tw-small tw-muted">連線位址 ' + U.esc(rm_endpoint() || '（未設定）') + ':' + U.esc(NV.wgs_port || '51820') + '</span>' : '') + '</div>';
	if (!on) {
		h += '<p class="tw-small">開啟後，手機、筆電在外面也能連回家裡的 NAS、攝影機，或透過家裡的網路上網。</p>';
		h += '<div class="tw-actions">' + U.button('開啟 VPN 伺服器', { primary: true, onclick: 'rm_vpn_enable()' }) + '<span class="tw-cost">防火牆重新載入約 2 秒</span></div>';
		U.set('rm-vpn', h);
		return;
	}
	var ep = rm_endpoint();
	if (ep && !NV.wgs_host && ep == NV.wan_ip) h += '<div class="tw-note tw-s-warn">用的是目前的 IP（' + U.esc(ep) + '），浮動 IP 會變。建議在 <a href="tw_kuroshio.asp#settings">黑潮 DNS</a> 設定網域並開啟 DDNS。</div>';
	/* 依名稱對應 WGSPeerList，名稱對不到時用 VPN 位址 */
	var byName = {}, byIp = {};
	if (hasLive) r.peers.forEach(function (p) { byName[p.name] = p; if (p.ip) byIp[p.ip] = p; });
	if (down) h += '<div class="tw-note tw-s-bad">設定是開啟的，但啟動失敗。請看 <a href="Main_LogStatus_Content.asp">系統記錄</a> 裡「WireGuard」的訊息，或到完整設定重新套用一次。</div>';
	var nOnline = 0;
	var rows = WGPEERS.map(function (p) {
		var ip = rm_vpn_net() + '.' + p[3], L = byName[p[0]] || byIp[ip];
		var st = rm_vpn_state(L);
		if (st.online) nOnline++;
		var sub = '<span class="tw-dev-sub tw-num">' + U.esc(ip) + (st.online && L.endpoint ? ' · 從 ' + U.esc(L.endpoint) : '') + '</span>';
		return {
			n: '<b>' + U.esc(p[0]) + '</b>' + sub,
			s: st.html,
			t: L && L.rx_bytes != null ? '<span class="tw-num">↓ ' + U.fmtBytes(L.tx_bytes) + ' ↑ ' + U.fmtBytes(L.rx_bytes) + '</span>' : '<span class="tw-muted">--</span>'
		};
	});
	if (hasLive && !down && WGPEERS.length) h += '<div class="tw-small">' + (nOnline ? '<b>' + nOnline + ' 台</b>裝置正在連線（共 ' + WGPEERS.length + ' 台）' : '目前沒有裝置連線（共 ' + WGPEERS.length + ' 台）') + '</div>';
	h += U.table({ cols: [{ key: 'n', label: '裝置', cls: 'tw-cell-main' }, { key: 's', label: '連線狀態' }, { key: 't', label: '流量（下載／上傳）' }], rows: rows, empty: '還沒有裝置。按「新增裝置」產生設定，用手機掃 QR 碼。' });
	if (!hasLive) h += '<div class="tw-partial">' + U.icon('info', 14) + '<span>讀不到誰正在連線（VPN 狀態資料暫時沒有回應），稍後重新整理。</span></div>';
	else if (!down && WGPEERS.length) h += '<div class="tw-small tw-muted">3 分鐘內有握手就算連線中；流量從 VPN 伺服器上次啟動起算。</div>';
	h += '<div class="tw-actions">' + U.button('新增裝置', { primary: true, icon: 'plus', onclick: 'rm_vpn_add()' }) + U.button('刪除裝置', { small: true, ghost: true, href: 'Advanced_wireguard.asp' }) + '</div>';
	U.set('rm-vpn', h);
}
/* 一台裝置的連線狀態：最後握手在 3 分鐘內＝連線中（WireGuard 有流量時約每 2 分鐘重新握手） */
var RM_VPN_ONLINE_S = 180;
function rm_vpn_state(L) {
	var U = TW;
	if (!L || L.last_handshake_ts == null) return { online: false, html: '<span class="tw-muted">--</span>' };
	if (!L.last_handshake_ts) return { online: false, html: '<span class="tw-muted">從未連線</span>' };
	var online = Date.now() / 1000 - L.last_handshake_ts < RM_VPN_ONLINE_S;
	if (online) return { online: true, html: U.chip('ok', '連線中') + '<span class="tw-dev-sub">' + U.esc(U.fmtAgo(L.last_handshake_ts)) + '握手</span>' };
	return { online: false, html: '<span class="tw-muted">上次 ' + U.esc(U.fmtAgo(L.last_handshake_ts)) + '</span>' };
}
function rm_vpn_net() { var a = (NV.wgs_addr || '10.66.0.1').split('.'); return a[0] + '.' + a[1] + '.' + a[2]; }
function rm_vpn_enable() {
	TW.apply({ sid: 'WIREGUARD;', fields: { wgs_enable: '1' }, title: '開啟 VPN 伺服器？',
		impacts: ['開放 UDP ' + (NV.wgs_port || '51820') + ' 連接埠給外面連線', '路由器產生伺服器金鑰，防火牆重新載入約 2 秒'] });
}
function rm_vpn_add() {
	var U = TW;
	if (!tw_wg.supported()) { U.toast('這個瀏覽器不支援產生金鑰，請改用較新的瀏覽器', 'bad'); return; }
	if (!NV.wgs_pub) { U.toast('還沒有伺服器金鑰：請先套用一次 VPN 設定', 'bad'); return; }
	if (!rm_endpoint()) { U.toast('請先在完整設定填「裝置連線位址」', 'bad'); return; }
	var body = '<div class="tw-field"><label for="rm-wg-n">裝置名稱</label><input type="text" id="rm-wg-n" maxlength="32" placeholder="例如：我的手機"></div>' +
		'<div class="tw-field"><span class="tw-field-label">這台裝置的網路</span><div class="tw-seg" role="group"><button type="button" id="rm-wg-lan" aria-pressed="true" onclick="rm_wg_mode(0)">只連家裡（建議）</button>' +
		'<button type="button" id="rm-wg-full" aria-pressed="false" onclick="rm_wg_mode(1)">全部經過家裡</button></div>' +
		'<div class="tw-help">「全部經過家裡」在外面用公共 Wi-Fi 比較安全，但速度受家裡上傳頻寬限制。</div></div><div id="rm-wg-err" class="tw-small" style="color:var(--bad)"></div>';
	RM.wgFull = 0;
	U.dialog({ title: '新增 VPN 裝置', body: body, ok: '產生設定', onOk: function () {
		var n = U.$('rm-wg-n').value.trim(), err = U.$('rm-wg-err');
		if (!n) { err.textContent = '請輸入名稱'; return false; }
		if (/[<>"'\\,;]/.test(n)) { err.textContent = '名稱不能有 < > " \' \\ , ; 這些符號'; return false; }
		for (var i = 0; i < WGPEERS.length; i++) if (WGPEERS[i][0] == n) { err.textContent = '已經有叫「' + n + '」的裝置了'; return false; }
		if (WGPEERS.length >= 32) { err.textContent = '最多 32 台裝置'; return false; }
		RM.wgName = n;
		return true;
	} }).then(function (yes) { if (yes) setTimeout(rm_vpn_show, 0); });
}
function rm_wg_mode(f) { RM.wgFull = f; TW.$('rm-wg-lan').setAttribute('aria-pressed', !f); TW.$('rm-wg-full').setAttribute('aria-pressed', !!f); }
function rm_vpn_show() {
	var U = TW, used = {}, host = 0;
	WGPEERS.forEach(function (p) { used[p[3]] = 1; });
	for (var i = 2; i < 255; i++) if (!used[i] && String(i) != (NV.wgs_addr || '').split('.')[3]) { host = i; break; }
	if (!host) { U.toast('VPN 網段的位址用完了', 'bad'); return; }
	var k = tw_wg.keypair();
	var conf = tw_wg.client_conf({ priv: k.priv, psk: k.psk, addr: rm_vpn_net() + '.' + host, dns: NV.lan_ip, serverPub: NV.wgs_pub,
		endpoint: rm_endpoint() + ':' + (NV.wgs_port || '51820'), full: !!RM.wgFull, lanCidr: tw_wg.lan_cidr(NV.lan_ip, NV.lan_mask), vpnNet: rm_vpn_net() + '.0/24' });
	var fname = (RM.wgName.replace(/[^\w\-]+/g, '_').replace(/^_+|_+$/g, '') || 'padavan-tw') + '-wg.conf';
	var body = '<div class="tw-note tw-s-warn"><b>這份設定只會出現這一次。</b>私鑰只在這個瀏覽器產生，路由器不會保存。</div>' +
		'<div class="tw-share">' + U.qrSvg(conf, 4) + '<div class="tw-share-info"><div class="tw-small">手機：安裝 WireGuard App → 新增 → 掃描 QR 碼</div>' +
		'<div class="tw-small">電腦：下載設定檔後匯入 WireGuard</div><a class="tw-btn tw-btn-sm" download="' + U.esc(fname) + '" href="data:text/plain;charset=utf-8,' + encodeURIComponent(conf) + '">' + U.icon('download', 16) + '<span>下載設定檔</span></a></div></div>';
	U.listAdd({ sid: 'WIREGUARD;', group: 'WGSPeerList', title: '把「' + RM.wgName + '」加進 VPN', body: body, ok: '已經掃好，儲存這台裝置',
		impacts: ['WireGuard 重新載入約 2 秒，已連線的裝置會重新握手'],
		fields: { wgs_name_x_0: RM.wgName, wgs_pub_x_0: k.pub, wgs_psk_x_0: k.psk, wgs_ip_x_0: host }, extra: { wgs_num_x_0: WGPEERS.length } });
}

/* ---------- 路由器自己對外的連接埠（防火牆順序：路由器 → 轉送 → UPnP → DMZ） ---------- */
function rm_tier(n, t, sub) {
	return '<div class="tw-tier"><span class="tw-tier-n">' + n + '</span><span><span class="tw-tier-t">' + TW.esc(t) + '</span><span class="tw-tier-sub">' + TW.esc(sub) + '</span></span></div>';
}
function rm_own_ports() {
	var o = [], hp = +(NV.http_proto || 0);
	function add(name, proto, port, href) { port = parseInt(port, 10); if (port > 0) o.push({ name: name, proto: proto, port: port, href: href }); }
	if (NV.wgs_on == '1') add('WireGuard（外出連回家）', 'UDP', NV.wgs_port || 51820, '#vpn');
	if (NV.kuro_on == '1' && NV.kuro_wan == '1') {
		if (NV.kuro_doh == '1') {
			add('黑潮 DNS 加密 DNS（DoH）', 'BOTH', NV.kuro_doh_wan || 443, 'tw_kuroshio.asp');
			if ((NV.kuro_doh_port || 8443) != (NV.kuro_doh_wan || 443)) add('黑潮 DNS DoH（路由器上的埠）', 'BOTH', NV.kuro_doh_port || 8443, 'tw_kuroshio.asp');
		}
		if (NV.kuro_dot == '1') add('黑潮 DNS 加密 DNS（DoT）', 'TCP', 853, 'tw_kuroshio.asp');
		if (NV.kuro_doq == '1') add('黑潮 DNS 加密 DNS（DoQ）', 'UDP', 853, 'tw_kuroshio.asp');
	}
	if ((hp == 0 || hp == 2) && NV.http_wopen == '1') add('從外面管理路由器（HTTP）', 'TCP', NV.http_wport, 'Advanced_Services_Content.asp');
	if ((hp == 1 || hp == 2) && NV.https_wopen == '1') add('從外面管理路由器（HTTPS）', 'TCP', NV.https_wport, 'Advanced_Services_Content.asp');
	if (NV.sshd_on && NV.sshd_on != '0' && NV.sshd_wopen == '1') add('從外面 SSH 登入路由器', 'TCP', NV.sshd_wport, 'Advanced_Services_Content.asp');
	return o;
}
function rm_proto_text(p) { return p == 'BOTH' ? 'TCP＋UDP' : p; }
function rm_own_render() {
	var U = TW, own = rm_own_ports();
	U.set('rm-own', own.length ? U.table({ cols: [{ key: 'n', label: '服務', cls: 'tw-cell-main' }, { key: 'p', label: '連接埠' }],
		rows: own.map(function (x) { return { n: '<a href="' + x.href + '">' + U.esc(x.name) + '</a>', p: '<span class="tw-num">' + x.port + '</span> ' + rm_proto_text(x.proto) }; }) }) :
		'<p class="tw-small tw-muted">目前沒有。開了 WireGuard、黑潮 DNS 對外服務或遠端管理，會列在這裡。</p>');
}
/* 外面的連接埠（8080、3478:3480、80,443）跟路由器自己的撞到：回傳撞到的服務 */
function rm_ranges(port) { return String(port).split(',').map(function (x) { var a = x.split(':'), p = +a[0], q = +(a[1] || a[0]); return [Math.min(p, q), Math.max(p, q)]; }); }
function rm_overlap(p1, proto1, p2, proto2) {
	if (!(proto1 == 'BOTH' || proto2 == 'BOTH' || proto1 == proto2)) return false;
	var a = rm_ranges(p1), b = rm_ranges(p2);
	return a.some(function (x) { return b.some(function (y) { return x[0] <= y[1] && y[0] <= x[1]; }); });
}
function rm_own_clash(port, proto) { return rm_own_ports().filter(function (o) { return rm_overlap(port, proto, o.port, o.proto); })[0]; }

/* ---------- 連接埠轉送（依用途）；VSList：外面的埠、裝置 IP、裝置的埠、協定、協定號碼、來源 IP、名稱 ---------- */
function rm_dev_label(ip) {
	var d = RM.devices.filter(function (x) { return x.ip == ip; })[0];
	return d ? (d.name || d.hostname || '') : '';
}
function rm_pf_render() {
	var U = TW, h = '';
	if (NV.vts_on != '1' && VSLIST.length) h += '<div class="tw-note tw-s-warn">連接埠轉送目前<b>關閉</b>，下面的規則不會生效。 ' + U.button('開啟', { small: true, onclick: 'rm_pf_onoff(1)' }) + '</div>';
	h += U.table({ cols: [{ key: 'd', label: '用途', cls: 'tw-cell-main' }, { key: 't', label: '轉到' }, { key: 'p', label: '連接埠' }, { key: 's', label: '狀態' }, { key: 'a', label: '動作', cls: 'tw-right' }],
		rows: VSLIST.map(function (v, i) {
			var n = rm_dev_label(v[1]), on = RM.devices.some(function (x) { return x.ip == v[1] && x.online; });
			return { d: '<b>' + U.esc(v[6] || '（未命名）') + '</b>', t: (n ? U.esc(n) + ' ' : '') + '<span class="tw-num tw-muted">' + U.esc(v[1]) + '</span>',
				p: '<span class="tw-num">' + U.esc(v[0]) + (v[2] && v[2] != v[0] ? ' → ' + U.esc(v[2]) : '') + '</span> ' + U.esc(v[3] == 'BOTH' ? 'TCP＋UDP' : v[3]),
				s: on ? U.chip('ok', '裝置在線') : U.chip('warn', '裝置不在線'),
				a: '<div class="tw-row-actions">' + U.button('修改', { small: true, onclick: 'rm_pf_add(' + i + ')' }) + U.button('刪除', { small: true, onclick: 'rm_pf_del(' + i + ')' }) + '</div>' };
		}), empty: '還沒有規則。' });
	h += '<div class="tw-actions">' + U.button('新增：我要讓外面連到…', { primary: true, icon: 'plus', onclick: 'rm_pf_add()' }) +
		(NV.vts_on == '1' && VSLIST.length ? U.button('全部暫停', { onclick: 'rm_pf_onoff(0)', title: '規則保留，之後可以再開啟' }) : '') + '</div>';
	h += '<div class="tw-small tw-muted">「狀態」只看裝置是否在線；外面是否真的連得到，要從外面測試（例如用手機行動網路）。</div>';
	U.set('rm-pf', h);
}
function rm_pf_onoff(on) {
	TW.apply({ sid: 'IPConnection;', fields: { vts_enable_x: on ? '1' : '0' }, title: on ? '開啟連接埠轉送？' : '暫停全部連接埠轉送？',
		body: on ? '' : '<p>規則會保留，外面暫時連不進來。之後按「開啟」就恢復。</p>', impacts: ['防火牆重新載入約 2 秒'] });
}
function rm_pf_del(i) {
	var U = TW, v = VSLIST[i];
	U.listDel({ sid: 'IPConnection;', group: 'VSList', title: '刪除這條轉送規則？', ok: '刪除', danger: true,
		body: '<p><b>' + U.esc(v[6] || v[0]) + '</b>（連接埠 ' + U.esc(v[0]) + ' → ' + U.esc(v[1]) + '）刪除後，外面就連不到這台裝置的這些連接埠。</p>',
		impacts: ['防火牆重新載入約 2 秒'], fields: { VSList_s: i }, extra: { vts_num_x_0: VSLIST.length } });
}
/* 新增（i 沒給）或修改第 i 條 */
function rm_pf_add(i) {
	var U = TW, v = i == null ? null : VSLIST[i], devs = RM.devices.slice();
	if (v && !devs.some(function (d) { return d.ip == v[1]; })) devs.unshift({ ip: v[1], name: '目前的設定（裝置不在線）' });
	if (!devs.length) { U.toast('找不到可以轉送的裝置', 'bad'); return; }
	var body = '<div class="tw-field"><label for="rm-pf-dev">要連到哪台裝置</label><select id="rm-pf-dev">' + devs.map(function (d) {
		return '<option value="' + U.esc(d.ip) + '">' + U.esc((d.name || d.hostname || d.mac) + '（' + d.ip + '）') + (d.online === false ? '　離線' : (d.static_ip === false ? '　未固定 IP' : '')) + '</option>';
	}).join('') + '</select><div class="tw-help" id="rm-pf-devhelp"></div></div>';
	if (!v) body += '<div class="tw-field"><span class="tw-field-label">用途</span><div class="tw-options">' + RM_PURPOSE.map(function (p) {
		return '<button type="button" class="tw-option" id="rm-pp-' + p.id + '" aria-pressed="false" onclick="rm_pf_purpose(\'' + p.id + '\')"><span class="tw-option-title">' + U.esc(p.title) + '</span><span class="tw-option-desc">' + U.esc(p.desc) + '</span></button>';
	}).join('') + '</div></div>';
	body += '<div class="tw-fields"><div class="tw-field"><label for="rm-pf-port">外面的連接埠</label><input type="text" id="rm-pf-port" maxlength="12" placeholder="例如 8080 或 3478:3480"></div>' +
		'<div class="tw-field"><label for="rm-pf-lport">裝置上的連接埠（選填）</label><input type="text" id="rm-pf-lport" maxlength="5" placeholder="跟外面一樣"></div>' +
		'<div class="tw-field"><label for="rm-pf-proto">協定</label><select id="rm-pf-proto"><option value="TCP">TCP</option><option value="UDP">UDP</option><option value="BOTH">TCP＋UDP</option></select></div>' +
		'<div class="tw-field"><label for="rm-pf-name">名稱</label><input type="text" id="rm-pf-name" maxlength="20"></div></div><div id="rm-pf-err" class="tw-small" style="color:var(--bad)"></div>';
	var extra = NV.vts_on != '1' ? { vts_num_x_0: VSLIST.length, vts_enable_x: '1' } : { vts_num_x_0: VSLIST.length };
	var o = { sid: 'IPConnection;', group: 'VSList', title: v ? '修改轉送規則' : '讓外面連到家裡的裝置', body: body, ok: v ? '儲存修改' : '新增並套用',
		impacts: ['防火牆重新載入約 2 秒', '外面的人可以連到這台裝置的這些連接埠：請確認裝置有設密碼'].concat(NV.vts_on != '1' ? ['同時開啟連接埠轉送功能'] : []),
		extra: extra,
		onOk: function () {
			var port = U.$('rm-pf-port').value.trim(), lport = U.$('rm-pf-lport').value.trim(), err = U.$('rm-pf-err'), name = U.$('rm-pf-name').value.trim();
			if (!/^\d{1,5}(:\d{1,5})?(,\d{1,5}(:\d{1,5})?)*$/.test(port)) { err.textContent = '連接埠格式：8080、3478:3480 或 80,443'; return false; }
			if (port.split(/[:,]/).some(function (x) { return +x < 1 || +x > 65535; })) { err.textContent = '連接埠要在 1～65535'; return false; }
			if (lport && (!/^\d{1,5}$/.test(lport) || +lport < 1 || +lport > 65535)) { err.textContent = '裝置上的連接埠要是 1～65535 的單一數字'; return false; }
			if (lport && !/^\d+$/.test(port)) { err.textContent = '外面是範圍或多個連接埠時，裝置上的連接埠要留空'; return false; }
			if (/[<>"'\\,;]/.test(name)) { err.textContent = '名稱不能有 < > " \' \\ , ; 這些符號'; return false; }
			var dev = U.$('rm-pf-dev').value, proto = U.$('rm-pf-proto').value;
			var own = rm_own_clash(port, proto);
			if (own) { err.textContent = '連接埠 ' + own.port + ' 是路由器自己的「' + own.name + '」在用，請換一個外面的連接埠'; return false; }
			for (var k = 0; k < VSLIST.length; k++) {
				if (k === i || !rm_overlap(port, proto, VSLIST[k][0], VSLIST[k][3] || 'TCP')) continue;
				err.textContent = '連接埠跟「' + (VSLIST[k][6] || VSLIST[k][1]) + '」的 ' + VSLIST[k][0] + ' 重疊了，同一個連接埠只能轉給一台'; return false;
			}
			RM.pf = { vts_port_x_0: port, vts_ipaddr_x_0: dev, vts_lport_x_0: lport, vts_proto_x_0: proto, vts_protono_x_0: '', vts_srcip_x_0: v ? v[5] : '', vts_desc_x_0: name || 'padavan-tw' };
			return true;
		},
		fields: function () { return RM.pf; } };
	if (v) { o.del = { VSList_s: i }; U.listEdit(o); } else U.listAdd(o);
	TW.$('rm-pf-dev').onchange = rm_pf_devhelp;
	if (v) {
		TW.$('rm-pf-dev').value = v[1]; TW.$('rm-pf-port').value = v[0]; TW.$('rm-pf-lport').value = v[2] && v[2] != v[0] ? v[2] : '';
		TW.$('rm-pf-proto').value = v[3] || 'TCP'; TW.$('rm-pf-name').value = v[6] || '';
		rm_pf_devhelp();
	} else rm_pf_purpose('ps');
}
function rm_pf_devhelp() {
	var ip = TW.$('rm-pf-dev').value, d = RM.devices.filter(function (x) { return x.ip == ip; })[0], el = TW.$('rm-pf-devhelp');
	if (!el) return;
	el.innerHTML = d && d.static_ip === false ? '這台裝置還沒 <a href="tw_devices.asp#static">固定 IP</a>：位址變了轉送就失效，建議先固定。' : '';
}
function rm_pf_purpose(id) {
	var p = RM_PURPOSE.filter(function (x) { return x.id == id; })[0];
	RM_PURPOSE.forEach(function (x) { var b = TW.$('rm-pp-' + x.id); if (b) b.setAttribute('aria-pressed', x.id == id ? 'true' : 'false'); });
	TW.$('rm-pf-port').value = p.ports; TW.$('rm-pf-proto').value = p.proto; TW.$('rm-pf-name').value = p.id == 'custom' ? '' : p.title;
	if (p.id == 'custom') TW.$('rm-pf-port').focus();
	var name = { ps: /ps[45]|playstation/i, xbox: /xbox/i, switch: /switch|nintendo/i, nas: /nas|synology|diskstation|qnap/i, cam: /cam|nvr|ipc/i }[id];
	if (name) RM.devices.some(function (d) { if (name.test((d.name || '') + ' ' + (d.hostname || '')) || (d.type == { ps: 'game', xbox: 'game', switch: 'game', nas: 'nas', cam: 'camera' }[id])) { TW.$('rm-pf-dev').value = d.ip; return true; } return false; });
}

/* ---------- DMZ（dmz_ip：空白＝關閉；沒有轉送規則的連線全部轉給這台） ---------- */
function rm_dmz_render() {
	var U = TW, ip = NV.dmz_ip, h;
	if (!ip) {
		h = U.conclusion({ state: 'ok', title: '擋掉（建議）', sub: '外面的人連不進來；家裡的裝置照常上網，不受影響' }) +
			'<p class="tw-small">也可以改成「全部轉給一台裝置」（DMZ）。適合：這台路由器後面還接了<b>另一台路由器</b>，或遊戲主機要開放式 NAT 但查不到要開哪些連接埠。' +
			'第 1、2 層照樣優先，WireGuard、黑潮 DNS 和上面的轉送規則都不受影響。</p>' +
			'<div class="tw-actions">' + U.button('改成全部轉給一台裝置（DMZ）', { onclick: 'rm_dmz_set()' }) + '</div>';
	} else {
		var d = RM.devices.filter(function (x) { return x.ip == ip; })[0], n = d ? (d.name || d.hostname || '') : '';
		var sub = !d || !d.online ? '這台裝置現在不在線，外面連進來會連不到' : (d.static_ip === false ? '這台裝置還沒固定 IP，位址變了會轉給別台：請先到裝置頁固定' : '這台裝置在線');
		h = U.conclusion({ state: d && d.online && d.static_ip !== false ? 'warn' : 'bad', title: '全部轉給 ' + (n ? n + '（' + ip + '）' : ip) + '（DMZ）', sub: U.esc(sub) }) +
			'<p class="tw-small">這台裝置等於直接放在網際網路上：請確認它有設密碼、系統有更新。第 1、2 層照樣優先。</p>' +
			'<div class="tw-actions">' + U.button('換一台', { onclick: 'rm_dmz_set()' }) + U.button('改回擋掉', { onclick: 'rm_dmz_off()' }) + '</div>';
	}
	U.set('rm-dmz', h);
}
function rm_dmz_set() {
	var U = TW, devs = RM.devices.slice();
	if (NV.dmz_ip && !devs.some(function (d) { return d.ip == NV.dmz_ip; })) devs.unshift({ ip: NV.dmz_ip, name: '目前的設定（裝置不在線）' });
	if (!devs.length) { U.toast('找不到在線的裝置', 'bad'); return; }
	var body = '<div class="tw-field"><label for="rm-dmz-dev">全部轉給哪台裝置</label><select id="rm-dmz-dev">' + devs.map(function (d) {
		return '<option value="' + U.esc(d.ip) + '"' + (d.ip == NV.dmz_ip ? ' selected' : '') + '>' + U.esc((d.name || d.hostname || d.mac) + '（' + d.ip + '）') + (d.online === false ? '　離線' : (d.static_ip === false ? '　未固定 IP' : '')) + '</option>';
	}).join('') + '</select><div class="tw-help">這台裝置最好先 <a href="tw_devices.asp#static">固定 IP</a>，不然位址變了 DMZ 會轉給別台。</div></div>';
	U.apply({ sid: 'IPConnection;', title: '其他所有連線都轉給一台裝置？', body: body, ok: '套用', danger: true,
		impacts: ['防火牆重新載入約 2 秒', '外面所有沒有符合第 1、2 層的連線，都會轉到這台裝置'], confirmText: '我知道這台裝置會直接暴露在網際網路上',
		onOk: function () { RM.dmz = U.$('rm-dmz-dev').value; return true; }, fields: function () { return { dmz_ip: RM.dmz }; } });
}
function rm_dmz_off() {
	TW.apply({ sid: 'IPConnection;', fields: { dmz_ip: '' }, title: '改回擋掉？', body: '<p>沒有轉送規則的連線改回擋掉；第 1、2 層不受影響。</p>', impacts: ['防火牆重新載入約 2 秒'] });
}

/* ---------- UPnP、網域 ---------- */
function rm_upnp() {
	var U = TW, on = NV.upnp == '1';
	return '<div class="tw-inline">' + U.dot(on ? 'ok' : 'off') + '<b>' + (on ? '開啟' : '關閉') + '</b></div>' +
		'<p class="tw-small">遊戲機、BT、視訊軟體會自己請路由器開連接埠，不用手動設定。方便但比較不安全：家裡的任何程式都能開。</p>' +
		'<label class="tw-switch"><input type="checkbox" id="rm-upnp"' + (on ? ' checked' : '') + '><span class="tw-track"></span>允許裝置自動開連接埠</label>' +
		'<div class="tw-actions">' + U.button('套用', { onclick: 'rm_upnp_apply()' }) + '</div>' +
		'<div class="tw-small tw-muted">目前由 UPnP 開啟的連接埠可以在 <a href="Main_IPTStatus_Content.asp">轉送狀態</a> 查看。</div>';
}
function rm_upnp_apply() {
	var v = TW.$('rm-upnp').checked ? '1' : '0';
	if (v == NV.upnp) { TW.toast('沒有變更'); return; }
	TW.apply({ sid: 'IPConnection;', fields: { upnp_enable_x: v }, title: v == '1' ? '開啟 UPnP？' : '關閉 UPnP？', impacts: ['UPnP 服務重新啟動', v == '1' ? '家裡的程式可以自己開連接埠' : '靠 UPnP 開的連接埠會關閉，遊戲 NAT 類型可能變嚴格'] });
}
function rm_domain(r) {
	var U = TW, h = '<dl class="tw-kv">';
	var dom = NV.kuro_on == '1' && NV.kuro_domain ? NV.kuro_domain : (NV.ddns_on == '1' ? NV.ddns_host : '');
	h += '<dt>網域</dt><dd>' + (dom ? U.esc(dom) : '沒有設定') + '</dd>';
	h += '<dt>自動更新 IP</dt><dd>' + (NV.kuro_on == '1' && NV.kuro_ddns == '1' ? '黑潮 DNS DDNS 開啟' : NV.ddns_on == '1' ? 'DDNS 開啟' : '關閉') + '</dd>';
	if (r && r.cert_expiry_ts) h += '<dt>憑證</dt><dd>' + Math.round((r.cert_expiry_ts - Date.now() / 1000) / 86400) + ' 天後到期（自動更新）</dd>';
	else h += '<dt>憑證</dt><dd class="tw-muted">' + (r && r.available === false ? '--' : (r && r.running === false ? '黑潮 DNS 沒有執行' : '讀不到到期日（還沒有憑證，或黑潮 DNS 暫時沒有回應）')) + '</dd>';
	h += '</dl><p class="tw-small">有了網域，WireGuard 和連接埠轉送就不怕浮動 IP 改變。</p><div class="tw-actions">' + U.button('設定網域與 DDNS', { small: true, href: 'tw_kuroshio.asp#settings' }) + '</div>';
	U.set('rm-domain', h);
}
