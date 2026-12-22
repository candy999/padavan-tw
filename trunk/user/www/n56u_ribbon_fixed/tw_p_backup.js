/*
 * padavan-tw：斷線備援（docs/WAN-BACKUP.md）：網路線斷了，自動改用登記過的手機熱點，網路線恢復再切回
 * 放在「怎麼上網」頁。接手機的方法跟 Wi-Fi 上網一樣（mode_x=4、sta_wisp=1），差別是由 rc 自動切換。
 * 狀態與名單都從 /tw_api.asp?q=wanbk 來；密碼只寫不讀，頁面拿不到已存的密碼。
 */
var BK = { r: null, scan: null };
var BK_MAX = 8;

function bk_min(s) { return s < 60 ? '不到 1 分鐘' : Math.floor(s / 60) + ' 分鐘'; }
function bk_busy() { return BK.r && BK.r.on && /^(search|up|back)$/.test(BK.r.state); }

function bk_load() { return TW.api('wanbk').then(function (r) { var b = BK.r && BK.r.state; BK.r = r; if (r && r.state != b && WW.how == 'wire') ww_render(); else bk_draw(); ww_status(); }); }

/* 頁面最上面的結論：備援動作中才蓋過原本的「正在用網路線上網」 */
function bk_now() {
	var U = TW, r = BK.r, h;
	if (!bk_busy()) return '';
	if (r.state == 'up') h = U.conclusion({ state: 'warn', title: '網路線斷了，正在用「' + r.cur + '」的網路', sub: '已經用了 ' + bk_min(r.used_s) + '。網路線恢復後會自動切回' });
	else if (r.state == 'back') h = U.conclusion({ state: 'ok', title: '網路線好了，目前仍用「' + r.cur + '」', sub: r.back_s < 0 ? '你設定成不自動切回，準備好再按「現在就切回」' : '約 ' + Math.ceil(r.back_s / 60) + ' 分鐘後切回，切換時網路會斷一下' });
	else h = U.conclusion({ state: 'bad', title: '網路線斷了，正在找手機熱點', sub: '會一直找到接上或網路線恢復為止。現在打開手機熱點也來得及，通常 1～2 分鐘會接上' });
	return h + bk_steps(r);
}
function bk_steps(r) {
	var U = TW, up = r.state == 'up' || r.state == 'back', s = [
		[r.state == 'back' ? 'ok' : 'bad', '網路線', r.state == 'back' ? '背景測試過，可以上網' : r.wire.why, r.state == 'back' ? '' : r.wire.next_s + ' 秒後再檢查'],
		[up ? 'ok' : 'run', '手機熱點', up ? '接上「' + r.cur + '」，' + (r.band == 5 ? '5G' : '2.4G') + '，訊號' + U.signal(r.rssi).label : '還沒看到：' + r.list.map(function (a) { return a.ssid; }).join('、'), up ? '' : '第 ' + r.tries + ' 次尋找'],
		[up ? 'ok' : 'wait', '連著的設備', up ? '可以上網' : '等接上手機', '']];
	return '<ol class="tw-bk-steps">' + s.map(function (x) {
		return '<li class="tw-bk-' + x[0] + '"><span class="tw-bk-ico">' + U.icon({ ok: 'check', bad: 'x', run: 'search', wait: 'clock' }[x[0]], 16) + '</span><div><b>' + x[1] + '</b><span>' + U.esc(x[2]) + '</span></div><small>' + U.esc(x[3]) + '</small></li>'; }).join('') + '</ol>' +
		(r.state == 'back' ? '<div class="tw-actions">' + U.button('現在就切回', { small: true, icon: 'link', onclick: "bk_do('wire')" }) + '</div>' : '');
}

function bk_card() {
	return TW.card({ title: '網路線斷了怎麼辦', bodyId: 'bk-body', body: '' });
}
function bk_draw() {
	var U = TW, r = BK.r, h, n;
	if (!U.$('bk-body')) return;
	if ((h = U.guard(r, { unavailable: '這版韌體還沒有斷線備援' }))) return U.set('bk-body', h);
	n = r.list.length;
	h = '<label class="tw-switch"><input type="checkbox" id="bk-on"' + (r.on ? ' checked' : '') + ' onchange="bk_toggle(this.checked)"><span class="tw-track"></span>自動改用手機熱點</label>' +
		'<p class="tw-lead">網路線斷線又救不回來時，路由器會自己去連登記過的手機，網路線恢復再自動切回。平常有網路時不會搜尋，不影響 Wi-Fi。</p>';
	if (r.on) {
		if (n) h += '<ul class="tw-bk-list">' + r.list.map(function (a, i) {
			var cur = (r.state == 'up' || r.state == 'back') && r.cur == a.ssid;
			return '<li' + (cur ? ' class="on"' : '') + '><span class="tw-bk-phone">' + U.icon('phone', 20) + '</span><div class="tw-bk-n"><b>' + U.esc(a.ssid) + '</b>' + (cur ? U.chip('info', '使用中') : a.test == 'psk' ? U.chip('bad', '密碼不對') : '') +
				'<span>' + (a.test == 'psk' ? '試連失敗，請重新輸入密碼' : a.test == 'ok' ? '試連成功過' + (a.last_ts ? ' · 上次備援 ' + U.fmtTime(a.last_ts, true) : '') : '還沒試連過，建議先試一次') + '</span></div>' +
				'<div class="tw-bk-act">' + (i && !bk_busy() ? '<button type="button" class="tw-btn tw-btn-sm tw-btn-ghost" onclick="bk_up(' + i + ')" title="往前移，先找這一支">優先</button>' : '') +
				(bk_busy() ? '' : U.button('試連', { small: true, onclick: 'bk_test(' + i + ')' })) + U.button('修改', { small: true, onclick: 'bk_edit(' + i + ')' }) + '</div></li>'; }).join('') + '</ul>';
		else h += U.stateBox('empty', '還沒登記手機。先加一支，斷線時才接得上');
		h += '<div class="tw-actions">' + U.button('新增手機熱點', { icon: 'plus', small: true, primary: !n, disabled: n >= BK_MAX, onclick: 'bk_edit(-1)' }) + (n > 1 ? '<span class="tw-small tw-muted">同時找到好幾支時，先用排在前面的</span>' : '') + '</div>';
		h += '<div class="tw-field"><label for="bk-hold">接上手機後，至少用多久才切回網路線</label><select id="bk-hold" onchange="BK.r.hold_min=+this.value;bk_do(\'hold\',{min:this.value})">' + [[5, '5 分鐘（建議）'], [10, '10 分鐘'], [30, '30 分鐘'], [60, '1 小時'], [0, '不自動切回，我自己按']].map(function (o) { return '<option value="' + o[0] + '"' + (r.hold_min == o[0] ? ' selected' : '') + '>' + o[1] + '</option>'; }).join('') + '</select><div class="tw-help">這段時間網路不會切換，讓門鎖這類設備有時間連上。手機離開時，網路線好了就會馬上切回</div></div>';
		h += '<div class="tw-note tw-s-info"><b>斷線時你只要做一件事：打開手機熱點。</b><br>iPhone 要先打開「最大化相容性」，並停在個人熱點的畫面等它接上。在門外能不能接上，先站在那裡按「試連」確認。</div>';
	}
	U.set('bk-body', h);
}

/* ---------- 名單 ---------- */
function bk_do(act, o) {
	o = o || {}; o.act = act;
	return TW.api('wanbkset', o).then(function (r) { if (!r || !r.ok) TW.toast((r && r.msg) || '沒有存成功，請再試一次', 'bad'); return bk_load(); });
}
function bk_toggle(on) { BK.r.on = on; bk_draw(); bk_do(on ? 'on' : 'off'); }
function bk_up(i) { var l = BK.r.list; l.splice(i - 1, 0, l.splice(i, 1)[0]); bk_draw(); bk_do('up', { i: i }); }
function bk_test(i) {
	var a = BK.r.list[i];
	TW.dialog({ title: '試連「' + a.ssid + '」？', body: '<p>先打開這支手機的熱點。只確認名稱和密碼對不對，不會動到現在的網路線。</p>', impacts: ['2.4G Wi-Fi 會斷一下，約 30 秒內自動恢復', '用掉手機一點點流量'], ok: '開始試連', onOk: function () { bk_do('test', { i: i }); } });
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
