/*
 * padavan-tw：黑潮 DNS 的「日誌」分頁（移植自 LuCI log.js，GPL-3.0-or-later，跟到 3.7.0）：
 * 「出問題了」標記、查詢紀錄（篩選、一鍵複製給 AI）、執行紀錄、帶金鑰的除錯網址。
 * 網域、來源、規則、附註都是外來的文字：一律 esc，當純文字顯示
 */
(function (K) {
	'use strict';
	var U = TW, esc = U.esc;
	var QRESULT = { hit: '快取', miss: '上游', blocked: '擋掉', stale: '過期資料', rewrite: '自訂對應' };
	var QTYPE = { 1: 'A', 2: 'NS', 5: 'CNAME', 6: 'SOA', 12: 'PTR', 15: 'MX', 16: 'TXT', 28: 'AAAA', 33: 'SRV', 64: 'SVCB', 65: 'HTTPS' };
	var RCODE = { 1: 'FORMERR', 2: 'SERVFAIL', 3: 'NXDOMAIN', 4: 'NOTIMP', 5: 'REFUSED' };
	var RESULTS = [['', '全部結果'], ['blocked', '擋掉'], ['fail', '失敗'], ['swap', 'CDN 換過節點'], ['miss', '上游'], ['hit', '快取'], ['stale', '過期資料'], ['rewrite', '自訂對應']];
	var RANGES = [['5', '最近 5 分鐘'], ['15', '15 分鐘'], ['60', '60 分鐘'], ['0', '全部']];
	var SHOW = 200, MOST = 5000;	/* 畫面上顯示幾筆；複製、下載一次最多幾筆 */
	var OLD = '讀不到（黑潮 DNS 沒有執行，或版本比 3.6.8 舊）';
	var marks = [], last = null, quick = '0', openMark = null, version = '';

	function val(id) { var e = U.$(id); return e ? String(e.value || '').trim() : ''; }
	function p2(n) { return (n < 10 ? '0' : '') + n; }
	function toInput(ms) { return K.time(ms, 'sec').replace(' ', 'T'); }
	function fromInput(v) { var t = v ? new Date(v).getTime() : NaN; return isNaN(t) ? '' : t; }
	function stamp() { var d = new Date(); return d.getFullYear() + p2(d.getMonth() + 1) + p2(d.getDate()) + '-' + p2(d.getHours()) + p2(d.getMinutes()); }
	function when(ms) { return K.time(ms, 'date') === K.time(Date.now(), 'date') ? K.time(ms, 'timesec') : K.time(ms, 'sec'); }
	function markOf(id) { return marks.filter(function (m) { return String(m.id) === String(id); })[0] || null; }
	function markName(m) { return K.time(m.at, 'sec') + (m.note ? '「' + m.note + '」' : ''); }

	/* 給 AI 的文字：格式用黑潮附的 ui-core.js（設定頁、LuCI、除錯頁同一份），這裡只準備條件 */
	function output(d, opt, download, name) {
		var c = window.KuroshioUiCore;
		if (!d) { U.toast(OLD, 'bad'); return; }
		if (!c || typeof c.qlogText !== 'function') { U.toast('黑潮 DNS 的版本太舊，沒有這個功能（3.6.8 起）', 'bad'); return; }
		opt.version = version || '-';
		opt.now = Date.now();
		opt.tz = -new Date().getTimezoneOffset();
		var text = c.qlogText(d, opt);
		if (download) K.download(text, name + '-' + stamp() + '.txt'); else return K.copyText(text);
	}
	var MARK_TITLE = '黑潮 DNS 查詢紀錄：「出問題了」標記（給 AI 除錯用）';

	/* ---------- 查詢紀錄 ---------- */
	function query(limit) {
		var id = val('kr-q-mark'), m = markOf(id), q = { limit: limit };
		var since = quick !== '' && quick !== '0' ? Date.now() - quick * 60000 : fromInput(val('kr-q-since')), until = fromInput(val('kr-q-until'));
		if (id) q.id = id;
		q.name = val('kr-q-name'); q.client = val('kr-q-client'); q.result = val('kr-q-result');
		q.since = since; q.until = until;
		return { path: id ? '/api/querylog/mark' : '/api/querylog', q: q, opt: {
			since: since || (m ? m.from : undefined), until: until || (m ? m.to : undefined), name: q.name, client: q.client, result: q.result,
			mark: m ? { at: m.at, note: m.note } : null, title: m ? MARK_TITLE : undefined } };
	}
	function stateHtml(d) {
		var n = K.fmtNum;
		if (!d.enabled) return K.badge('沒有開啟', 'off') + ' 「出問題了」標記也只收得到之後的紀錄。';
		var t = d.permanent ? K.badge('一律保留 ' + (d.keepMinutes || '-') + ' 分鐘', 'ok') : K.badge('暫時開啟到 ' + K.time(d.until, 'time'), 'info');
		var more = [];
		if (d.oldest) more.push('可以回看到 ' + when(d.oldest));
		more.push('目前 ' + n(d.size || 0) + ' 筆，上限 ' + n(d.capacity || 0) + ' 筆');
		return t + ' ' + esc(more.join('，')) + (d.shrunk ? '<br>' + K.badge('記憶體不足', 'warn') + ' 暫時從 ' + n(d.configuredCapacity) + ' 筆縮小，有空間會自己恢復。' : '');
	}
	function row(e) {
		var ans = [].concat(e.answers || []), more = (e.answerCount || 0) - ans.length, t = ans.join('、');
		if (more > 0) t += ' +' + more;
		if (e.original) t += '（原 ' + e.original + '）';
		if (e.cname) t += (t ? '，' : '') + '經 CNAME';
		/* 3.6.9：CDN 換節點的依據（「CDN 換過，已驗證」），文字由黑潮的 ui-core.js 提供；核心還沒載入時先不寫 */
		var c = window.KuroshioUiCore;
		if (e.cdnCheck && c && c.qlogCheck) t += '〔' + c.qlogCheck(e.cdnCheck) + '〕';
		var res = (QRESULT[e.result] || e.result || '') + (e.rcode ? '（' + (RCODE[e.rcode] || 'rcode ' + e.rcode) + '）' : '');
		return [when(e.count > 1 && e.last ? e.last : e.at), e.count > 1 ? '×' + K.fmtNum(e.count) : '1', esc((e.client || '') + (e.device ? '（' + e.device + '）' : '')),
			'<span class="kr-break">' + esc(e.name || '') + '</span>', esc(QTYPE[e.type] || String(e.type)),
			e.result === 'blocked' ? K.badge(res, 'warn') : e.rcode ? K.badge(res, 'bad') : esc(res), esc(e.ms != null ? e.ms + ' ms' : '-'),
			'<span class="kr-break">' + esc(t || '-') + '</span>', '<span class="kr-break">' + esc(e.source || '') + '</span>'];
	}
	function loadQ() {
		var x = query(SHOW);
		return K.view(x.path, x.q).then(function (d) {
			var st = U.$('kr-q-state'), out = U.$('kr-qlog'), cnt = U.$('kr-q-count');
			if (!st || !out) return;
			last = d ? { d: d, opt: x.opt } : null;
			if (!d) { st.textContent = OLD; out.innerHTML = cnt.textContent = ''; return; }
			if (!x.q.id) {
				st.innerHTML = stateHtml(d);
				if (U.$('kr-q-temp')) U.$('kr-q-temp').hidden = !!d.permanent;
				if (U.$('kr-q-off')) U.$('kr-q-off').hidden = !!d.permanent || !d.enabled;
			}
			var n = (d.entries || []).length;
			cnt.textContent = n ? '顯示最新 ' + K.fmtNum(n) + ' 筆' + (d.total > n ? '（符合的有 ' + K.fmtNum(d.total) + ' 筆）' : '') : '';
			out.innerHTML = K.table(['時間', '次數', '來源', '網域', '類型', '結果', '延遲', '答案', '答案來源'], (d.entries || []).map(row),
				d.enabled || x.q.id ? '沒有符合的紀錄' : '還沒有紀錄：先按「暫時開啟 60 分鐘」', [1, 6]);
		});
	}
	function grab(download) {
		var x = query(MOST);
		return K.view(x.path, x.q).then(function (d) { return output(d, x.opt, download, 'kuroshio-querylog'); });
	}
	function setRange(v) {
		quick = v;
		Array.prototype.forEach.call(document.querySelectorAll('#kr-q-range button'), function (b) { b.setAttribute('aria-pressed', String(b.getAttribute('data-arg') === v)); });
	}

	/* ---------- 「出問題了」標記 ---------- */
	function num(id, v, min, max, label, unit) {
		return '<label class="kr-inline-check">' + esc(label) + ' <input type="number" id="' + id + '" min="' + min + '" max="' + max + '" value="' + esc(v) + '" style="width:5.5em;margin:0"> ' + esc(unit) + '</label>';
	}
	function markCard(m) {
		var f = '', i = 'kr-m-' + m.id;
		if (m.active) f += ' ' + K.badge('收集中', 'info');
		if (m.cutByCap) f += ' ' + K.badge('筆數上限捨棄了兩端', 'warn');
		if (m.cutByMemory) f += ' ' + K.badge('因記憶體不足縮短', 'warn');
		return '<div class="kr-peer" data-mark="' + esc(m.id) + '"><div class="tw-inline"><b class="kr-break">' + esc(markName(m)) + '</b>' + f + '</div>' +
			'<p class="tw-small tw-muted" style="margin:6px 0 10px">實際涵蓋 ' + when(m.from) + '～' + when(m.to) + '，' + K.fmtNum(m.size) + ' 筆；' + K.time(m.expires) + ' 自動刪除</p>' +
			'<div class="tw-actions">' + K.btn('複製（給 AI）', 'markCopy', { arg: m.id, primary: true }) + K.btn('看紀錄', 'markView', { arg: m.id }) + K.btn('下載 .txt', 'markSave', { arg: m.id }) + K.btn('刪除', 'markDel', { arg: m.id, danger: true }) + '</div>' +
			'<details style="margin-top:8px"' + (openMark === String(m.id) ? ' open' : '') + '><summary class="tw-small">改範圍、保留時間或附註</summary><div class="tw-actions" style="margin-top:8px">' +
			num(i + '-before', m.before, 0, 120, '前', '分鐘') + num(i + '-after', m.after, 0, 120, '後', '分鐘') +
			num(i + '-keep', Math.max(1, Math.round((m.expires - m.at) / 3600000)), 1, 168, '保留', '小時') +
			'<input type="text" id="' + esc(i) + '-note" maxlength="100" value="' + esc(m.note || '') + '" aria-label="附註" placeholder="附註" style="margin:0;max-width:18em">' +
			K.btn('儲存', 'markUpdate', { arg: m.id }) + '</div></details></div>';
	}
	function loadMarks() {
		return K.view('/api/querylog/marks').then(function (d) {
			var box = U.$('kr-marks'), sel = U.$('kr-q-mark');
			if (!box || !sel) return;
			var cur = sel.value;
			marks = (d && d.marks) || [];
			box.innerHTML = !d ? '<p class="tw-muted">' + OLD + '</p>' : marks.length ? marks.map(markCard).join('') :
				'<p class="tw-small tw-muted">目前沒有標記（最多 ' + (d.max || 0) + ' 個，每個最多 ' + K.fmtNum(d.recordsMax || 0) + ' 筆）。</p>';
			sel.innerHTML = '<option value="">目前的紀錄</option>' + marks.map(function (m) { return '<option value="' + esc(m.id) + '">標記：' + esc(markName(m)) + '</option>'; }).join('');
			sel.value = markOf(cur) ? cur : '';
			sel.parentNode.hidden = !marks.length;
		});
	}
	function markText(id, download) {
		var m = markOf(id);
		if (!m) return;
		return K.view('/api/querylog/mark', { id: m.id, limit: MOST }).then(function (d) {
			return output(d, { since: m.from, until: m.to, mark: { at: m.at, note: m.note }, title: MARK_TITLE }, download, 'kuroshio-mark');
		});
	}

	/* ---------- 帶金鑰的除錯網址 ---------- */
	function keyNeeds() {
		var on = function (k) { return String(K.nvGet(k)) === '1'; }, a = ' <a href="#settings">到「基本設定」</a>';
		if (!K.nvGet('kuroshio_domain') || !on('kuroshio_doh')) return K.note('還不能用：要先填綁定網域，並打開 DoH。' + a, 'warn');
		if (!on('kuroshio_wan')) return K.note('還沒打開「開放給外面使用」，網址只有在家裡打得開。' + a, 'warn');
		return '';
	}
	function loadKeys() {
		return K.view('/api/debug/keys').then(function (d) {
			var box = U.$('kr-dkeys');
			if (!box) return;
			if (!d) { box.innerHTML = '<p class="tw-muted">' + OLD + '</p>'; return; }
			box.innerHTML = K.table(['名稱', '權限', '建立', '到期', '上次使用', ''], (d.keys || []).map(function (k) {
				return [esc(k.name || '（沒有名稱）'), k.act ? '可以操作' : '唯讀', K.time(k.created), k.expired ? K.badge('已過期', 'warn') : k.expires ? K.time(k.expires) : '無期限',
					k.lastUsed ? K.time(k.lastUsed, 'sec') + (k.lastIp ? '<br><span class="tw-small tw-muted">' + esc(k.lastIp) + '</span>' : '') : '還沒用過',
					K.btn('作廢', 'keyDel', { arg: k.id + '|' + (k.name || k.id), danger: true })];
			}), '還沒有除錯網址');
		});
	}
	/* 網址只會出現這一次：不能點旁邊或按 Esc 就關掉 */
	function showKey(d) {
		var link = String(d.url || d.path || ''), qr = '';
		if (typeof d.qr === 'string' && d.qr.indexOf('<svg') >= 0) {
			try { qr = '<img class="kr-qr" alt="除錯網址 QR 碼" width="200" height="200" src="data:image/svg+xml;base64,' + btoa(unescape(encodeURIComponent(d.qr))) + '">'; } catch (e) { qr = ''; }
		}
		var r = U.dialog({ title: '除錯網址（只會顯示這一次）', sticky: true, cancel: false, ok: '我存好了',
			body: '<p>用手機掃 QR 碼，或複製網址加入書籤。關掉之後就看不到了。</p>' + (qr ? '<p style="text-align:center">' + qr + '</p>' : '') +
				'<p><input type="text" readonly class="kr-mono" id="kr-key-url" aria-label="除錯網址" value="' + esc(link) + '" style="width:100%;box-sizing:border-box"></p>' +
				'<p><button type="button" class="tw-btn tw-btn-sm" id="kr-key-copy">複製網址</button></p>' +
				(d.url ? '' : K.note('找不到這台的網域，或 DoH 沒開：打開之後，在前面接上「https://你的網域:DoH 對外的埠」才能用。', 'warn')) +
				K.note('網址等於鑰匙，不要貼到公開的地方。不用了就作廢。', 'warn') });
		var b = U.$('kr-key-copy'), i = U.$('kr-key-url');
		if (b) b.onclick = function () {
			K.tryCopy(link).then(function (ok) {
				if (!ok) { i.focus(); i.select(); }
				U.toast(ok ? '已複製網址' : '網址已經選取，請按 Ctrl+C（手機長按「複製」）', ok ? 'ok' : 'warn');
			});
		};
		return r;
	}

	function reload() { return Promise.all([loadMarks(), loadKeys()]).then(loadQ); }

	K.page('log', {
		needCore: true,
		render: function () {
			quick = '0'; openMark = null; last = null;
			var inp = function (id, ph, label, w) { return '<input type="search" id="' + id + '" placeholder="' + ph + '" aria-label="' + label + '" style="margin:0;max-width:' + w + '">'; };
			return K.card('出問題了？', '<p class="tw-lead">有 App 打不開、網頁怪怪的，當下按一下。前後各 30 分鐘的查詢紀錄會鎖住 48 小時，之後再慢慢查，或複製給 AI 看。</p>' +
					'<div class="tw-actions"><input type="text" id="kr-mark-note" maxlength="100" placeholder="附一句話（例如：某 App 打不開）" aria-label="附一句話" style="margin:0;flex:1 1 16em;max-width:28em">' +
					K.btn('出問題了', 'markAdd', { primary: true, small: false }) + '</div><div id="kr-marks" style="margin-top:12px"></div>', { id: 'kuroshio-marks' }) +

				K.card('查詢紀錄', '<p class="tw-lead">每一筆查詢的網域、來源、結果與答案。只放在記憶體，重新開機就沒了。要一直記錄，到「<a href="#settings">基本設定</a>」打開「查詢紀錄一律保留」。</p>' +
					'<p class="tw-small" id="kr-q-state" role="status">讀取中…</p>' +
					'<div class="tw-actions"><span id="kr-q-temp">' + K.btn('暫時開啟 60 分鐘', 'qOn', { arg: '60' }) + '</span><span id="kr-q-off" hidden>' + K.btn('取消暫時開啟', 'qOn', { arg: '0' }) + '</span></div>' +
					'<div class="tw-actions" style="margin-top:12px"><span hidden><select id="kr-q-mark" aria-label="看哪一份紀錄" style="margin:0;width:auto;max-width:100%"></select></span>' +
					inp('kr-q-name', '網域（包含這段文字）', '篩選網域', '16em') +
					'<select id="kr-q-result" aria-label="篩選結果" style="margin:0;width:auto">' + RESULTS.map(function (r) { return '<option value="' + r[0] + '">' + r[1] + '</option>'; }).join('') + '</select>' +
					'<div class="tw-seg" id="kr-q-range" role="group" aria-label="時間範圍">' + RANGES.map(function (r) { return '<button type="button" data-kact="qRange" data-arg="' + r[0] + '" aria-pressed="' + (r[0] === '0') + '">' + r[1] + '</button>'; }).join('') + '</div>' +
					K.btn('重新整理', 'qLoad') + '</div>' +
					'<details style="margin-top:8px"><summary class="tw-small">更多條件（來源 IP、指定時間）</summary><div class="tw-actions" style="margin-top:8px">' + inp('kr-q-client', '來源 IP', '篩選來源 IP', '14em') +
					'<label class="kr-inline-check">從 <input type="datetime-local" step="1" id="kr-q-since" style="margin:0"></label><label class="kr-inline-check">到 <input type="datetime-local" step="1" id="kr-q-until" style="margin:0"></label></div></details>' +
					'<div class="tw-actions" style="margin-top:12px">' + K.btn('複製這個區間的全部（給 AI）', 'qCopyAll', { primary: true }) + K.btn('複製目前顯示的', 'qCopy') + K.btn('下載 .txt', 'qSave') +
					'<span class="tw-small tw-muted" id="kr-q-count"></span></div><div id="kr-qlog" class="kr-qlog" style="margin-top:12px"></div>', { id: 'kuroshio-querylog' }) +

				K.card('執行紀錄', '<div class="tw-toolbar"><label class="tw-switch"><input type="checkbox" id="kr-log-follow" checked><span class="tw-track"></span>自動捲到最新</label>' +
					'<span class="tw-small tw-muted">系統日誌裡黑潮 DNS 的部分，每 5 秒更新。</span></div>' + K.pre('讀取中…', 'kr-log')) +

				K.card('在外面用手機查', '<p class="tw-lead">產生一個帶金鑰的網址，手機在外面打開就能看查詢紀錄、按「出問題了」、複製給 AI。最多 10 組。</p>' + keyNeeds() +
					'<div class="tw-actions"><input type="text" id="kr-k-name" maxlength="40" placeholder="名稱（例如：我的手機）" aria-label="名稱" style="margin:0;max-width:16em">' +
					'<select id="kr-k-exp" aria-label="期限" style="margin:0;width:auto">' + [['1', '1 天'], ['7', '7 天'], ['30', '30 天'], ['90', '90 天'], ['0', '無期限'], ['until', '到指定時間']].map(function (o) { return '<option value="' + o[0] + '"' + (o[0] === '7' ? ' selected' : '') + '>' + o[1] + '</option>'; }).join('') + '</select>' +
					'<input type="datetime-local" id="kr-k-until" aria-label="到期時間" style="margin:0" hidden>' +
					'<label class="kr-inline-check"><input type="checkbox" id="kr-k-act" style="margin:0"> 可以操作（清快取、暫時放行網域）</label>' + K.btn('產生網址', 'keyAdd', { primary: true }) + '</div>' +
					'<div id="kr-dkeys" style="margin-top:12px"></div>', { id: 'kuroshio-dkeys' });
		},
		after: function () {
			var on = function (id, ev, fn) { var e = U.$(id); if (e) e.addEventListener(ev, fn); };
			var enter = function (fn) { return function (e) { if (e.key === 'Enter') { e.preventDefault(); fn(); } }; };
			['kr-q-mark', 'kr-q-name', 'kr-q-client', 'kr-q-result'].forEach(function (id) { on(id, 'change', loadQ); });
			['kr-q-name', 'kr-q-client'].forEach(function (id) { on(id, 'keydown', enter(loadQ)); });
			/* 自己指定時間：取消上面的「最近幾分鐘」 */
			['kr-q-since', 'kr-q-until'].forEach(function (id) { on(id, 'change', function () { setRange(''); loadQ(); }); });
			on('kr-mark-note', 'keydown', enter(function () { var b = document.querySelector('[data-kact="markAdd"]'); if (b) b.click(); }));
			on('kr-k-exp', 'change', function () { U.$('kr-k-until').hidden = val('kr-k-exp') !== 'until'; });
			K.api('about').then(function (a) { version = (a && a.version) || ''; });
			reload();
			K.every(function () {
				return K.api('log', null, null, false, '&n=300').then(function (r) {
					var el = U.$('kr-log');
					if (!el) return;
					el.textContent = r && r.ok !== false && (r.lines || []).length ? r.lines.join('\n') : (r && r.error) || '沒有紀錄（服務可能還沒啟動）';
					if (U.$('kr-log-follow') && U.$('kr-log-follow').checked) el.scrollTop = el.scrollHeight;
				});
			}, 5000);
		},
		hooks: { act: {
			qOn: function (m) { return K.action('/api/querylog/enable', { minutes: m }).then(function (r) { if (K.done(r, m === '0' ? '已取消暫時開啟' : '查詢紀錄開啟 ' + m + ' 分鐘')) return loadQ(); }); },
			qLoad: loadQ,
			qRange: function (v) { setRange(v); U.$('kr-q-since').value = U.$('kr-q-until').value = ''; if (v !== '0') U.$('kr-q-mark').value = ''; return loadQ(); },
			qCopy: function () { return output(last && last.d, last ? last.opt : {}, false); },
			qCopyAll: function () { return grab(false); },
			qSave: function () { return grab(true); },
			markAdd: function () {
				return K.action('/api/querylog/mark/add', { note: val('kr-mark-note') }).then(function (r) {
					var x = K.done(r);
					if (!x) return;
					U.$('kr-mark-note').value = '';
					U.toast(x.warning || '已標記：鎖住 ' + K.fmtNum(x.size || 0) + ' 筆，之後 ' + (x.after || 0) + ' 分鐘的也會收進來', x.warning ? 'warn' : 'ok');
					return reload();
				});
			},
			markCopy: function (id) { return markText(id, false); },
			markSave: function (id) { return markText(id, true); },
			markView: function (id) {
				U.$('kr-q-mark').value = id;
				U.$('kr-q-since').value = U.$('kr-q-until').value = '';
				setRange('0');
				return loadQ().then(function () { var c = U.$('kuroshio-querylog'); if (c) c.scrollIntoView({ behavior: 'smooth', block: 'start' }); });
			},
			markUpdate: function (id) {
				var g = function (k) { return val('kr-m-' + id + '-' + k); }, bad = [['before', 0, 120], ['after', 0, 120], ['keep', 1, 168]].some(function (x) { return !/^\d+$/.test(g(x[0])) || +g(x[0]) < x[1] || +g(x[0]) > x[2]; });
				if (bad) { U.toast('前、後要 0～120 分鐘，保留要 1～168 小時', 'warn'); return; }
				openMark = String(id);
				/* 附註清空也要送出去（K.action 會略過空白的參數） */
				return K.action('/api/querylog/mark/update', { id: id, before: g('before'), after: g('after'), keep: g('keep'), note: g('note') || ' ' }).then(function (r) { if (K.done(r, '已更新標記')) return reload(); });
			},
			markDel: function (id) {
				var m = markOf(id);
				return U.dialog({ title: '刪除這個標記？', body: '<p>' + esc(m ? markName(m) : '') + '</p><p>鎖住的紀錄會一起清掉。</p>', ok: '刪除', danger: true }).then(function (y) {
					if (y) return K.action('/api/querylog/mark/delete', { id: id }).then(function (r) { if (K.done(r, '已刪除標記')) return reload(); });
				});
			},
			keyAdd: function () {
				var q = { name: val('kr-k-name'), act: U.$('kr-k-act').checked ? 1 : 0 }, e = val('kr-k-exp');
				if (e === 'until') {
					q.until = fromInput(val('kr-k-until'));
					if (!q.until || q.until <= Date.now()) { U.toast('到期時間要填未來的時間', 'warn'); return; }
				} else if (e !== '0') q.days = e;
				return K.action('/api/debug/keys/add', q).then(function (r) {
					var d = K.done(r);
					if (!d) return;
					U.$('kr-k-name').value = '';
					loadKeys();
					showKey(d);
				});
			},
			keyDel: function (arg) {
				var i = arg.indexOf('|'), id = arg.slice(0, i);
				return U.dialog({ title: '作廢「' + arg.slice(i + 1) + '」？', body: '<p>用這組網址的裝置會立刻打不開。</p>', ok: '作廢', danger: true }).then(function (y) {
					if (y) return K.action('/api/debug/keys/revoke', { id: id }).then(function (r) { if (K.done(r, '已作廢')) return loadKeys(); });
				});
			}
		} }
	});
})(KURO);
