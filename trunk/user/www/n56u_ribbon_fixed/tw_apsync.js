/*
 * padavan-tw：多台 AP 的 Wi-Fi 同步與統一管理（docs/MULTI-AP.md 第 4 節；後端 rc 的 tw_sync.c）
 * 狀態在 /tw_api.asp?q=roam 的 sync；操作 POST /tw_ap_api.cgi。密碼不會出現在這裡。
 */
function as_post(d) {
	var b = Object.keys(d).map(function (k) { return k + '=' + encodeURIComponent(d[k]); }).join('&');
	return fetch('/tw_ap_api.cgi', { method: 'POST', credentials: 'same-origin', cache: 'no-store', headers: { 'Content-Type': 'application/x-www-form-urlencoded', 'X-TW-Request': '1' }, body: b })
		.then(function (r) { return r.json(); }).catch(function () { return { ok: 0 }; })
		.then(function (r) { if (!r.ok) TW.toast(r.msg || '沒有成功，請再試一次', 'bad'); return !!r.ok; });
}
/* 設定存好到狀態檔更新最多約 10 秒，這段時間先顯示剛選的 */
function as_sync() { var s = (AP.r && AP.r.sync) || null, w = AP.want; return s && w && Date.now() < w.t && s.mode != w.s.mode ? w.s : s; }
function as_member(id) { return ((as_sync() || {}).members || []).filter(function (m) { return m.id == id; })[0]; }
function as_source() { return ap_list().filter(function (a) { return a.sync_src && a.online && !a.self; })[0]; }
function as_set(mode) {
	return as_post({ op: 'mode', v: mode }).then(function (ok) {
		if (!ok) return false;
		AP.want = { t: Date.now() + 12000, s: { mode: mode, can: as_sync().can, members: [], joined: false, pairing: mode == 'src' ? 300 : 0 } };
		return true;
	});
}
function as_start_src() {
	var U = TW, o = as_source();
	if (!as_sync().can) { U.toast('這台的 Wi-Fi 要先設密碼（WPA／WPA2）', 'bad'); return; }
	U.dialog({ title: '以這台的 Wi-Fi 為準？', ok: '開始同步',
		body: (o ? '<p class="tw-v-warn"><b>「' + U.esc(ap_name(o)) + '」已經是來源了。</b>家裡只留一台當來源。</p>' : '') + '<p>其他 AP 加入後，會跟這台用一樣的 Wi-Fi 名稱和密碼。以後只要改這台。</p>',
		impacts: ['接下來 5 分鐘可以讓其他 AP 加入', '這台的 Wi-Fi 不會中斷'] }).then(function (y) {
		if (y) as_set('src').then(function (ok) { if (ok) { AP.draw(); setTimeout(as_pair, 6000); } });
	});
}
function as_pair() { as_post({ op: 'pair' }).then(function (ok) { if (ok && as_sync()) { as_sync().pairing = 300; AP.draw(); } }); }
function as_follow() {
	TW.dialog({ title: '跟著來源的 Wi-Fi？', ok: '加入', body: '<p>這台的 Wi-Fi 名稱和密碼會換成跟來源一樣，之後自動跟著改。</p>',
		impacts: ['名稱或密碼不同時，這台的 Wi-Fi 會中斷約 20 秒'] }).then(function (y) { if (y) as_set('follow').then(function (ok) { if (ok) AP.draw(); }); });
}
function as_stop() {
	var src = as_sync().mode == 'src';
	TW.dialog({ title: '停止同步？', ok: '停止', body: '<p>' + (src ? '各台保留現在的名稱和密碼，之後改這台不會再影響其他台。' : '這台保留現在的名稱和密碼，之後不再跟著來源改。') + '</p>' }).then(function (y) { if (y) as_set('off').then(function (ok) { if (ok) AP.draw(); }); });
}

var AS_ST = { ok: ['ok', '已同步'], wait: ['info', '更新中'], err: ['bad', '沒有套用'], off: ['warn', '沒有回應'] };
function as_card(role) {
	var U = TW, s = as_sync(), h, src, kids;
	if (!s) return '';
	if (s.mode == 'src') {
		kids = s.members || [];
		h = kids.length ? '<ul class="tw-ap-up">' + kids.map(function (m) { var a = ap_by(m.id), t = AS_ST[m.state] || AS_ST.off; return '<li><span class="tw-ap-up-t"><b>' + U.esc(a ? ap_name(a) : m.id) + '</b></span>' + U.chip(t[0], t[1]) + '</li>'; }).join('') + '</ul>'
			: '<p class="tw-muted">還沒有 AP 加入。</p>';
		h += s.pairing > 0 ? '<div class="tw-note tw-s-info">正在等 AP 加入，還有 ' + Math.ceil(s.pairing / 60) + ' 分鐘。到那台的「多台 AP」頁，按「跟著來源」。</div>' : '';
		h += '<div class="tw-actions">' + (s.pairing > 0 ? '' : U.button('讓新的 AP 加入', { small: true, primary: !kids.length, onclick: 'as_pair()' })) + U.button('改名稱或密碼', { small: true, href: 'tw_wifi.asp' }) + U.button('停止同步', { small: true, onclick: 'as_stop()' }) + '</div>';
		return U.card({ id: 'sync', title: 'Wi-Fi 同步', body: '<p>這台是來源。改這台的名稱或密碼，其他台會自動跟著改。</p>' + h });
	}
	if (s.mode == 'follow') {
		src = s.joined ? ap_by(s.src) : as_source();
		if (s.joined) {
			var lost = s.ago < 0 || s.ago > 600, t = s.state == 'err' ? AS_ST.err : lost ? ['warn', '找不到來源'] : AS_ST[s.state] || AS_ST.ok;
			h = '<p>' + U.chip(t[0], t[1]) + ' 跟著「' + U.esc(src ? ap_name(src) : s.src) + '」的 Wi-Fi 名稱和密碼。</p>' + (lost && s.ago > 0 ? '<p class="tw-small tw-muted">上次收到是 ' + U.fmtDur(s.ago) + '前，這台先用現在的設定。來源恢復原廠設定過的話，請停止後重新加入。</p>' : '');
		} else h = '<div class="tw-note tw-s-info">正在加入。' + (!src ? '還沒找到來源，請在主要的那台按「以這台為準」。' : src.pairing ? '已找到「' + U.esc(ap_name(src)) + '」，幾秒內完成。' : '請到「' + U.esc(ap_name(src)) + '」按「讓新的 AP 加入」。') + '</div><p class="tw-small tw-muted">兩台現在的 Wi-Fi 名稱和密碼要相同，或這台是用來源的 Wi-Fi 接回的。</p>';
		return U.card({ id: 'sync', title: 'Wi-Fi 同步', body: h + '<div class="tw-actions">' + U.button('停止同步', { small: true, onclick: 'as_stop()' }) + '</div>' });
	}
	src = as_source();
	h = '<p>' + (src ? '「' + U.esc(ap_name(src)) + '」是來源。加入後，這台的 Wi-Fi 名稱和密碼會跟它一樣。' : '選一台當來源，其他台跟著它。以後改名稱或密碼只要改一次。') + '</p><div class="tw-actions">';
	h += src || role != 'router' ? U.button('跟著來源', { small: true, primary: !!src, onclick: 'as_follow()' }) + (src ? '' : U.button('以這台為準', { small: true, onclick: 'as_start_src()' })) : U.button('以這台為準', { small: true, primary: true, onclick: 'as_start_src()' });
	return U.card({ id: 'sync', title: 'Wi-Fi 同步', body: h + '</div>' });
}

/* ---------- 來源替其他台改名、換頻道、重新開機（點圖上那台） ---------- */
function as_actions(a) {
	var U = TW, m = as_member(a.id);
	if (a.self || !a.online || !m || m.state == 'off') return '';
	return '<div class="tw-actions">' + U.button('改名', { small: true, onclick: 'as_name()' }) + U.button('換頻道', { small: true, onclick: 'as_chan()' }) + U.button('重新開機', { small: true, onclick: 'as_reboot()' }) + '</div>';
}
function as_cmd(o, msg) { return as_post(o).then(function (ok) { if (ok) TW.toast(msg, 'ok'); return ok; }); }
function as_name() {
	var a = ap_by(AP.sel);
	TW.dialog({ title: '改名', ok: '儲存', body: '<div class="tw-field"><label for="as-name">這台叫什麼</label><input type="text" id="as-name" maxlength="10" value="' + TW.esc(a.name) + '"></div>', onOk: function () {
		var v = TW.$('as-name').value.trim();
		if (!v || new Blob([v]).size > 32) { TW.toast('請輸入 1～10 個字', 'bad'); return false; }
		as_cmd({ op: 'cmd', id: a.id, 'do': 'name', name: v }, '已送出，約 10 秒後更新');
	} });
}
var AS_CH5 = [36, 40, 44, 48, 52, 56, 60, 64, 100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140, 144, 149, 153, 157, 161, 165];
function as_chan() {
	var a = ap_by(AP.sel), U = TW, sel = function (id, l, cur) { return '<select id="' + id + '">' + l.map(function (c) { return '<option' + (c == cur ? ' selected' : '') + '>' + c + '</option>'; }).join('') + '</select>'; };
	var up = a.uplink == 'wifi' || (a.backup && a.backup.on) ? a.up_band : 0;
	U.dialog({ title: '「' + ap_name(a) + '」換頻道', ok: '套用', impacts: ['有改的頻段會中斷約 20 秒'],
		body: (up == 2 ? '' : '<div class="tw-field"><label for="as-c2">2.4G</label>' + sel('as-c2', [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11], a.ch24) + '</div>') + (up == 5 ? '' : '<div class="tw-field"><label for="as-c5">5G</label>' + sel('as-c5', AS_CH5, a.ch5) + '</div>') + (up ? '<p class="tw-small tw-muted">' + (up == 5 ? '5G' : '2.4G') + ' 用來接回上一台，頻道跟著上一台。</p>' : ''),
		onOk: function () {
			var b2 = U.$('as-c2'), b5 = U.$('as-c5'), q = [];
			if (b2 && +b2.value != a.ch24) q.push([2, b2.value]);
			if (b5 && +b5.value != a.ch5) q.push([5, b5.value]);
			if (q.length) as_chan_send(q.map(function (c) { return [a, c[0], c[1]]; }));
		} });
}
function as_chan_send(q) {
	return q.reduce(function (p, c) { return p.then(function (ok) { return ok && as_post({ op: 'cmd', id: c[0].id, 'do': 'chan', band: c[1], ch: c[2] }); }); }, Promise.resolve(true)).then(function (ok) { if (ok) TW.toast('已送出，會一台一台換', 'ok'); });
}
function as_reboot() {
	var a = ap_by(AP.sel);
	TW.dialog({ title: '「' + ap_name(a) + '」重新開機？', ok: '重新開機', impacts: ['連在這台的裝置會斷線約 2 分鐘'] }).then(function (y) { if (y) as_cmd({ op: 'cmd', id: a.id, 'do': 'reboot' }, '已送出'); });
}

/* ---------- 頻道互相干擾：算出怎麼錯開，使用者確認才換 ---------- */
function as_block(b, ch) { return b == 2 ? (ch <= 3 ? 1 : ch <= 8 ? 6 : 11) : ch >= 149 ? 149 : 36 + Math.floor((ch - 36) / 16) * 16; }
function as_plan() {
	var plan = [], up = function (a, b) { return a.role != 'router' && a.up_band == b; };
	if (!as_sync() || as_sync().mode != 'src') return plan;
	[2, 5].forEach(function (b) {
		var k = b == 2 ? 'ch24' : 'ch5', l = ap_list().filter(function (a) { return a.online && a[k] > 0; }), use = {}, can = b == 2 ? [1, 6, 11] : [36, 149];
		/* 不能動的先佔位：這台自己、用這個頻段接回的（跟上一台同頻道是正常的）、沒加入同步的 */
		l.filter(function (a) { return a.self || !as_member(a.id); }).forEach(function (a) { var x = as_block(b, a[k]); use[x] = (use[x] || 0) + 1; });
		l.filter(function (a) { return !a.self && as_member(a.id) && !up(a, b); }).forEach(function (a) {
			var x = as_block(b, a[k]), t = can.slice().sort(function (p, q) { return (use[p] || 0) - (use[q] || 0); })[0];
			if (use[x] && (use[t] || 0) < use[x]) { plan.push([a, b, t]); x = t; }
			use[x] = (use[x] || 0) + 1;
		});
	});
	return plan;
}
function as_plan_card() {
	var U = TW, p = as_plan();
	if (!p.length) return '';
	return U.card({ id: 'chan', title: '頻道可以錯開', body: '<p>有 AP 用到一樣的頻道，靠得近時會互相拖慢。</p><ul class="tw-ap-devs">' + p.map(function (c) {
		return '<li><span>' + U.esc(ap_name(c[0])) + '</span><span class="tw-muted">' + (c[1] == 5 ? '5G' : '2.4G') + '</span><span class="tw-num">' + c[0][c[1] == 5 ? 'ch5' : 'ch24'] + ' → ' + c[2] + '</span></li>'; }).join('') +
		'</ul><div class="tw-actions">' + U.button('錯開頻道', { small: true, primary: true, onclick: 'as_plan_go()' }) + '</div>' });
}
function as_plan_go() {
	var p = as_plan();
	TW.dialog({ title: '錯開頻道？', ok: '開始換', impacts: ['一次換一台，換到的那台 Wi-Fi 中斷約 20 秒', '之後固定用新頻道，不再自動選'] }).then(function (y) { if (y) as_chan_send(p); });
}
