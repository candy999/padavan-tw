/*
 * padavan-tw：韌體更新（取代原始的 Advanced_FirmwareUpgrade_Content.asp）
 * 選檔後先在瀏覽器裡讀檔頭（機型、大小），拿錯檔案當場就說，不用等上傳完；
 * 上傳用 XHR 顯示進度，之後看路由器的開機時間確認真的重開過，再比對版本
 */
var FW = { f: null, ok: false, busy: false, t0: 0, up0: 0 };

function page_init() {
	var U = TW;
	U.mount('<a class="tw-ap-back" href="tw_system.asp">' + U.icon('chevron', 16) + '系統</a>' + U.pageHead({ title: '韌體更新', sub: U.esc(U.unent(NV.productid)) + ' · 目前是 ' + U.esc(U.unent(NV.firmver)) }) + '<div id="fw-body" class="tw-page"></div>');
	fw_pick();
	window.addEventListener('beforeunload', function (e) { if (FW.busy) { e.preventDefault(); e.returnValue = ''; } });
}

/* ---------- 選檔 ---------- */
function fw_pick() {
	var U = TW, pid = U.unent(NV.productid), safe = typeof login_safe != 'function' || login_safe();
	if (!safe) { U.set('fw-body', U.card({ title: '這裡不能更新韌體', body: '<p>目前的連線方式不允許更新。請用連到這台的電腦，從區域網路打開後台再試。</p>' })); return; }
	U.set('fw-body',
		U.card({ title: '1. 選擇韌體檔', body: '<label class="tw-drop" id="fw-drop" for="fw-file">' + U.icon('upload', 28) + '<b>選擇檔案，或把檔案拖到這裡</b><span class="tw-small tw-muted">檔名像 padavan-tw-' + U.esc(pid) + '-….trx</span><input type="file" id="fw-file" accept=".trx,.bin" onchange="fw_file(this.files[0])"></label>' +
			'<div id="fw-info" role="status"></div><details><summary class="tw-small">還沒有檔案？</summary><p class="tw-small">到「系統」頁按「檢查更新」，或直接到 <a href="https://github.com/candy999/padavan-tw/releases/latest" target="_blank" rel="noopener">GitHub 發布頁</a>下載檔名有 <b>' + U.esc(pid) + '</b> 的 .trx。下載的是 .zip 要先解壓縮。</p></details>' }) +
		U.card({ title: '2. 更新前', body: '<ul class="tw-ap-next"><li>設定會保留。保險起見先下載一份設定檔</li><li>約 3～4 分鐘不能上網，期間<b>不要關掉路由器的電源</b></li></ul><div class="tw-actions">' + U.button('下載設定檔', { small: true, icon: 'download', href: 'Settings_' + pid + '.CFG' }) + '</div>' }) +
		'<div class="tw-actions tw-ap-foot">' + U.button('取消', { href: 'tw_system.asp' }) + U.button('開始更新', { primary: true, id: 'fw-go', disabled: true, onclick: 'fw_go()' }) + '</div>');
	var d = U.$('fw-drop');
	['dragenter', 'dragover'].forEach(function (e) { d.addEventListener(e, function (x) { x.preventDefault(); d.classList.add('on'); }); });
	['dragleave', 'drop'].forEach(function (e) { d.addEventListener(e, function (x) { x.preventDefault(); d.classList.remove('on'); }); });
	d.addEventListener('drop', function (x) { if (x.dataTransfer.files[0]) fw_file(x.dataTransfer.files[0]); });
	if (FW.f) fw_file(FW.f);
}
/* 檔頭：0-3 識別碼、8-11 編譯時間、12-15 內容大小、36 起 12 bytes 機型（httpd 的 check_header_image() 也看這幾項） */
function fw_file(f) {
	if (!f) return;
	FW.f = f; FW.ok = false;
	var r = new FileReader();
	r.onerror = function () { fw_info({ e: '讀不到這個檔案，請重新選擇' }); };
	r.onload = function () { fw_info(fw_check(new DataView(r.result), f.name, f.size)); };
	r.readAsArrayBuffer(f.slice(0, 64));
}
function fw_check(v, name, size) {
	var pid = TW.unent(NV.productid), p = '', i, c;
	if (size >= 4 && v.getUint32(0) == 0x504b0304) return { e: '這是 .zip 壓縮檔，請先解壓縮，再選裡面的 .trx' };
	if (size < 2097152 || v.byteLength < 64 || v.getUint32(0) != 0x27051956) return { e: '這不是韌體檔。請選副檔名是 .trx 的檔案' };
	for (i = 36; i < 48 && (c = v.getUint8(i)); i++) p += String.fromCharCode(c);
	if (p != pid.slice(0, 12)) return { e: '這個檔案是給 ' + (p || '其他機型') + ' 用的，這台是 ' + pid + '。刷錯機型會開不了機，所以不能用' };
	if (v.getUint32(12) + 64 > size) return { e: '檔案不完整，可能沒下載完。請重新下載' };
	return { name: name, size: size, time: new Date(v.getUint32(8) * 1000) };
}
function fw_info(r) {
	var U = TW;
	FW.ok = !r.e;
	U.$('fw-go').disabled = !FW.ok;
	U.set('fw-info', r.e ? '<div class="tw-note tw-s-bad"><b>' + U.esc(FW.f.name) + '</b><br>' + U.esc(r.e) + '</div>' :
		'<div class="tw-note tw-s-ok"><b>' + U.esc(r.name) + '</b><br>機型正確 · ' + (r.size / 1048576).toFixed(1) + ' MB · ' + r.time.getFullYear() + '/' + (r.time.getMonth() + 1) + '/' + r.time.getDate() + ' 編譯</div>');
}

/* ---------- 更新 ---------- */
function fw_go() {
	if (!FW.ok) return;
	TW.dialog({ title: '開始更新韌體？', body: '<p class="tw-ap-wrap">' + TW.esc(FW.f.name) + '</p>', ok: '開始更新',
		impacts: ['所有人約 3～4 分鐘不能上網', '更新完會自動重新開機，設定保留', '中途不要關電源，也不要關掉這一頁'] }).then(function (y) { if (y) fw_send(); });
}
var FW_STEPS = ['上傳到路由器', '檢查並寫入', '重新開機', '完成'];
function fw_prog(step, pct, txt) {
	var U = TW;
	U.set('fw-body', U.card({ title: step > 2 ? '更新完成' : '更新中，請不要關電源', body: '<ol class="tw-fw-steps">' + FW_STEPS.map(function (s, i) {
		return '<li class="' + (i < step || step > 2 ? 'done' : i == step ? 'now' : '') + '"' + (i == step ? ' aria-current="step"' : '') + '><span>' + (i < step || step > 2 ? U.icon('check', 14) : i + 1) + '</span>' + s + '</li>'; }).join('') + '</ol>' +
		(step > 2 ? '' : '<div class="tw-fw-bar" role="progressbar" aria-valuemin="0" aria-valuemax="100" aria-valuenow="' + Math.round(pct) + '"><i style="width:' + pct + '%"></i></div>') + '<div>' + txt + '</div>' }));
}
function fw_fail(t) {
	FW.busy = false;
	TW.set('fw-body', TW.card({ title: '沒有更新', body: '<div class="tw-note tw-s-bad">' + t + '</div><p>路由器還是原本的韌體，可以正常使用。</p><div class="tw-actions">' + TW.button('重新選擇檔案', { primary: true, onclick: 'fw_pick()' }) + '</div>' }));
}
function fw_get(u, ms) {
	var c = new AbortController(), t = setTimeout(function () { c.abort(); }, ms);
	return fetch(u, { cache: 'no-store', credentials: 'same-origin', signal: c.signal }).then(function (r) { if (!r.ok) throw 0; return r.text(); }).then(function (x) { clearTimeout(t); return x; }, function (e) { clearTimeout(t); throw e; });
}
function fw_send() {
	var d = new FormData(), x = new XMLHttpRequest();
	d.append('current_page', 'tw_firmware.asp'); d.append('next_page', ''); d.append('action_mode', '');
	d.append('file', FW.f);
	FW.busy = true;
	if (typeof disableCheckChangedStatus == 'function') disableCheckChangedStatus();	/* 背景輪詢會跟上傳搶連線 */
	fw_prog(0, 0, '上傳中…');
	x.upload.onprogress = function (e) { if (e.lengthComputable) fw_prog(0, e.loaded / e.total * 100, e.loaded < e.total ? '已上傳 ' + Math.round(e.loaded / e.total * 100) + '%' : '上傳完成，正在檢查檔案…'); };
	x.onload = function () {
		if (x.status == 200 && x.responseText.indexOf('showUpgradeBar') >= 0) fw_wait();
		else fw_fail('路由器檢查檔案沒有通過。檔案可能損壞，或記憶體不夠放。重新下載檔案；還是一樣的話，先重開機再更新一次。');
	};
	x.onerror = function () { fw_fail('上傳中斷。請確認這台電腦還連著路由器，再試一次。'); };
	x.open('POST', '/upgrade.cgi');
	x.send(d);
}
function fw_wait() {
	var t0 = Date.now(), T = typeof board_flash_time == 'function' ? board_flash_time() : 200, down = false, done = false;
	(function tick() {
		if (done) return;
		var s = (Date.now() - t0) / 1000;
		if (s > T + 240) {
			done = true; FW.busy = false;
			TW.set('fw-body', TW.card({ title: '還沒等到路由器回來', body: '<p>先確認這台電腦或手機有連上路由器的 Wi-Fi，再<a href="/">重新打開後台</a>。</p><p>等 5 分鐘還是連不上，把路由器的電源拔掉 10 秒再插上。</p>' }));
			return;
		}
		fw_prog(down ? 2 : 1, Math.min(97, s / T * 100), (down ? '重新開機中…' : '正在寫入，這時候斷電會開不了機…') + '大約還要 ' + (T - s > 60 ? Math.ceil((T - s) / 60) + ' 分鐘' : T - s > 5 ? Math.ceil((T - s) / 10) * 10 + ' 秒' : '一下子'));
		setTimeout(tick, 1000);
	})();
	/* 開機時間比「開始寫入到現在」短，才是真的重開過 */
	(function poll() {
		if (done) return;
		var again = function () { setTimeout(poll, 3000); };
		fw_get('/tw_api.asp?q=router', 5000).then(function (t) {
			var up = JSON.parse(t).uptime_s;
			if (up == null || up > (Date.now() - t0) / 1000) return again();
			return fw_get('/tw_firmware.asp', 8000).then(function (h) {
				var m = /firmver: "([^"]*)"/.exec(h), v = m ? TW.unent(m[1]) : '', old = TW.unent(NV.firmver);
				if (!v) return again();
				done = true; FW.busy = false;
				fw_prog(3, 100, TW.conclusion({ state: 'ok', title: v == old ? '已重新寫入同一個版本' : '已更新到 ' + v, sub: v == old ? TW.esc(v) : '原本是 ' + TW.esc(old) }) + '<div class="tw-actions">' + TW.button('回首頁', { primary: true, href: '/' }) + '</div>');
			});
		}).catch(function () { if ((Date.now() - t0) > 20000) down = true; again(); });
	})();
}
