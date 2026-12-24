/*
 * padavan-tw：怎麼上網（docs/TRAVEL-MODE.md）：網路線，或用別人的 Wi-Fi（飯店、店家、手機分享）
 * 搜尋、清單、密碼欄沿用 tw_p_uplink.js（UL.how='wan'），這裡只換頁面骨架與套用。
 * Wi-Fi 上網＝中繼頻段的 mode_x=4、sta_wisp=1：rc 會把 WAN 換成 apcli 介面並做 NAT，裝置都在這台後面。
 * WAN 只能是一個頻段（get_apcli_wisp_ifname() 先看 2.4G），所以另一個頻段的中繼要關掉。
 */
var WW = { band: '', now: null, wan: null };
var WW_PROTO = { pppoe: 'PPPoE 撥號', dhcp: '自動取得 IP', static: '固定 IP', pptp: 'PPTP', l2tp: 'L2TP' };

function ww_cur() {
	function on(p) { return NV[p + '_radio'] != '0' && /^[34]$/.test(NV[p + '_mode']) && NV[p + '_wisp'] == '1' && NV[p + '_sta']; }
	return NV.sw_mode == '3' ? null : on('rt') ? { band: 2, ssid: NV.rt_sta } : on('wl') ? { band: 5, ssid: NV.wl_sta } : null;
}

function page_init() {
	var U = TW;
	WW.now = ww_cur();
	WW.how = location.hash == '#wifi' || WW.now ? 'wifi' : 'wire';
	UL.how = 'wan';
	if (WW.now) UL.pick = WW.now.ssid;
	U.mount('<a class="tw-ap-back" href="tw_internet.asp">' + U.icon('chevron', 16) + '網際網路</a>' +
		U.pageHead({ title: '怎麼上網', sub: '這台路由器的網路從哪裡來' }) + '<div id="ww-now"></div><div id="ul-body" class="tw-page"></div>');
	if (NV.sw_mode == '3') {
		U.set('ul-body', U.stateBox('error', '這台目前是 AP，網路由主路由器負責。要在外面用這台上網，先把它改回主路由器。') + '<div class="tw-actions">' + U.button('這台 AP 的設定', { href: 'tw_ap.asp' }) + '</div>');
		return;
	}
	/* 正在用 Wi-Fi 上網就不自動搜尋：搜尋會讓目前的連線頓幾秒，還沒接上時也會打斷驅動自己的搜尋 */
	UL.idle = !!WW.now;
	ww_render();
	if (WW.how == 'wifi' && !UL.idle) ul_scan();
	if (!WW.now) U.poll(bk_load, 5000);
	U.poll(function () { return U.api('wan').then(function (r) { WW.wan = r; ww_status(); }); }, 5000);
}
/* 這頁不用 AP 名單 */
function ul_now() {}

function ww_status() {
	var U = TW, r = WW.wan, w = WW.now, h = '';
	/* 斷線備援動作中：上面直接講現在在做什麼（tw_p_backup.js） */
	if ((h = bk_now())) return U.set('ww-now', h);
	if (!r || U.guard(r)) return;
	if (w) {
		if (r.connected && r.internet != 'bad') h = U.conclusion({ state: 'ok', title: '正在用 Wi-Fi 上網：' + w.ssid, sub: (w.band == 5 ? '5G' : '2.4G') + (r.ip4 ? ' · 拿到的位址 ' + U.esc(r.ip4) : '') });
		else if (r.connected) h = U.conclusion({ state: 'warn', title: '已接上 ' + w.ssid + '，但連不到外面', sub: '用手機連這台的 Wi-Fi 打開任一個網頁，看看是不是要先登入' });
		else h = U.conclusion({ state: 'bad', title: '還沒接上 ' + w.ssid, sub: '正在自動搜尋所有頻道。一直接不上時，檢查密碼或移近一點' }) + (r.last_error ? '<div class="tw-note tw-s-bad">' + U.esc(r.last_error) + '</div>' : '');
	} else if (r.connected && /USB/.test(r.proto_label || '')) h = U.conclusion({ state: 'ok', title: '正在用手機 USB 線上網', sub: '手機拔掉就自動回到網路線' });
	else h = U.conclusion({ state: r.connected ? 'ok' : 'bad', title: r.connected ? '正在用網路線上網' : '網路線目前沒有網路', sub: U.esc(WW_PROTO[NV.wan_proto] || NV.wan_proto) + (BK.r && BK.r.on ? ' · 斷線自動處理待命中' : '') });
	U.set('ww-now', h);
}

function ww_render() {
	var U = TW, how = [['wire', 'link', '網路線', '家裡平常用這個：數據機或牆上的網路孔'], ['wifi', 'wifi', 'Wi-Fi', '旅館、店家或手機分享。你的裝置都連這台，外面只看得到這台']];
	var h = U.card({ title: '1. 網路從哪裡來', body: '<div class="tw-options" role="group" aria-label="網路從哪裡來">' + how.map(function (o) {
		return '<button type="button" class="tw-option" aria-pressed="' + (WW.how == o[0]) + '" onclick="ww_how(\'' + o[0] + '\')"><span class="tw-option-title"><span class="tw-inline">' + U.icon(o[1], 18) + o[2] + '</span>' + ((WW.now ? 'wifi' : 'wire') == o[0] ? bk_busy() ? BK.r.state == 'back' ? U.chip('ok', '已恢復') : U.chip('bad', '斷線') : U.chip('info', '目前') : '') + '</span><span class="tw-option-desc">' + o[3] + '</span></button>'; }).join('') + '</div>' });
	if (WW.how == 'wifi') h += U.card({ title: '2. 選 Wi-Fi', bodyId: 'ul-pick', body: '' });
	else if (WW.now) h += U.card({ title: '2. 改回網路線', body: '<p>會用原本的連線方式：<b>' + U.esc(WW_PROTO[ww_wire()] || ww_wire()) + '</b>，帳號密碼都還在。先把網路線接到 WAN 孔。</p>' });
	else h += (bk_busy() ? '' : '<div class="tw-note tw-s-info">已經是網路線。要改撥號帳號或固定 IP，或用手機 USB 線上網，到<a href="tw_internet.asp#isp">連線方式</a>。</div>') + bk_card();
	h += '<div id="ul-err" role="alert"></div>';
	if (WW.how == 'wifi' || WW.now) h += '<div class="tw-actions tw-ap-foot">' + U.button('取消', { href: 'tw_internet.asp' }) + U.button('套用', { primary: true, onclick: 'ww_apply()' }) + '</div>';
	U.set('ul-body', h);
	ul_draw();
	bk_draw();
}
function ww_how(v) { ul_keep(); WW.how = v; ww_render(); if (v == 'wifi' && !UL.idle && !UL.list.length && UL.scanning <= 0) ul_scan(); }
function ww_wire() { return WW.now ? NV.wire_proto || NV.wan_proto || 'dhcp' : NV.wan_proto; }
function ul_saved() { return UL.pick && (UL.pick == NV.wl_sta || UL.pick == NV.rt_sta); }

/* 兩個頻段都有時：5G 訊號夠好（-70 以上）就用 5G，不然 2.4G 比較穩 */
function ww_best(a) {
	var r = { 2: -999, 5: -999 };
	if (!a) return ul_has5() && WW.now && WW.now.ssid == UL.pick ? WW.now.band : 2;
	a.aps.forEach(function (x) { x.forEach(function (y) { if (y.rssi > r[y.band]) r[y.band] = y.rssi; }); });
	return r[5] >= -70 || r[2] == -999 ? 5 : 2;
}
function ww_band(a) {
	var two = a ? a.b2 && a.b5 : ul_has5(), b = ww_best(a), t = { 2: '2.4G', 5: '5G' };
	if (!two) return '';
	return '<div class="tw-field"><label for="ww-band">用哪個頻段接</label><select id="ww-band" onchange="WW.band=this.value">' +
		(a ? '<option value="">自動：這裡用 ' + t[b] + '（建議）</option>' : '') + [2, 5].map(function (x) { return '<option value="' + x + '"' + (String(WW.band || (a ? '' : b)) == String(x) ? ' selected' : '') + '>' + t[x] + '</option>'; }).join('') +
		'</select><div class="tw-help">5G 比較快，2.4G 傳得比較遠</div></div>';
}

function ww_apply() {
	var U = TW, f = {}, e = '', a, ssid, psk, lock, band, imp;
	ul_keep();
	if (WW.how == 'wire') {
		['rt', 'wl'].forEach(function (p) { if (/^[34]$/.test(NV[p + '_mode'])) f[p + '_mode_x'] = '0'; });
		f.wan_proto = ww_wire();
		return ww_send(f, '改回用網路線上網？', ['Wi-Fi 會斷線約 30 秒，手機會自動連回來', '連線方式改回 ' + (WW_PROTO[f.wan_proto] || f.wan_proto)]);
	}
	ssid = UL.pick || ''; a = UL.manual ? null : ul_net();
	psk = UL.psk || (ul_saved() ? null : '');
	lock = a ? a.lock : psk !== '';
	band = a && !a.b5 ? 2 : a && !a.b2 ? 5 : parseInt(U.$('ww-band') && U.$('ww-band').value || ww_best(a), 10);
	if (UL.idle && !UL.manual) e = '目前已經設定用「' + U.esc(ssid) + '」上網。要換別的，先按「搜尋附近的 Wi-Fi」';
	else if (!ssid) e = UL.manual ? '請輸入 Wi-Fi 名稱' : '請先選一個 Wi-Fi';
	else if (ul_bytes(ssid) > 32) e = 'Wi-Fi 名稱太長';
	else if (lock && psk !== null && (psk.length < 8 || psk.length > 63)) e = 'Wi-Fi 密碼要 8 到 63 個字';
	else if (psk && /[^\x20-\x7e]/.test(psk)) e = '密碼只能用英文字母、數字與一般符號';
	else if (NV[(band == 5 ? 'wl' : 'rt') + '_radio'] == '0') e = '這台的 ' + (band == 5 ? '5G' : '2.4G') + ' Wi-Fi 是關的，先到 <a href="tw_wifi.asp">Wi-Fi</a> 頁打開';
	U.set('ul-err', e ? '<div class="tw-note tw-s-bad">' + e + '</div>' : '');
	if (e) return;

	var p = band == 5 ? 'wl' : 'rt', q = band == 5 ? 'rt' : 'wl';
	f[p + '_mode_x'] = '4';
	f[p + '_sta_ssid'] = ssid;
	f[p + '_sta_bssid'] = '';
	f[p + '_sta_auto'] = '1';
	f[p + '_sta_wisp'] = '1';
	f[p + '_sta_auth_mode'] = lock ? 'psk' : 'open';
	if (lock) { f[p + '_sta_wpa_mode'] = a && a.wpa == 1 ? '1' : '2'; f[p + '_sta_crypto'] = a && a.enc == 'tkip' ? 'tkip' : 'aes'; }
	/* 沿用密碼但換了頻段：那個頻段可能沒存過，要重新輸入 */
	if (lock && psk === null && NV[p + '_sta'] != ssid) { U.set('ul-err', '<div class="tw-note tw-s-bad">換了頻段，請再輸入一次密碼</div>'); return; }
	if (lock && psk !== null) f[p + '_sta_wpa_psk'] = psk;
	if (/^[34]$/.test(NV[q + '_mode'])) f[q + '_mode_x'] = '0';
	if (!WW.now) f.tw_wire_proto = NV.wan_proto;
	f.wan_proto = 'dhcp';
	/* 手機 USB 線優先於 Wi-Fi：沒關掉的話，插著手機就不會用 Wi-Fi 上網 */
	if (NV.modem_rule == '1' && NV.modem_type == '3') f.modem_rule = '0';
	if (UL.tw) { f.wl_country_code = 'TW'; f.rt_country_code = 'TW'; }
	imp = ['Wi-Fi 會斷線約 30 秒，手機會自動連回來', '這台的 Wi-Fi 名稱和密碼不變'];
	if (!WW.now) imp.push('網路線不再當上網來源。原本的連線方式（' + (WW_PROTO[NV.wan_proto] || NV.wan_proto) + '）會記住，隨時可以改回來');
	ww_send(f, '改用「' + ssid + '」上網？', imp);
}
function ww_send(f, title, imp) {
	TW.apply({ sid: (f.modem_rule ? 'General;' : '') + 'WLANConfig11b;' + (ul_has5() ? 'WLANConfig11a;' : '') + 'Layer3Forwarding;IPConnection;', fields: f, title: title, impacts: imp });
}
