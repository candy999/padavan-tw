/*
 * padavan-tw：黑潮 DNS 的設定類分頁（基本設定、連線來源、廣告過濾、CDN 台灣節點、進階）
 * 欄位名稱、合法值、預設值照黑潮 DNS 的 LuCI（settings.js、access.js、filter.js、cdn.js、advanced.js；3.2.0 起移植，跟到 3.6.7）
 * Padavan 不同的地方（docs/HANDOFF-UI.md 13.2、13.4）：
 * - 網域、DNS 業者與各家的 Token、DDNS、DoT/DoQ/DoH、開放外網、來源模式、日誌等級用 nvram（KuroshioConf），不是 UCI
 * - DNS 接管方式、DNS 埠、管理 API 埠、資料目錄、憑證來源、IP 來源由 kuroshio.sh 決定，不顯示
 * 注意：httpd 會處理 .js 裡的 ej 標記，這個檔案不能出現小於號接百分號或井號
 */
(function (K) {
	'use strict';
	var U = TW, esc = U.esc, FILES = window.KURO_FILES || {};
	var TF = [['0', '關閉'], ['1', '開啟']];

	/* 後台原有的指令機制（只限區網登入），用來看憑證申請的進度（跟舊的黑潮 DNS 頁一樣） */
	function panel(id, html) { var el = U.$(id); if (el) el.innerHTML = html; }

	/* =====================================================================
	 * 基本設定（settings.js）
	 * ===================================================================== */
	var S = { paths: null, ddns: null, status: null, dnr: null };

	/*
	 * DNS 業者（黑潮 3.6.0 起：Cloudflare、DuckDNS、deSEC；3.6.1 加 Dynu；PORTING.md 的 Padavan 一節）。
	 * 業者名稱、註冊步驟、能力不足的說明、名稱檢查都用 ui-core.js 的 dnsProvider／dnsNameHints（LuCI、Windows 設定頁同一份）；
	 * ui-core.js 讀不到（服務沒裝好）時只退回下面的名稱。nvram：kuroshio_dns_provider（DDNS，空白 = cloudflare）、
	 * kuroshio_acme_provider（憑證，空白 = 跟 DDNS 同一家），token 每家分開存（換業者不會蓋掉另一家的）
	 */
	var PROV_NAMES = { cloudflare: ['Cloudflare', 'Cloudflare（自己的網域）'], duckdns: ['DuckDNS', 'DuckDNS（免費 <名稱>.duckdns.org）'],
		dynu: ['Dynu', 'Dynu（免費 <名稱>.freeddns.org 等）'], desec: ['deSEC', 'deSEC（免費 <名稱>.dedyn.io）'] };
	var PROV_IDS = ['cloudflare', 'duckdns', 'dynu', 'desec'];
	var TOKEN_NV = { cloudflare: 'kuroshio_cf_token', duckdns: 'kuroshio_duckdns_token', dynu: 'kuroshio_dynu_secret', desec: 'kuroshio_desec_token' };
	function core(fn) { var c = window.KuroshioUiCore; return c && typeof c[fn] === 'function' ? c : null; }
	function provInfo(id) { var c = core('dnsProvider'); return c ? c.dnsProvider(id) : null; }
	function provOpts() {
		var c = core('dnsProviders');
		return c ? c.dnsProviders().map(function (p) { return [p.id, p.option]; }) : PROV_IDS.map(function (id) { return [id, PROV_NAMES[id][1]]; });
	}
	function provLabel(id) { var i = provInfo(id); return i ? i.label : (PROV_NAMES[id] ? PROV_NAMES[id][0] : id); }
	function ddnsProv() { return K.nvGet('kuroshio_dns_provider') || 'cloudflare'; }
	function acmeProv() { return K.nvGet('kuroshio_acme_provider') || ddnsProv(); }
	function usesProv(id) { return ddnsProv() == id || acmeProv() == id; }
	/* 這家的 token（Dynu 另外要 Client ID）有沒有填：這次輸入的，或之前已經存的（KURO_SET） */
	function tokenOk(id) {
		var set = window.KURO_SET || {}, k = TOKEN_NV[id];
		if (!k) return false;
		return !!(K.nvGet(k) || set[id] == '1') && (id != 'dynu' || !!K.nvGet('kuroshio_dynu_id'));
	}
	function tokenNames(id) { return id == 'dynu' ? 'Dynu Client ID 與 Secret' : (provInfo(id) || {}).tokenLabel || provLabel(id) + ' Token'; }
	function setPh(id) { return (window.KURO_SET || {})[id] == '1' ? '已設定（留空表示不變）' : ''; }
	/* token 只會是可見的 ASCII（貼上時多帶空白、換行很常見） */
	function tokenCheck(v) { return /^[\x21-\x7e]+$/.test(v) || '只能有英文、數字與符號（不能有空白或中文），請確認是不是多貼了空白'; }
	/* DDNS 要更新的名稱（空白 = 綁定網域）與憑證的網域，給 dnsNameHints 檢查 */
	function ddnsNames() {
		var r = [].concat(K.valueOfKey('ddns.record') || []).filter(Boolean);
		return r.length ? r : [K.nvGet('kuroshio_domain')].filter(Boolean);
	}
	function nameHints() {
		var c = core('dnsNameHints'), out = [], dom = K.nvGet('kuroshio_domain');
		if (!c) return out;
		if (K.nvGet('kuroshio_ddns') == '1') out = out.concat(c.dnsNameHints(ddnsProv(), ddnsNames(), 'ddns'));
		if (dom && (acmeProv() != ddnsProv() || K.nvGet('kuroshio_ddns') != '1')) out = out.concat(c.dnsNameHints(acmeProv(), [dom], 'acme'));
		else if (dom) out = out.concat(c.dnsNameHints(acmeProv(), [dom], 'acme').filter(function (h) { return h.block; }));
		var seen = {};
		return out.filter(function (h) { return seen[h.text] ? false : (seen[h.text] = true); });
	}
	/* 選了的業者怎麼申請、要注意什麼（ui-core.js 的文字一律當純文字） */
	function provPanel() {
		var id = ddnsProv(), i = provInfo(id), h = '';
		if (!i) return '<em class="tw-muted">讀不到業者的說明（黑潮 DNS 的資料檔還沒載入）。</em>';
		if (!i.known) return K.note(esc(i.notes.join(' ')), 'bad');
		if (i.steps.length) h += '<ol class="tw-small" style="margin:0 0 6px 1.4em;padding:0">' + i.steps.map(function (t) { return '<li>' + esc(t) + '</li>'; }).join('') + '</ol>';
		if (i.site && /^https:\/\//.test(i.site)) h += '<p class="tw-small">網站：<a href="' + esc(i.site) + '" target="_blank" rel="noopener noreferrer">' + esc(i.siteText || i.site) + '</a></p>';
		if (id == 'desec' && core('desecPausedNote')) h += K.note(esc(window.KuroshioUiCore.desecPausedNote()), 'warn');
		i.notes.forEach(function (t) { h += '<p class="tw-small">' + esc(t) + '</p>'; });
		if (i.limits.length) h += '<p class="tw-small tw-muted">這家沒有的功能：' + i.limits.map(function (l) { return esc(l.text); }).join('；') + '</p>';
		if (acmeProv() != id) h += '<p class="tw-small tw-muted">憑證另外用 ' + esc(provLabel(acmeProv())) + ' 驗證（「憑證驗證用的業者」）。</p>';
		return h;
	}
	/* 路由器內建的 DDNS 也開著：同一個名稱兩邊同時更新會互相蓋掉，對業者也是重複寫入 */
	function fwDdnsPanel() {
		var fw = window.KURO_FW_DDNS || {};
		if (K.nvGet('kuroshio_ddns') != '1' || fw.on != '1') return '';
		var mine = ddnsNames().map(function (n) { return String(n).toLowerCase(); });
		var hosts = [].concat(fw.hosts || []).map(function (h) { return U.unent ? U.unent(h) : h; }).filter(Boolean);
		var same = hosts.filter(function (h) { return mine.indexOf(String(h).toLowerCase()) >= 0; });
		return K.note(same.length
			? '路由器內建的 DDNS 也在更新 ' + esc(same.join('、')) + '：同一個名稱兩邊同時更新會互相蓋掉。請到 <a href="Advanced_DDNS_Content.asp">DDNS</a> 頁關掉，或這裡改回「固定網域」。'
			: '路由器內建的 DDNS 也開著（' + esc(hosts.join('、') || '沒有名稱') + '）。跟黑潮更新不同的名稱沒有關係；同一個名稱請只留一邊（<a href="Advanced_DDNS_Content.asp">DDNS</a> 頁）。', same.length ? 'bad' : 'warn');
	}

	function certPanel() {
		var t = S.paths && S.paths.tls, dom = K.nvGet('kuroshio_domain') || '', info = t && t.info, rows = [], state;
		rows.push(['來源', '自動申請（Let’s Encrypt＋' + esc(provLabel(acmeProv())) + ' DNS 驗證；剩下的天數少於效期的 1/3 就自動續期，90 天的憑證剩 30 天）']);
		if (t) { rows.push(['憑證檔', '<code class="kr-break">' + esc(t.cert || '-') + '</code>']); rows.push(['私鑰檔', '<code class="kr-break">' + esc(t.key || '-') + '</code>']); }
		if (!S.paths) state = K.badge('服務沒有執行，讀不到', 'off');
		else if (t && !t.exists) state = K.badge('還沒有申請到憑證', 'err');
		else if (!info) state = K.badge('還沒有憑證', 'err');
		else if (info.daysLeft < 0) state = K.badge('已經過期', 'err');
		else if (info.daysLeft < 14) state = K.badge('快到期（剩 ' + info.daysLeft + ' 天）', 'warn');
		else state = K.badge('有效（剩 ' + info.daysLeft + ' 天）', 'ok');
		rows.push(['狀態', state]);
		if (info) {
			rows.push(['涵蓋的名稱', esc(info.san || '（沒有 SAN）')]);
			rows.push(['到期', esc(info.validTo || '-')]);
			if (dom) rows.push(['綁定網域', covers(info, dom) ? K.badge('有涵蓋 ' + dom, 'ok') : K.badge('沒有涵蓋 ' + dom + '（用戶端會出現憑證錯誤）', 'err')]);
		}
		return K.kv(rows) + '<div class="tw-actions" style="margin-top:12px">' + K.btn('申請／更新憑證', 'acme', { primary: true }) + K.btn('強制重新申請', 'acme', { arg: 'force' }) + '</div>' +
			'<div class="tw-help">請先「儲存並套用」網域、DNS 業者與它的 token。申請約需 1～3 分鐘（DuckDNS、Dynu、deSEC 要多等驗證記錄生效約 1 分鐘）；同一份憑證也會給路由器後台的 HTTPS 用。</div>' + K.pre('', 'kr-acme-log').replace('class="kr-pre"', 'class="kr-pre" hidden');
	}
	function covers(info, domain) {
		var d = String(domain || '').replace(/\.$/, '').toLowerCase();
		return String((info && info.san) || '').split(', ').some(function (n) {
			if (n.slice(0, 4) !== 'DNS:') return false;
			n = n.slice(4).toLowerCase();
			if (n === d) return true;
			var i = d.indexOf('.');
			return n.slice(0, 2) === '*.' && i > 0 && d.slice(i + 1) === n.slice(2);
		});
	}
	var DDNS_ACTION = { created: '已新增', updated: '已更新', unchanged: '沒有變', deleted: '已移除', kept: '暫時保留', skip: '略過', error: '失敗' };
	function ddnsPanel() {
		var st = S.ddns;
		if (!st) return '<em class="tw-muted">服務沒有執行，無法讀取。</em>';
		if (st.enabled === false) return '<em class="tw-muted">DDNS 沒有啟用（固定網域）：不會更新 DNS 記錄。</em>';
		var bad = function (x) { return K.badge(DDNS_ACTION[x.action] || '失敗', x.action === 'skip' ? 'warn' : 'err') + '<div class="tw-small" style="color:var(--bad)">' + esc(x.error || '') + '</div>'; };
		/* 3.6.0：業者、因為業者能力不足而略過的功能、業者限制請求頻率（ui-core.js 的 ddnsView；文字當純文字） */
		var c = core('ddnsView'), v = c ? c.ddnsView(st) : null, extra = '';
		if (v && v.provider) extra += '<p class="tw-small">DNS 業者：<b>' + esc(v.provider) + '</b>' + (st.provider && st.provider != ddnsProv() ? '（還沒套用新的業者）' : '') + '</p>';
		if (v && v.throttled) extra += K.note(esc(v.throttled), 'warn');
		if (v) v.skipped.forEach(function (x) { extra += '<p class="tw-small tw-muted">略過' + esc(x.label) + '：' + esc(x.note) + '</p>'; });
		return (st.error ? K.note('上次更新有錯誤：' + esc(st.error), 'warn') : '') + extra + '<p class="tw-small">上次檢查：' + K.time(st.lastRun) + '</p>' +
			K.table(['出口（網卡）', '類型', '偵測到的 IP', '狀態'], [].concat(st.sources || []).map(function (x) {
				return [esc(x.interface || '自動（預設路由）'), 'IPv' + esc(x.family), esc(x.ip || '-'), x.ok ? K.badge('正常', 'ok') : bad(x)];
			}), '還沒有偵測結果') +
			K.table(['名稱', '類型', '內容', '結果'], [].concat(st.records || []).map(function (x) {
				return [esc(x.name), esc(x.type), esc(x.content || x.ip || '-'), x.ok ? K.badge(DDNS_ACTION[x.action] || x.action || '-', x.action === 'kept' ? 'warn' : 'ok') : bad(x)];
			}), '還沒有更新過');
	}
	function dnrPanel() {
		if (K.valueOfKey('main.dnr') === '0') return '<em class="tw-muted">已關閉：不發布。</em>';
		var d = S.dnr;
		if (!d || d.error && d.ok === false && !d.reason) return '<em class="tw-muted">讀不到 DNR 的判斷結果' + (d && d.error ? '：' + esc(d.error) : '') + '</em>';
		if (d.ok) {
			var P = { h2: 'DoH', h3: 'DoH3', dot: 'DoT', doq: 'DoQ' };
			return K.badge('發布中（DHCPv4 選項 162）', 'ok') + '<p class="tw-small">網域（ADN）：' + esc(d.adn || '-') + '</p>' +
				K.table(['優先順序', '協定', '埠號', '位址', '路徑'], [].concat(d.protocols || []).map(function (x) {
					return [esc(x.priority), esc([].concat(x.alpn || []).map(function (a) { return P[a] || a; }).join(' + ')), esc(x.port), esc([].concat(x.addrs || []).join('、') || '-'), esc(x.dohpath || '-')];
				}), '沒有協定');
		}
		return K.badge('目前沒有發布', 'off') + ' <span id="kuroshio-dnr-reason">' + esc(d.reason || '原因不明') + '</span>';
	}
	function pathsPanel() {
		var p = S.paths;
		if (!p) return '<em class="tw-muted">服務沒有執行，無法讀取。啟用並套用後再回來看。</em>';
		var t = p.tls || {}, code = function (x) { return x ? '<code class="kr-break">' + esc(x) + '</code>' : '<em class="tw-muted">（沒有）</em>'; };
		return K.table(['項目', '位置', '用途'], [
			['設定檔', code('/etc/storage/kuroshio/kuroshio.uci'), '使用者設定（這些頁面修改的就是它）；啟動時複製到 ' + esc(p.configFile || '/tmp/kuroshio') + ' 再加上 nvram 的值'],
			['設定資料夾', code(p.configDir), '憑證、自訂規則、評測名單'],
			['憑證檔', code(t.cert), 'acme.sh 申請的憑證（含中繼憑證，PEM），續期時會更新'],
			['私鑰檔', code(t.key), '憑證的私鑰（PEM）' + (t.key ? ' ' + K.badge('含密鑰，請勿外流', 'warn') : '')],
			['學習資料', code(p.stateDir), '評測結果、節點池、CDN 網域庫、統計'],
			['執行期暫存', code(p.runtimeDir), '放在記憶體，重新開機就清掉'],
			['程式附帶的資料', code(p.shareDir), '內建名單，更新韌體時更新'],
			['自訂規則', code(p.customRules), '自己加的過濾規則'],
			['評測報表', code(p.benchmarkDir), '每日 DNS 評測的報表'],
			['社群金鑰', code(p.communityKeyDir), '好友社群的身分金鑰 ' + K.badge('含密鑰', 'warn')]
		]);
	}
	/* 積極劫持（rc 的 firewall_ex.c、services_ex.c、tw_nat66.c）：已套用時顯示實際的導向位址 */
	function hijackPanel() {
		var n = window.KURO_NET || {}, applied = (window.KURO_NV || {}).kuroshio_takeover == 'hijack' && (window.KURO_NV || {}).kuroshio_enable == '1';
		var rows = [['IPv4', '53 埠 → ' + esc(n.lan_ip || '區網 IP') + '（DHCP 只發這個位址）']];
		if (!n.ip6) rows.push(['IPv6', '<span class="tw-muted">路由器的 IPv6 沒有開，不處理</span>']);
		else rows.push(['IPv6', '53 埠 → ' + (n.ula ? esc(n.ula) : (applied ? '<span class="tw-muted">ULA 建立中（約 10 秒）</span>' : 'ULA（套用後建立）')) + '（RA／DHCPv6 只發這個位址）']);
		var h = K.kv(rows);
		if (!applied) h += '<p class="tw-small tw-muted">還沒套用。</p>';
		if (n.dhcp_dns) h += K.note('DHCP 頁有自訂 DNS（' + esc(n.dhcp_dns) + '）：積極劫持期間不發，改發路由器。', 'warn');
		return h;
	}
	function encWarn() {
		var enc = ['kuroshio_dot', 'kuroshio_doq', 'kuroshio_doh'].some(function (k) { return K.nvGet(k) == '1'; }), dom = K.nvGet('kuroshio_domain');
		var ddns = K.nvGet('kuroshio_ddns') == '1';
		var w = [];
		if (enc && !dom) w.push('加密 DNS（DoT／DoQ／DoH）需要網域與憑證，請先填網域。');
		if (ddns && !dom && !ddnsNames().length) w.push('DDNS 需要網域（或在下面的「要更新的記錄」填名稱）。');
		if (ddns && !tokenOk(ddnsProv())) w.push('DDNS 需要 ' + tokenNames(ddnsProv()) + '。');
		if (dom && acmeProv() != ddnsProv() && !tokenOk(acmeProv())) w.push('申請憑證需要 ' + tokenNames(acmeProv()) + '。');
		var hints = nameHints(), bad = hints.filter(function (h) { return h.block; }), soft = hints.filter(function (h) { return !h.block; });
		return (bad.length ? K.note(esc(bad.map(function (h) { return h.text; }).join('；')), 'bad') : '') +
			(w.length || soft.length ? K.note(esc(w.concat(soft.map(function (h) { return h.text; })).join(' ')), 'warn') : '');
	}

	/* 裝置清單（黑潮 3.7.0；照 LuCI settings.js）。標籤沿用 AdGuard Home 的名稱 */
	var CLIENT_TAGS = 'device_audio device_camera device_gameconsole device_laptop device_nas device_pc device_phone device_printer device_tablet device_tv device_other os_android os_ios os_linux os_macos os_windows os_other user_admin user_regular user_child';
	function clientId(v) { return /^([0-9A-Fa-f]{2}([:-])[0-9A-Fa-f]{2}(\2[0-9A-Fa-f]{2}){4})$/.test(v) || K.CHECK.cidr(v) === true || '「' + v + '」不是 IP、網段或 MAC'; }
	function clientsPanel() {
		var c = core('clientsView'), v = c && S.status ? c.clientsView(S.status.clients) : null;
		if (!S.status) return '<em class="tw-muted">服務沒有執行，無法讀取。</em>';
		if (!v) return '<em class="tw-muted">這版黑潮 DNS 還沒有這個功能（3.7.0 起）。</em>';
		return '<p>' + esc(v.text) + '</p>' + (v.mac ? '<p class="tw-small tw-muted">' + esc(v.mac) + '</p>' : '') +
			v.problems.map(function (p) { return K.note('裝置清單：' + esc(p), 'warn'); }).join('');
	}
	function clientsCard() {
		return K.card('裝置', '<p class="tw-lead">幫家裡的裝置取名字、貼標籤（最多 256 台）。查詢紀錄會顯示名稱，自訂規則可以用 $client（名稱、IP、網段）與 $ctag（標籤）只套用在某幾台。</p>' + K.grid({
			type: 'client', anon: true, addLabel: '新增裝置', empty: '還沒有裝置',
			title: function (s) { return K.uci.get(s.id, 'name'); },
			summary: function (s) { return '<span class="tw-small tw-muted kr-ellip">' + esc(K.uci.list(s.id, 'id').concat(K.uci.list(s.id, 'tag')).join(' · ')) + '</span>'; },
			cols: [
				{ k: 'name', t: 'text', l: '名稱', ph: '客廳電視', rmempty: false, v: function (v) { return v.length <= 64 || '名稱最多 64 個字'; } },
				{ k: 'id', t: 'list', l: 'IP／網段／MAC', v: clientId, ph: '192.168.2.50', d: '一台最多 64 個。手機的「私人 Wi-Fi 位址」會換 MAC，IPv6 位址也會換，建議在「裝置」頁把 IP 固定下來。' },
				{ k: 'tag', t: 'list', l: '標籤', ph: 'device_tv', v: function (v) { return /^[a-z0-9_]+$/.test(v) || '標籤只能用小寫英文、數字與底線'; }, d: '可以自己取（小寫英文、數字、底線），也可以用 AdGuard Home 的：' + CLIENT_TAGS.split(' ').join('、') + '。' }
			],
			extraActions: K.btn('從查詢過的來源加入', 'pickClient', { id: 'kuroshio-client-pick' })
		}), { id: 'kuroshio-client-list' });
	}
	/* 存檔前檢查：每台要有名稱與至少一個位址、名稱不重複、最多 256 台 */
	function clientsBad() {
		var seen = {}, list = K.uci.sections('client'), bad = '';
		if (list.length > 256) return '裝置最多 256 台';
		list.forEach(function (s, i) {
			var n = (K.uci.get(s.id, 'name') || '').trim(), ids = K.uci.list(s.id, 'id');
			if (bad) return;
			if (!n) bad = '第 ' + (i + 1) + ' 台裝置沒有名稱';
			else if (seen['$' + n]) bad = '裝置名稱「' + n + '」重複了';
			else if (!ids.length) bad = '裝置「' + n + '」沒有填 IP、網段或 MAC';
			else if (ids.length > 64) bad = '裝置「' + n + '」的位址超過 64 個';
			seen['$' + n] = 1;
		});
		return bad;
	}
	/* 從今天查詢過的來源挑一台（GET /api/clients 的 recent[]）；host 是裝置自己報的名稱，一律跳脫 */
	function pickClient() {
		return K.view('/api/clients').then(function (d) {
			var c = core('clientsView'), v = c && d ? c.clientsView(d) : null, rec = [].concat((d && d.recent) || []);
			var p = U.dialog({ title: '從查詢過的來源加入', ok: '關閉', cancel: false, body: (v && v.text ? '<p>' + esc(v.text) + '</p>' : '') +
				K.table(['IP', 'MAC', '名稱', '查詢', ''], rec.map(function (x, i) {
					return [esc(x.ip), esc(x.mac || '-'), esc(x.name || x.host || '-'), esc(K.fmtNum(x.count)), x.name ? K.badge('已在清單', 'ok') : '<button type="button" class="tw-btn tw-btn-sm" data-pick="' + i + '">加入</button>'];
				}), d ? '今天還沒有其他裝置來查詢' : '服務沒有執行，無法讀取。', [3]) });
			[].forEach.call(document.querySelectorAll('[data-pick]'), function (b) {
				b.addEventListener('click', function () {
					var x = rec[+b.getAttribute('data-pick')], base = String(x.host || '裝置 ' + String(x.ip).replace(/^.*[.:]/, '')).slice(0, 56), name = base;
					for (var n = 2; K.uci.sections('client').some(function (s) { return K.uci.get(s.id, 'name') === name; }); n++) name = base + ' ' + n;
					var sec = K.uci.add('client');
					K.uci.set(sec.id, 'name', name);
					K.uci.setList(sec.id, 'id', x.mac ? [x.ip, x.mac] : [x.ip]);
					K.redrawGrid('client');
					b.outerHTML = K.badge('已加入，還沒儲存', 'ok');
				});
			});
			return p;
		});
	}

	K.page('settings', {
		needDefaults: true,
		needCore: true,
		render: function () {
			var h = '';
			h += K.card('服務', K.fields([
				{ k: 'nv:kuroshio_enable', t: 'flag', l: '啟用黑潮 DNS', def: '0', d: '開啟後由路由器的 DNS（dnsmasq）轉給黑潮 DNS；黑潮 DNS 沒有回應時會自動暫時改用業者 DNS，不會斷網。' },
				{ k: 'main.ddr', t: 'flag', l: '自動發現（DDR）', def: '0', d: '區網裝置（Windows 11、iPhone、Mac）會自動改用 DoH / DoT / DoQ 加密連線，不用手動設定。需要設定網域並開啟至少一種加密協定。' },
				{ k: 'main.dnr', t: 'flag', l: '用 DHCP 通知加密 DNS（DNR）', def: '1', d: 'RFC 9463：在 DHCP 裡告訴區網裝置這台路由器有加密 DNS，裝置不用先查詢就能改用加密連線。要有綁定網域、涵蓋網域的有效憑證才會發布；條件不符就不發。' },
				{ k: '_dnr', t: 'html', l: 'DNR 目前狀態', html: function () { return '<div id="kr-dnr">' + dnrPanel() + '</div>'; } },
				{ k: 'nv:kuroshio_takeover', t: 'select', l: 'DNS 接管方式', def: '', opts: [['', 'dnsmasq 上游（建議）'], ['hijack', '積極劫持（IPv4＋IPv6）']],
					d: 'dnsmasq 上游：裝置照 DHCP 拿到的路由器問 DNS，自己設定別的 DNS（例如 8.8.8.8）的裝置不經過黑潮。<br>積極劫持：區網裝置送往<b>任何</b> DNS 的 53 埠查詢都轉回路由器（IPv4 → 區網 IP，IPv6 → 路由器的 ULA 位址 fd…::1，沒有就自動建立），DHCP 與 IPv6 RA 也只發路由器當 DNS（DHCP 頁自訂的 DNS 這時不發）。改回 dnsmasq 上游後，ULA 位址留到重新開機（裝置記住的 IPv6 DNS 照樣查得到）。DoH／DoT 這類加密 DNS 擋不到。黑潮沒有回應時照樣暫時改用業者 DNS，不會斷網。' },
				{ k: '_hijack', t: 'html', l: '積極劫持目前狀態', dep: { 'nv:kuroshio_takeover': 'hijack' }, html: function () { return '<div id="kr-hijack">' + hijackPanel() + '</div>'; } },
				/* 3.7.0：dnsmasq 在前面，黑潮只看得到 127.0.0.1；附不附、附不了的原因由 kuroshio.sh 決定（KUROSHIO_CLIENT_INFO） */
				{ k: 'main.client_info', t: 'flag', l: 'dnsmasq 附上裝置資訊', def: '1', d: '路由器的 dnsmasq 在黑潮前面，不附上的話黑潮分不出是哪一台裝置在查。打開後查詢紀錄、裝置清單、只套用在某幾台的規則才有用。裝置的 IP 與 MAC 只給這台路由器上的黑潮，不會送給外面的 DNS；dnsmasq 另外設了別的 DNS 伺服器，或暫時改用業者 DNS 時，會自動不附。' },
				{ k: '_clients', t: 'html', l: '目前看不看得到個別裝置', html: function () { return '<div id="kr-clients">' + clientsPanel() + '</div>'; } },
				{ k: 'nv:kuroshio_log', t: 'select', l: '日誌等級', def: 'warn', opts: [['warn', '只記警告與錯誤（建議）'], ['info', '一般'], ['debug', '除錯（很多）']] },
				/* 3.5.0 起查詢紀錄只在記憶體（不寫系統日誌、不進備份），在「日誌」頁看 */
				{ k: 'main.query_log', t: 'flag', l: '查詢紀錄一律保留', def: '0', d: '一直記錄每一筆查詢，出問題時可以回頭查。只放在記憶體（不寫進 Flash、不進備份），重新開機就沒了；記憶體不足時會自動縮短。沒打開時，可以在「日誌」頁暫時開啟（最長 60 分鐘）。' },
				{ k: 'main.query_log_minutes', t: 'text', l: '查詢紀錄保留幾分鐘', v: K.range(1, 1440), ph: '120', dep: { 'main.query_log': '1' }, d: '1～1440 分鐘。實際能看多久還要看查詢量與記憶體，「日誌」頁會顯示可以回看到幾點。' },
				{ k: 'main.allow_from', t: 'list', l: '允許查詢的來源', v: 'cidr', ph: '192.168.0.0/16', pro: 1, d: '區網 DNS 只回答這些網段（空白用預設的私有網段）。' }
			]) + '<p class="tw-small tw-muted">兩種接管方式都由 dnsmasq 照常處理 DHCP 與區網主機名稱，再轉給黑潮 DNS；埠號與資料目錄由韌體決定。</p>');

			h += K.card('記憶體與儲存', '<p class="tw-lead">記憶體有空就多用（快取、CDN 資料庫、過濾清單），系統可用記憶體低於保留量就依序讓出來，DNS 轉送永遠不停；同時連線數依 CPU 核心數自動決定。</p>' + (K.isPro() ? K.fields([
				{ k: 'system.persist_max_age_hours', t: 'text', l: '最久未存（小時）', v: K.range(1, 24), ph: '24', d: '學到的資料至少每隔這麼久一定存一次（最多 24 小時）。越小，斷電時遺失越少，但 Flash 寫入越多。' },
				{ k: 'system.storage_reserve_mb', t: 'text', l: '儲存保留空間（MB）', v: 'uint', ph: '0', d: 'Flash 至少留這麼多給系統。空間在保留量以上時，可重建的資料大方留著；低於保留量就依序刪日誌 → 清單副本 → 可重建的資料，核心資料絕不自動刪除。0 = 自動（max(1 MB, 10%)）。' },
				{ k: 'system.storage_reserve_percent', t: 'text', l: '儲存保留空間（%）', v: K.range(0, 90), ph: '0', d: '檔案系統大小的百分比（最多 90）；跟 MB 都填取大的。' },
				{ k: 'system.memory_governor', t: 'flag', l: '記憶體控制', def: '1', d: '系統可用記憶體低於保留量時依序讓出：診斷緩衝 → DNS 快取 → CDN 冷資料移到 Flash → 優先順序最低的過濾清單 → 只轉送 → 最後才暫停保護清單。寬裕後依相反順序恢復。' },
				{ k: 'system.memory_reserve_mb', t: 'text', l: '記憶體保留量（MB）', v: 'uint', ph: '0', dep: { 'system.memory_governor': '1' }, d: '0 = 自動：max(16 MB, 實體記憶體 5%, min_free_kbytes × 3)。' },
				{ k: 'system.memory_reserve_percent', t: 'text', l: '記憶體保留量（%）', v: K.range(0, 90), ph: '0', dep: { 'system.memory_governor': '1' }, d: '實體記憶體的百分比；跟 MB 都填取大的。' },
				{ k: 'system.oom_score_adj', t: 'text', l: 'OOM 分數調整', v: K.range(-1000, 1000), ph: '-500', d: '記憶體用完時核心挑誰停掉：負數 = 不優先挑本程式（DNS 停了等於斷網）。-1000 = 完全豁免（不建議）。' }
			]) : '<p class="tw-small tw-muted">調整方式：自動（依系統可用記憶體與 CPU 核心數）。切換到「專業」可以調整保留量。</p>'));

			h += K.card('網域與憑證', '<p class="tw-lead">DoH / DoT / DoQ、DDNS、社群共用同一個網域：可以用自己的網域（交給 Cloudflare 代管），或免費的 DuckDNS、Dynu、deSEC 名稱。只在家裡用過濾功能的話可以不填。</p>' + K.fields([
				{ k: 'nv:kuroshio_domain', t: 'text', l: '綁定網域', v: 'domain', ph: 'dns.example.com', d: '固定網域或 DDNS 名稱（例如 <名稱>.duckdns.org）。WireGuard 的連線位址也會用它。' },
				{ k: 'nv:kuroshio_dns_provider', t: 'select', l: 'DNS 業者', def: 'cloudflare', opts: provOpts(), d: 'DDNS 與申請憑證都透過這家業者改網域的 DNS 記錄。每家的 token 分開存，換業者不會清掉另一家的。' },
				{ k: '_prov', t: 'html', l: '怎麼申請', html: function () { return '<div id="kr-provinfo">' + provPanel() + '</div>'; } },
				{ k: 'nv:kuroshio_cf_token', t: 'pass', l: 'Cloudflare API Token', ph: setPh('cloudflare'), v: tokenCheck, dep: function () { return usesProv('cloudflare'); }, d: '到 Cloudflare 後台「我的設定檔 → API 權杖」建立，權限：區域 → DNS → 編輯、區域 → 區域 → 讀取。DDNS 與申請憑證共用。' },
				{ k: 'nv:kuroshio_duckdns_token', t: 'pass', l: 'DuckDNS Token', ph: setPh('duckdns'), v: tokenCheck, dep: function () { return usesProv('duckdns'); }, d: 'duckdns.org 登入後，頁面上方的 token。' },
				{ k: 'nv:kuroshio_dynu_id', t: 'text', l: 'Dynu Client ID', v: tokenCheck, dep: function () { return usesProv('dynu'); }, d: 'Dynu 控制台「API Credentials」的 OAuth2 Client ID（不是密碼，會照常顯示）。' },
				{ k: 'nv:kuroshio_dynu_secret', t: 'pass', l: 'Dynu Secret', ph: setPh('dynu'), v: tokenCheck, dep: function () { return usesProv('dynu'); }, d: '同一頁的 OAuth2 Secret。' },
				{ k: 'nv:kuroshio_desec_token', t: 'pass', l: 'deSEC Token', ph: setPh('desec'), v: tokenCheck, dep: function () { return usesProv('desec'); }, d: 'desec.io 登入後在「Token Management」建立。' },
				{ k: 'nv:kuroshio_acme_provider', t: 'select', l: '憑證驗證用的業者', def: '', pro: 1, opts: [['', '跟 DDNS 同一家']].concat(provOpts()), d: '通常不用改。例如 DDNS 用 DuckDNS、憑證要涵蓋 Cloudflare 上的另一個網域時才分開選。' },
				{ k: 'nv:kuroshio_acme_email', t: 'text', l: '憑證通知信箱（選填）', v: 'email', d: '憑證到期通知用，可留空。' },
				{ k: '_cert', t: 'html', l: '目前憑證', html: function () { return '<div id="kr-cert">' + certPanel() + '</div>'; } }
			]) + '<div id="kr-encwarn">' + encWarn() + '</div>');

			h += K.card('加密 DNS', '<p class="tw-lead">要有網域與憑證。Android「私人 DNS」用 DoT；瀏覽器、iPhone 描述檔用 DoH；AdGuard 系列 App 支援 DoQ。記憶體 200 MB 以下的路由器不會開 QUIC（DoQ、DoH3）。</p>' + K.fields([
				{ k: 'nv:kuroshio_dot', t: 'flag', l: 'DoT（853 埠）', def: '0' },
				{ k: 'nv:kuroshio_doq', t: 'flag', l: 'DoQ（853 埠 UDP）', def: '0' },
				{ k: 'nv:kuroshio_doh', t: 'flag', l: 'DoH／DoH3', def: '0', d: '網址是 https://網域/dns-query。DoH3（HTTP/3）跟著 DoH 一起開。' },
				{ k: 'nv:kuroshio_doh_port', t: 'text', l: 'DoH 在路由器上的埠', v: 'port', ph: '8443', dep: { 'nv:kuroshio_doh': '1' }, d: '後台通常已經佔用 443，所以預設聽 8443，再由防火牆把外網的埠轉過來。' },
				{ k: 'nv:kuroshio_wan', t: 'flag', l: '開放給外面使用', def: '0', d: '手機在外面也能用家裡的加密 DNS。誰可以連進來看「連線來源」分頁（預設只開放台灣 IP）；路由器自動開放對應的埠。' },
				{ k: 'nv:kuroshio_doh_wan_port', t: 'text', l: 'DoH 對外的埠', v: 'port', ph: '443', dep: { 'nv:kuroshio_doh': '1', 'nv:kuroshio_wan': '1' }, d: '外面連這個埠會轉到路由器上的 DoH 埠。預設 443（網址就不用寫埠號）。好友也用這個埠連你（DoT、DoQ 另外設），改了會自動通知好友。' },
				/* 3.6.8：上面還有一台路由器（數據機）轉埠、外面的數字不同時才要填；只影響告訴別人的埠，不改防火牆 */
				{ k: 'dot.wan_port', t: 'text', l: '對外的 DoT 埠', v: 'port', ph: '853', pro: 1, dep: { 'nv:kuroshio_dot': '1', 'nv:kuroshio_wan': '1' }, d: '上面還有一台路由器轉埠，而且外面的埠不是 853 時才填外面的。好友的連線位址與公開頁會用它。Android「私人 DNS」只能連 853。' },
				{ k: 'doq.wan_port', t: 'text', l: '對外的 DoQ 埠（UDP）', v: 'port', ph: '853', pro: 1, dep: { 'nv:kuroshio_doq': '1', 'nv:kuroshio_wan': '1' }, d: '同上，好友的連線位址會用它。' },
				{ k: 'doh.trust_proxy', t: 'flag', l: 'DoH：信任 X-Forwarded-For', def: '0', pro: 1, d: '只有前面還有反向代理時才打開，否則用戶端可以偽造來源 IP。' },
				{ k: 'doh.tls', t: 'select', l: 'DoH 自己做 TLS', def: 'auto', pro: 1, opts: [['auto', '自動（有憑證就用 TLS）'], ['1', '開啟（一律 TLS）'], ['0', '關閉（純 HTTP，TLS 交給前面的反向代理）']] },
				{ k: 'doh.host', t: 'text', l: 'DoH 監聽位址', v: 'ip', ph: '0.0.0.0', pro: 1, d: '下面的「多個監聽位址」有填時不使用這一欄。' },
				{ k: 'doh.binds', t: 'list', l: 'DoH 多個監聽位址', v: 'ip', ph: '0.0.0.0', pro: 1, d: '有填就取代「監聽位址」。IPv4 與 IPv6 可以同時寫（0.0.0.0 與 ::）。其中一個綁定失敗只記警告，其他照常。' },
				{ k: 'doh.http3_binds', t: 'list', l: 'DoH3 的監聽位址', v: 'ip', pro: 1, d: '空白 = 跟 DoH 同樣的位址。' },
				{ k: 'dot.binds', t: 'list', l: 'DoT 多個監聽位址', v: 'ip', pro: 1, d: '空白 = 0.0.0.0（所有 IPv4 位址）。' },
				{ k: 'doq.binds', t: 'list', l: 'DoQ 多個監聽位址', v: 'ip', pro: 1, d: '空白 = 0.0.0.0（所有 IPv4 位址）。' },
				{ k: '_listeners', t: 'html', l: '目前的監聽狀態', html: function () { return '<div id="kr-listeners">' + (S.status ? K.listenerTable(S.status.listenersDetail) : '<em class="tw-muted">服務沒有執行，無法讀取。</em>') + '</div>'; }, d: '實際綁定的位址（已套用的設定）；綁定失敗會列出原因。' }
			]));

			h += K.card('DDNS（網域的 IP 由誰更新）', '<p class="tw-lead">固定網域：IP 不會變，或已經由其他服務在更新。自動更新：公網 IP 變了就更新 DNS 業者（上面「網域與憑證」選的那一家）的記錄；IP 來源由韌體依 WAN 自動決定（WAN 拿到公網 IP 就直接讀網卡，否則上網查）。</p>' + K.fields([
				{ k: 'nv:kuroshio_ddns', t: 'select', l: '更新方式', def: '0', opts: [['0', '固定網域，不需要更新'], ['1', '由黑潮 DNS 自動更新（DDNS）']] },
				{ k: '_fwddns', t: 'html', l: '', dep: function () { return !!fwDdnsPanel(); }, html: function () { return '<div id="kr-fwddns">' + fwDdnsPanel() + '</div>'; } },
				{ k: 'ddns.record', t: 'list', l: '要更新的記錄', v: 'hostname', dep: { 'nv:kuroshio_ddns': '1' }, d: '完整網域名稱，例如 home.example.com。空白 = 用綁定網域。記錄不存在會自動建立。' },
				{ k: 'ddns.ipv4', t: 'flag', l: '發布 IPv4（A）', def: '1', dep: { 'nv:kuroshio_ddns': '1' } },
				{ k: 'ddns.ipv6', t: 'flag', l: '發布 IPv6（AAAA）', def: '0', dep: { 'nv:kuroshio_ddns': '1' }, d: '預設關閉。打開後，路由器有公網 IPv6 就發布 AAAA；IPv6 消失約 15 分鐘後會自動刪除黑潮發布過的 AAAA，裝置不會連到失效的位址。路由器的 IPv6 防火牆會跟 IPv4 一樣放行 WireGuard 與對外的加密 DNS。有些線路會擋外面連進來的 IPv6，打開後請用手機行動網路連連看。' },
				{ k: 'ddns.interval', t: 'text', l: '檢查間隔（分鐘）', v: K.range(1, 1440), ph: '5', dep: { 'nv:kuroshio_ddns': '1' } },
				{ k: 'ddns.proxied', t: 'flag', l: '經過 Cloudflare 代理（橘色雲朵）', def: '0', pro: 1, dep: function () { return K.nvGet('kuroshio_ddns') == '1' && ddnsProv() == 'cloudflare'; }, d: 'DoT 不能經過代理，給 DoH / DoT 用的記錄請保持關閉。' },
				{ k: 'ddns.ttl', t: 'text', l: 'TTL（秒）', v: 'uint', ph: '1', pro: 1, dep: function () { return K.nvGet('kuroshio_ddns') == '1' && ddnsProv() != 'duckdns'; }, d: '1 = 自動（deSEC 用網域的最小 TTL，Dynu 用網域上原本的 TTL）。DuckDNS 不能設定。' },
				{ k: 'ddns.zone', t: 'text', l: 'Zone', v: 'hostname', pro: 1, dep: function () { return K.nvGet('kuroshio_ddns') == '1' && ddnsProv() == 'cloudflare'; }, d: '空白 = 從記錄名稱自動判斷' },
				{ k: 'ddns.force_hours', t: 'text', l: '強制確認間隔（小時）', v: 'uint', ph: '24', pro: 1, dep: { 'nv:kuroshio_ddns': '1' }, d: 'IP 沒變時多久重新向 DNS 業者確認一次記錄。' },
				{ k: 'ddns.url4', t: 'text', l: 'IPv4 查詢網址', v: 'url', ph: 'https://1.1.1.1/cdn-cgi/trace', pro: 1, dep: { 'nv:kuroshio_ddns': '1' } },
				{ k: 'ddns.url6', t: 'text', l: 'IPv6 查詢網址', v: 'url', ph: 'https://[2606:4700:4700::1111]/cdn-cgi/trace', pro: 1, dep: { 'nv:kuroshio_ddns': '1' } },
				{ k: '_ddns', t: 'html', l: '目前發布的結果', html: function () { return '<div id="kr-ddns">' + ddnsPanel() + '</div>'; } }
			]) + '<div class="tw-actions">' + K.btn('立即更新', 'ddnsNow', { disabled: K.nvGet('kuroshio_ddns') != '1' }) + '<span class="tw-cost">DDNS 開啟、套用後，服務執行中才能使用</span></div>');

			h += clientsCard();
			if (K.isPro()) h += K.card('公開網頁', '<p class="tw-lead">Windows 版的官網與統計頁。路由器上建議關閉，改用這裡的儀表板；關閉不影響 DoH。</p>' + K.fields([
				{ k: 'site.enabled', t: 'flag', l: '啟用', def: '0' },
				/* 3.5.1：預設 auto（對外開放時 2，其他 1） */
				{ k: 'site.min_clients', t: 'text', l: '排行最少人數', v: K.range(1, 1e9), dp: 'site.minClients', ph: '自動', dep: { 'site.enabled': '1' }, d: '公開頁的網站排行只列出至少這麼多位不同使用者造訪過的網站。留空 = 自動：對外開放（公開頁、DoH 都開著、有設定網域）時 2，其他 1。後台的儀表板不受限制。' }
			]));

			h += K.card('存放位置', '<p class="tw-lead">各種檔案實際放在哪裡（已套用的設定）。這裡只顯示路徑，不會顯示密鑰內容。</p><div id="kr-paths">' + U.stateBox('loading') + '</div>', { id: 'kuroshio-paths' });
			return h;
		},
		after: function () {
			Promise.all([K.view('/api/paths'), K.view('/api/ddns'), K.view('/api/status', { lite: 1 }), K.api('dnr')]).then(function (r) {
				S.paths = r[0]; S.ddns = r[1]; S.status = r[2]; S.dnr = r[3];
				panel('kr-cert', certPanel()); panel('kr-ddns', ddnsPanel()); panel('kr-dnr', dnrPanel()); panel('kr-paths', pathsPanel());
				panel('kr-listeners', S.status ? K.listenerTable(S.status.listenersDetail) : '<em class="tw-muted">服務沒有執行，無法讀取。</em>');
				panel('kr-clients', clientsPanel());
			});
		},
		hooks: {
			onchange: function () {
				panel('kr-encwarn', encWarn()); panel('kr-dnr', dnrPanel()); panel('kr-fwddns', fwDdnsPanel());
				/* 業者換了才重畫說明（每打一個字都重畫會讓連結閃爍） */
				var pk = ddnsProv() + '|' + acmeProv(), box = U.$('kr-provinfo');
				if (box && box.getAttribute('data-p') != pk) { box.innerHTML = provPanel(); box.setAttribute('data-p', pk); }
			},
			/* DuckDNS 只能用 duckdns.org 底下的名稱、同一張憑證不能同時申請名稱與萬用字元（ui-core.js 的 dnsNameHints，block = 一定做不到） */
			beforeSave: function () {
				var bad = nameHints().filter(function (h) { return h.block; });
				return bad.length ? bad[0].text : clientsBad();
			},
			act: {
				pickClient: pickClient,
				ddnsNow: function () {
					return K.action('/api/ddns/update').then(function (r) {
						var st = K.done(r);
						if (!st) return;
						S.ddns = st.sources || st.records ? st : S.ddns;
						U.toast(st.error || 'DDNS 已更新', st.error ? 'warn' : 'ok');
						panel('kr-ddns', ddnsPanel());
					});
				},
				acme: function (force) {
					if (K.changes()) { U.toast('請先「儲存並套用」，再申請憑證', 'warn'); return; }
					return U.dialog({ title: '申請憑證？', body: '<p>用 ' + esc(provLabel(acmeProv())) + ' DNS 驗證向 Let’s Encrypt 申請 ' + esc(K.nvGet('kuroshio_domain') || '（還沒填網域）') + ' 的憑證，約 1～3 分鐘。</p>', ok: '開始申請' }).then(function (y) {
						if (!y) return;
						var out = U.$('kr-acme-log');
						out.hidden = false; out.textContent = '啟動中…';
						return K.api('acme', null, null, true, force ? '&q=force' : '').then(function (r) {
							if (!r || r.ok === false) { out.textContent = (r && r.error) || '無法啟動'; return; }
							/* op=acme-log：{ok, running, log}（kuroshio.sh acme-log-json；只給區網／VPN 登入的人） */
							var n = 0, tick = function () {
								K.api('acme-log').then(function (r) {
									if (!r || r.ok === false) { out.textContent = (r && r.error) || '讀不到進度'; return; }
									var t = r.log || '';
									out.textContent = t || '（還沒有輸出）';
									if (r.running || (!t && n < 3)) { n++; setTimeout(tick, 4000); }
									else K.view('/api/paths').then(function (p) { S.paths = p || S.paths; var c = U.$('kr-cert'); if (c) { var keep = out.textContent; c.innerHTML = certPanel(); var o2 = U.$('kr-acme-log'); o2.hidden = false; o2.textContent = keep; } });
								});
							};
							setTimeout(tick, 2500);
						});
					});
				}
			}
		}
	});

	/* =====================================================================
	 * 連線來源（access.js）
	 * ===================================================================== */
	var KIND = { dot: 'DoT', doh: 'DoH', doq: 'DoQ', doh3: 'DoH3', site: '公開頁', community: '社群共享', plain: '區網 DNS（53 埠）' };
	var APPLY_DEFAULT = ['dot', 'doh', 'doq', 'doh3', 'site'];
	var MODE = { taiwan: '只開放台灣', custom: '自訂 ISP', open: '全開放' };
	var A = { acc: null };
	function wan(n) { return n >= 10000 ? K.fmtNum(Math.floor(n / 10000)) + ' 萬' : K.fmtNum(n); }

	/*
	 * 勾選清單（UCI 的 list）：all＝「全選」的值（'*'）；dflt＝沒寫時的預設。
	 * 一項都不勾時寫 list xxx ''（有這個選項、內容是空的＝一項都不要；直接刪掉會變回預設）
	 */
	function checkList(o) {
		var sec = o.k.split('.')[0], opt = o.k.split('.')[1];
		var has = K.uci.has(sec, opt), cur = has ? K.uci.list(sec, opt).filter(function (x) { return x !== ''; }) : (o.dflt || []).slice();
		var star = o.all != null && cur.indexOf(o.all) >= 0, h = '<div class="kr-checklist" data-cl="' + esc(o.k) + '">';
		if (o.all != null) h += '<label class="kr-check kr-check-all"><input type="checkbox" data-all="1" value="' + esc(o.all) + '"' + (star ? ' checked' : '') + '><span><b>' + esc(o.allLabel) + '</b><small>' + esc(o.allDesc || '') + '</small></span></label>';
		o.items.forEach(function (it) { h += '<label class="kr-check"><input type="checkbox" value="' + esc(it.id) + '"' + (star || cur.indexOf(it.id) >= 0 ? ' checked' : '') + '><span>' + it.body + '</span></label>'; });
		cur.forEach(function (v) {
			if (v === o.all || o.items.some(function (it) { return it.id === v; })) return;
			h += '<label class="kr-check"><input type="checkbox" value="' + esc(v) + '" checked><span><b>' + esc(v) + '</b> ' + K.badge(o.missingText || '不認得', 'warn') + '</span></label>';
		});
		return h + '<div class="tw-note tw-s-warn kr-cl-none"' + (cur.length ? ' hidden' : '') + '>' + esc(o.noneText || '一項都沒有勾') + '</div></div>';
	}
	var CL = {};
	function bindCheckLists() {
		[].forEach.call(document.querySelectorAll('[data-cl]'), function (box) {
			box.addEventListener('change', function (ev) {
				var o = CL[box.getAttribute('data-cl')], all = box.querySelector('input[data-all]'), t = ev.target;
				ev.stopPropagation();
				var items = [].slice.call(box.querySelectorAll('input[type=checkbox]:not([data-all])'));
				if (t === all && all.checked) items.forEach(function (c) { c.checked = true; });
				else if (t !== all && all) all.checked = false;
				var v = all && all.checked ? [o.all] : items.filter(function (c) { return c.checked; }).map(function (c) { return c.value; });
				box.querySelector('.kr-cl-none').hidden = v.length > 0;
				var sec = o.k.split('.')[0], opt = o.k.split('.')[1], dflt = o.dflt || [];
				var same = function (a, b) { return a.length === b.length && a.every(function (x, i) { return x === b[i]; }); };
				if (same(v, dflt)) K.uci.unset(sec, opt); else K.uci.setList(sec, opt, v.length ? v : ['']);
				K.refresh();
			});
		});
	}
	function accessStatus() {
		var acc = A.acc, pro = K.isPro();
		if (!acc) return '<em class="tw-muted">服務沒有執行，無法讀取。</em>';
		var groups = acc.groups || [], dn = acc.denied || {}, by = dn.byListener || {}, on = groups.filter(function (g) { return g.enabled; });
		var rows = [
			['開放對象', esc((MODE[acc.mode] || acc.mode || '-') + (acc.mode === 'custom' && groups.length ? '（開放 ' + on.length + ' / ' + groups.length + ' 組）' : ''))],
			['套用在', esc([].concat(acc.applyTo || []).map(function (k) { return KIND[k] || k; }).join('、') || '（沒有，不限制）')],
			['台灣 IP 資料', acc.generatedAt ? esc(acc.generatedAt + ' 的資料（' + (acc.dataOrigin || '公版') + '）') + ' ' + (acc.autoUpdate || acc.localUpdate ? K.badge('每月在本機更新', 'ok') : K.badge('跟著韌體更新', 'off')) + (acc.update && acc.update.text ? ' ' + esc(acc.update.text) : '') : K.badge('讀不到', 'err')],
			['已拒絕', esc(K.fmtNum(dn.total) + ' 次' + (dn.total ? '（' + Object.keys(by).filter(function (k) { return by[k]; }).map(function (k) { return (KIND[k] || k) + ' ' + K.fmtNum(by[k]); }).join('、') + '）' : ''))],
			pro ? ['記憶體', esc(((acc.memoryBytes || 0) / 1024).toFixed(1) + ' KB（' + K.fmtNum(acc.ranges) + ' 個區間）')] : null
		];
		var top = [].concat(acc.topDenied || []).slice(0, 20);
		return (acc.failOpen ? K.note('台灣 IP 資料讀不到，現在不擋任何來源（封鎖名單照樣有效）' + (acc.warning ? '：' + esc(acc.warning) : ''), 'bad') : (acc.warning ? K.note(esc(acc.warning), 'warn') : '')) +
			K.kv(rows) + '<h3 class="kr-h3">被拒絕最多的網段</h3>' +
			K.table(['網段', '次數', ''], top.map(function (t) {
				return [esc(t.net), K.fmtNum(t.count), K.btn('加入封鎖', 'addNet', { arg: 'deny|' + t.net, danger: true }) + ' ' + K.btn('加入允許', 'addNet', { arg: 'allow|' + t.net })];
			}), '還沒有拒絕過任何連線', [1]) + (top.length ? '<p class="tw-small tw-muted">IPv4 以 /24、IPv6 以 /48 為單位統計。</p>' : '');
	}
	K.page('access', {
		needDefaults: true,
		render: function () {
			var acc = A.acc, groups = (acc && acc.groups) || [], pro = K.isPro();
			CL = {};
			var gopt = { k: 'access.groups', all: '*', dflt: ['*'], allLabel: '全選（含日後新增的 ISP）', allDesc: '台灣 IP 資料更新後新加入的業者也自動開放。',
				noneText: '一組都沒有勾：只剩區網、好友與允許名單可以連進來。', missingText: groups.length ? '資料裡沒有這一組，不會生效' : '已勾選（讀不到 ISP 清單）',
				items: groups.map(function (g) {
					var sz = g.size || {}, b = '<b>' + esc(g.name || g.id) + '</b> ' + (sz.v4 ? K.badge(wan(sz.v4) + ' 個位址', 'off') : K.badge('目前沒有網段', 'warn'));
					if (pro) {
						var asns = [].concat(g.asns || []), inNote = g.note && asns.every(function (n) { return g.note.indexOf(String(n)) >= 0; });
						if (g.note) b += '<small>' + esc(g.note) + '</small>';
						b += '<small class="kr-mono">' + esc(g.id + (asns.length && !inNote ? ' · ' + asns.map(function (n) { return 'AS' + n; }).join('、') : '') + ' · ' + K.fmtNum((g.cidrs || {}).v4) + ' 個 IPv4 網段、' + K.fmtNum((g.cidrs || {}).v6) + ' 個 IPv6 網段') + '</small>';
					}
					return { id: g.id, body: b };
				}) };
			CL[gopt.k] = gopt;
			var aopt = { k: 'access.apply_to', dflt: APPLY_DEFAULT, noneText: '一項都沒有勾：不限制任何服務。', items: ['dot', 'doh', 'doq', 'doh3', 'site', 'community', 'plain'].map(function (k) { return { id: k, body: esc(KIND[k]) }; }) };
			CL[aopt.k] = aopt;
			var h = '<p class="tw-lead">誰可以連進 DoH / DoT / DoQ / DoH3 與公開頁。黑潮 DNS 是為台灣網路調校的 DNS，在國外使用沒有好處，所以預設只讓台灣的 IP 連進來，順便擋掉國外的掃描與濫用。只影響從外面連進來的連線，不影響路由器與區網。</p>';
			h += K.card('目前狀態', '<p class="tw-small tw-muted">已套用的設定。拒絕的次數從服務啟動後開始算。</p><div id="kr-acc-status">' + (acc ? accessStatus() : U.stateBox('loading')) + '</div>', { id: 'kuroshio-access-status' });
			h += K.card('開放對象', '<p class="tw-lead">區網與私有位址、路由器自己、社群好友目前的 IP 一律允許，不用加進名單。人在國外、手機漫遊、用國外的 VPN 出口時連不進來：把那個 IP 加進下面的允許名單，或改成全開放。</p>' + K.fields([
				{ k: 'nv:kuroshio_access', t: 'radio', l: '誰可以連進來', def: 'taiwan', opts: [['taiwan', '只開放台灣（建議）', '台灣各家 ISP 與其他登記在台灣的網段都能連，國外的來源連不進來。'], ['custom', '自訂 ISP', '只開放下面勾選的業者，例如只給中華電信與學術網路。'], ['open', '全開放', '任何來源都能連（封鎖名單照樣有效）。']] },
				{ k: '_groups', t: 'html', l: '開放的 ISP', dep: { 'nv:kuroshio_access': 'custom' }, html: function () { return checkList(gopt); },
					d: '全部勾選 = 整個台灣。業者合併後網段會慢慢移到併購方，兩組都保留；大小是 0 表示已經全部移過去。' + (groups.length ? '' : ' 服務沒有執行或讀不到台灣 IP 資料，無法列出 ISP。') }
			]));
			h += K.card('自訂名單', '<p class="tw-lead">一行一個 IP 或網段（CIDR），IPv4 與 IPv6 都可以，例如 203.0.113.7、198.51.100.0/24、2001:db8::/32。</p>' + K.fields([
				{ k: 'access.allow', t: 'list', l: '允許名單', v: 'cidr', ph: '203.0.113.0/24', d: '不管上面選哪一種都放行，例如人在國外的家人、公司的固定 IP、國外的監測服務。' },
				{ k: 'access.deny', t: 'list', l: '封鎖名單', v: 'cidr', ph: '198.51.100.7', d: '優先於一切（本機除外）：區網、好友、允許名單、全開放都擋不住它。' }
			]));
			h += K.card('測試 IP', '<p class="tw-lead">輸入一個 IP，看它能不能連進來、是哪一條規則決定的（依已套用的設定，還沒套用的變更不算）。</p>' +
				'<div class="tw-actions"><input type="text" id="kuroshio-access-ip" placeholder="168.95.1.1" style="max-width:18em" aria-label="要測試的 IP">' + K.btn('測試', 'testIp', { primary: true, id: 'kuroshio-access-test' }) + '</div><div id="kuroshio-access-result" class="kr-out" role="status"></div>');
			h += K.card('台灣 IP 資料', K.fields([
				{ k: 'access.local_update', t: 'flag', l: '每月在本機重新產生台灣 IP 資料', def: '1', d: '排程工作「台灣 IP 清單」：每月一次（每台路由器錯開時間），慢慢向 RIR 與 RIPEstat 的公開資料查詢，在路由器上算出新的清單；不連本專案的任何伺服器。失敗就繼續用目前的清單；內容有變才寫入 Flash（約每月一次）。不開的話跟著韌體更新。' },
				{ k: 'access.data_file', t: 'text', l: '指定資料檔', v: 'path', pro: 1, d: '空白 = 韌體附帶的 /usr/share/kuroshio/geo/tw-ip.json。' },
				{ k: '_apply_to', t: 'html', l: '套用在哪些服務', pro: 1, html: function () { return checkList(aopt); }, d: '社群共享預設不套用（好友的 IP 本來就一律允許）；區網 DNS（53 埠）有「允許查詢的來源」另外把關。全部取消 = 不限制任何服務。' },
				{ k: 'access.log', t: 'flag', l: '拒絕時寫進日誌', def: '1', pro: 1, d: '每分鐘最多一行，含這一分鐘被拒絕的次數。' }
			]));
			return h;
		},
		after: function () {
			bindCheckLists();
			var ip = U.$('kuroshio-access-ip');
			if (ip) ip.addEventListener('keydown', function (e) { if (e.key == 'Enter') { e.preventDefault(); U.$('kuroshio-access-test').click(); } });
			if (!A.loaded) K.view('/api/access').then(function (x) { A.acc = x; A.loaded = true; if (K.current() == 'access' && !K.changes()) K.render(); else panel('kr-acc-status', accessStatus()); });
		},
		hooks: { act: {
			addNet: function (arg) {
				var p = arg.split('|'), opt = p[0], net = p[1], cur = K.uci.list('access', opt);
				if (cur.indexOf(net) < 0) { cur.push(net); K.uci.setList('access', opt, cur); }
				var el = document.querySelector('[data-kf="access.' + opt + '"]');
				if (el) el.value = cur.join('\n');
				K.refresh();
				U.toast('已把 ' + net + ' 加到' + (opt == 'deny' ? '封鎖名單' : '允許名單') + '（按「儲存並套用」才會生效）', 'ok');
			},
			testIp: function () {
				var ip = U.$('kuroshio-access-ip').value.trim(), out = U.$('kuroshio-access-result');
				if (!(K.isIp4(ip) || K.isIp6(ip))) { out.innerHTML = K.badge('請輸入一個 IP 位址（不含前綴長度與埠號）', 'warn'); return; }
				out.innerHTML = '<em class="tw-muted">查詢中…</em>';
				return K.view('/api/access', { ip: ip }).then(function (x) {
					if (!x) { out.innerHTML = K.badge('服務沒有回應', 'err'); return; }
					var kinds = [].concat(x.applyTo || []).map(function (k) { return KIND[k] || k; }).join('、');
					out.innerHTML = K.badge(x.allowed ? '可以連進來' : '會被擋下', x.allowed ? 'ok' : 'err') + ' ' + esc((x.reason || '') + (kinds ? '（套用在 ' + kinds + '）' : ''));
				});
			}
		} }
	});

	/* =====================================================================
	 * 廣告過濾（filter.js，含 3.2.0 的恢復預設清單、恢復預設自訂規則）
	 * ===================================================================== */
	var CAT = { ads: '廣告 / 追蹤', telemetry: '遙測 / 驗證', malware: '惡意 / 詐騙' };
	/*
	 * 恢復預設清單的比對：黑潮 3.3.0 起用韌體附的 KuroshioUiCore（跟 LuCI 同一份，K.core()）；
	 * 3.2.x 韌體沒有那個檔，用下面這份（照 3.2.0 LuCI common.js 移植，同一份規則）
	 */
	function planner(core) {
		if (core && typeof core.restorePlan === 'function' && typeof core.restoreSummary === 'function') return {
			plan: core.restorePlan,
			summary: function (ch) {
				var s = core.restoreSummary(ch);
				if (s.empty) return '<p class="kuroshio-restore-none">' + esc(s.empty) + '</p>';
				return '<div class="kuroshio-restore-list">' + s.blocks.map(function (b) {
					return '<div class="kuroshio-restore-' + esc(b.cls) + '"><b>' + esc(b.title) + '</b><ul class="kr-ul">' + b.items.map(function (x) { return '<li>' + esc(x) + '</li>'; }).join('') + '</ul></div>';
				}).join('') + '</div>';
			}
		};
		return { plan: restorePlan, summary: restoreSummary };
	}
	/* 跟 LuCI common.js 的 restorePlan 同一份規則：先用網址、再用名稱對應；網址不在預設裡的是自己加的 */
	function restorePlan(cur, defs, removeOwn) {
		var norm = function (x) {
			var p = x.protect;
			return { name: String(x.name || ''), url: String(x.url || '').trim(), category: x.category || 'ads', enabled: x.enabled !== false,
				protect: (p === undefined || p === null || p === '') ? undefined : !!p, ref: x.ref };
		};
		cur = (cur || []).map(norm); defs = (defs || []).map(norm);
		var used = cur.map(function () { return false; }), match = defs.map(function () { return -1; });
		var find = function (test) { for (var j = 0; j < cur.length; j++) if (!used[j] && test(cur[j])) { used[j] = true; return j; } return -1; };
		defs.forEach(function (d, i) { match[i] = find(function (c) { return c.url === d.url; }); });
		defs.forEach(function (d, i) { if (match[i] < 0) match[i] = find(function (c) { return c.name !== '' && c.name === d.name; }); });
		var defUrl = {};
		defs.forEach(function (d) { defUrl[d.url] = true; });
		var ch = { add: [], remove: [], url: [], enabled: [], other: [], keep: [], reorder: false, count: 0 }, result = [];
		defs.forEach(function (d, i) {
			var j = match[i];
			result.push({ def: d, from: j });
			if (j < 0) { ch.add.push(d); return; }
			var c = cur[j], o = [];
			if (c.url !== d.url) ch.url.push({ name: d.name, from: c.url, to: d.url });
			if (c.enabled !== d.enabled) ch.enabled.push({ name: d.name, from: c.enabled, to: d.enabled });
			if (c.name !== d.name) o.push({ what: 'name', from: c.name, to: d.name });
			if (c.category !== d.category) o.push({ what: 'category', from: c.category, to: d.category });
			if (c.protect !== d.protect) o.push({ what: 'protect', from: c.protect, to: d.protect });
			if (o.length) ch.other.push({ name: d.name, diffs: o });
		});
		cur.forEach(function (c, j) {
			if (used[j]) return;
			var own = !defUrl[c.url];
			if (own && !removeOwn) { result.push({ own: c, from: j }); ch.keep.push(c); }
			else ch.remove.push({ name: c.name, url: c.url, own: own });
		});
		var order = result.filter(function (r) { return r.from >= 0; }).map(function (r) { return r.from; });
		ch.reorder = order.some(function (v, i) { return i > 0 && v < order[i - 1]; });
		ch.count = ch.add.length + ch.remove.length + ch.url.length + ch.enabled.length + ch.other.length + (ch.reorder ? 1 : 0);
		return { result: result, changes: ch };
	}
	function restoreSummary(ch) {
		if (!ch.count) return '<p class="kuroshio-restore-none">目前的訂閱清單已經跟這個版本的預設一樣，不需要變更。</p>';
		var onOff = function (v) { return v ? '啟用' : '停用'; }, prot = function (v) { return v === undefined ? '自動' : v ? '保護' : '不保護'; };
		var block = function (cls, title, items) {
			if (!items.length) return '';
			return '<div class="kuroshio-restore-' + cls + '"><b>' + esc(title) + '</b><ul class="kr-ul">' + items.map(function (x) { return '<li>' + esc(x) + '</li>'; }).join('') + '</ul></div>';
		};
		return '<div class="kuroshio-restore-list">' +
			block('add', '會新增（' + ch.add.length + '）', ch.add.map(function (d) { return d.name + '（' + onOff(d.enabled) + '）'; })) +
			block('remove', '會移除（' + ch.remove.length + '）', ch.remove.map(function (d) { return (d.name || d.url) + (d.own ? '（自己加的）' : '（重複的預設清單）'); })) +
			block('url', '網址改回預設（' + ch.url.length + '）', ch.url.map(function (d) { return d.name + '：' + d.from + ' → ' + d.to; })) +
			block('enabled', '啟用狀態改回預設（' + ch.enabled.length + '）', ch.enabled.map(function (d) { return d.name + '：' + onOff(d.from) + ' → ' + onOff(d.to); })) +
			block('other', '名稱 / 分類 / 保護改回預設（' + ch.other.length + '）', ch.other.map(function (o) {
				return o.name + '：' + o.diffs.map(function (x) {
					if (x.what === 'name') return '名稱「' + x.from + '」→「' + x.to + '」';
					if (x.what === 'category') return '分類「' + (CAT[x.from] || x.from) + '」→「' + (CAT[x.to] || x.to) + '」';
					return '保護「' + prot(x.from) + '」→「' + prot(x.to) + '」';
				}).join('、');
			})) +
			(ch.reorder ? block('reorder', '順序', ['改回預設的順序（自己加的清單排在預設清單後面）']) : '') +
			block('keep', '保留你自己加的清單（' + ch.keep.length + '，排在預設清單後面）', ch.keep.map(function (d) { return d.name || d.url; })) + '</div>';
	}
	function currentLists() {
		return K.uci.sections('filter_list').map(function (s) {
			var p = K.uci.get(s.id, 'protect');
			return { ref: s.id, name: K.uci.get(s.id, 'name'), url: K.uci.get(s.id, 'url'), category: K.uci.get(s.id, 'category'), enabled: K.uci.get(s.id, 'enabled') !== '0',
				protect: (p == null || p === '') ? undefined : p === '1' };
		});
	}
	function applyRestore(cur, plan) {
		var order = [], keep = {};
		plan.result.forEach(function (r) {
			var id;
			if (r.own) id = r.own.ref;
			else {
				var d = r.def, old = r.from >= 0 ? cur[r.from] : null;
				id = old ? old.ref : K.uci.add('filter_list').id;
				K.uci.set(id, 'enabled', d.enabled ? '1' : '0');
				K.uci.set(id, 'name', d.name);
				K.uci.set(id, 'url', d.url);
				K.uci.set(id, 'category', d.category);
				if (d.protect !== undefined) K.uci.set(id, 'protect', d.protect ? '1' : '0');
				else K.uci.unset(id, 'protect');
				/* 繞過防護（3.4.0）與惡意網站探測抽樣（3.5.0 F10）的標記照預設值：整理過的 def 沒有這兩欄，看原始的預設 r.raw
				 * （ui-core.js 的 restorePlan 才有 raw；3.2.x 韌體用這頁自己的 restorePlan 時沒有，兩個標記都拿掉＝自動） */
				if (r.raw && r.raw.bypass === true) K.uci.set(id, 'bypass', '1'); else K.uci.unset(id, 'bypass');
				if (r.raw && (r.raw.probe === true || r.raw.probe === false)) K.uci.set(id, 'probe', r.raw.probe ? '1' : '0'); else K.uci.unset(id, 'probe');
			}
			if (r.from >= 0) keep[r.from] = true;
			order.push(id);
		});
		cur.forEach(function (c, j) { if (!keep[j]) K.uci.remove(c.ref); });
		K.uci.reorder('filter_list', order);
	}
	/* 自訂網域對應的網域格式（跟黑潮 data/admin/fields.json 的 rewrites 同一套；核心載入時會再檢查一次） */
	var REWRITE_DOMAIN = /^(?:\*\.)?(?!.*\.\d+\.?$)(?!\d+$)[A-Za-z0-9_](?:[A-Za-z0-9_-]{0,61}[A-Za-z0-9_])?(?:\.[A-Za-z0-9_](?:[A-Za-z0-9_-]{0,61}[A-Za-z0-9_])?)*\.?$/;
	function rewritesBad() {
		var list = K.uci.sections('rewrite'), bad = '';
		if (list.length > 256) return '自訂網域對應最多 256 筆';
		list.forEach(function (s, i) { if (!bad && (!K.uci.get(s.id, 'domain') || !K.uci.get(s.id, 'answer'))) bad = '第 ' + (i + 1) + ' 筆自訂網域對應沒有填完'; });
		return bad;
	}
	function shortUrl(v) { v = v || ''; return v.length > 60 ? v.slice(0, 57) + '…' : v; }

	K.page('filter', {
		needDefaults: true,
		render: function () {
			var pro = K.isPro(), rules = FILES.rules;
			var h = '<p class="tw-lead">判定順序：自訂規則是最高原則，命中就不看任何訂閱清單（白名單 @@ 也會蓋過所有清單）；沒有命中才看訂閱清單。支援 AdGuard / hosts 語法，也會檢查 CNAME 鏈。</p>';
			h += K.card('過濾', K.fields([
				{ k: 'filter.enabled', t: 'flag', l: '啟用過濾', def: '1' },
				{ k: 'filter.update_interval_hours', t: 'text', l: '清單更新間隔（小時）', v: 'uint', dp: 'filter.updateIntervalHours', pro: 1 },
				/* 3.5.1 */
				{ k: 'filter.blocked_ttl', t: 'text', l: '被擋網域的 TTL（秒）', v: K.range(0, 3600), dp: 'filter.blockedTtl', pro: 1, d: '裝置收到「被擋」的答案後記多久（0～3600，預設 60）。越長裝置重複查被擋網域的次數越少；解除封鎖後，裝置最多要等這麼久才會重新查詢（黑潮這邊立刻生效）。' },
				/* 3.7.0：擋掉時怎麼回答 */
				{ k: 'filter.blocking_mode', t: 'select', l: '擋掉時怎麼回答', def: 'default', opts: [['default', '0.0.0.0／::（預設）'], ['nxdomain', '不存在（NXDOMAIN）'], ['refused', '拒絕（REFUSED）'], ['custom_ip', '指定的 IP']], pro: 1, d: '有些裝置拿到 0.0.0.0 會一直重連，可以改成「不存在」試試。回「拒絕」時，有些裝置會改問備用的 DNS，等於沒擋。' },
				{ k: 'filter.blocking_ipv4', t: 'text', l: '擋掉時回的 IPv4', v: 'ip4', ph: '192.168.2.2', pro: 1, dep: { 'filter.blocking_mode': 'custom_ip' }, d: '空白 = IPv4 查詢回空答案。' },
				{ k: 'filter.blocking_ipv6', t: 'text', l: '擋掉時回的 IPv6', v: function (v) { return K.CHECK.ip4(v) !== true && K.CHECK.ip(v) === true || '請填 IPv6 位址，例如 2001:db8::2'; }, pro: 1, dep: { 'filter.blocking_mode': 'custom_ip' }, d: '空白 = IPv6 查詢回空答案。' },
				/* 3.5.0 F11：內建一定通過的服務 */
				{ k: 'filter.protect_comm', t: 'flag', l: '內建服務與通訊類網域不被清單誤擋', def: K.def('filter.protectComm') === false ? '0' : '1', pro: 1, d: '內建的六類服務就算被訂閱清單擋到也放行（自訂規則照樣優先）：推播（照常換台灣節點）；時間同步、連線偵測、憑證撤銷、地震速報（這四類也不改寫 CDN 答案）；系統與安全更新（照常換台灣節點，只保證不被誤擋）。清單擋掉整個 CDN 的規則（例如整個 CloudFront）也不採用。關掉＝新的五類照清單擋、照常改寫，擋整個 CDN 的規則照收。' },
				{ k: 'filter.relaxed_modifiers', t: 'flag', l: '寬鬆套用瀏覽器規則', def: K.def('filter.relaxedModifiers') ? '1' : '0', pro: 1, d: 'EasyList 這類瀏覽器清單有很多帶 $third-party、$script 修飾詞的規則。關閉（預設，同 AdGuard Home）= 略過這些規則；打開 = 整個網域封鎖，擋得更多但可能誤殺。' }
			]));
			h += K.card('訂閱清單', '<p class="tw-lead">分類一層一層往上疊：廣告為底，遙測疊在上面，惡意在最上層。同一個網域出現在多份清單時只算一次，歸到最上層的分類。hosts 格式裡寫的 IP 一律不採用，只當成封鎖該網域。</p>' + K.grid({
				type: 'filter_list', anon: true, quick: 'enabled', addLabel: '新增清單', empty: '沒有訂閱清單', init: [['enabled', '1'], ['category', 'ads']],
				title: function (s) { return K.uci.get(s.id, 'name'); },
				summary: function (s) { return K.badge(CAT[K.uci.get(s.id, 'category') || 'ads'] || K.uci.get(s.id, 'category'), 'off') + ' <span class="tw-small tw-muted kr-ellip">' + esc(shortUrl(K.uci.get(s.id, 'url'))) + '</span>'; },
				cols: [
					{ k: 'enabled', t: 'flag', l: '啟用', def: '1' },
					{ k: 'name', t: 'text', l: '名稱', rmempty: false },
					{ k: 'url', t: 'text', l: '網址', v: 'url', rmempty: false },
					{ k: 'category', t: 'select', l: '分類', def: 'ads', opts: [['ads', '廣告 / 追蹤'], ['telemetry', '遙測 / 驗證'], ['malware', '惡意 / 詐騙']] },
					{ k: 'protect', t: 'select', l: '保護', def: '', pro: 1, opts: [['', '自動'], ['1', '保護'], ['0', '不保護']], d: '記憶體不足時也不暫時停用。自動 = 惡意 / 詐騙類保護（例如 165 反詐騙），其他不保護。' },
					/* 3.4.0：繞過防護類的清單（擋加密 DNS／VPN／代理） */
					{ k: 'bypass', t: 'flag', l: '繞過防護', def: '0', pro: 1, d: '這份是繞過防護類的清單。上游的「提供資料給下游的黑潮」開著時，不擋已登記的下游黑潮解析它自己的上游主機名稱。' },
					/* 3.5.0 F10：每日評測的惡意網站探測能不能從這份抽網域。自動 = 不寫這個選項 */
					{ k: 'probe', t: 'select', l: '探測抽樣', def: '', pro: 1, opts: [['', '自動'], ['1', '抽'], ['0', '不抽']], d: '每日評測的惡意網站探測能不能從這份的本機副本抽網域。自動 = 啟用中的惡意 / 詐騙類才抽；TW165、TWNIC-RPZ（台灣業者的 DNS 依法停止解析）、新註冊網域、繞過防護預設不抽。' }
				],
				extraActions: K.btn('恢復預設清單', 'restoreLists', { id: 'kuroshio-restore-lists' })
			}));
			/* 3.7.0：自訂網域對應（照 LuCI filter.js；dnsmasq 的防重新綁定由 kuroshio.sh 放行） */
			h += K.card('自訂網域對應', '<p class="tw-lead">內網服務用名字開：例如 nas.example.com 對應到 192.168.2.10。先於過濾、快取與上游。*.lab.example.com 涵蓋所有子網域，不含 lab.example.com 本身；同一個網域可以寫好幾筆（多個 IP）。最多 256 筆。</p>' + K.grid({
				type: 'rewrite', anon: true, quick: 'enabled', addLabel: '新增對應', empty: '還沒有任何對應', init: [['enabled', '1']],
				title: function (s) { return K.uci.get(s.id, 'domain'); },
				summary: function (s) { return '<span class="tw-small tw-muted kr-ellip">→ ' + esc(K.uci.get(s.id, 'answer') || '（還沒填）') + '</span>'; },
				cols: [
					{ k: 'enabled', t: 'flag', l: '啟用', def: '1' },
					{ k: 'domain', t: 'text', l: '網域', ph: 'nas.example.com', rmempty: false, v: function (v) { return REWRITE_DOMAIN.test(v) || '只填網域，例如 nas.example.com 或 *.lab.example.com（中文網域請填 xn-- 開頭的寫法）'; } },
					{ k: 'answer', t: 'text', l: '對應到（IP 或另一個網域）', ph: '192.168.2.10', rmempty: false, v: function (v) { return K.CHECK.ip(v) === true || (REWRITE_DOMAIN.test(v) && v.charAt(0) != '*') || '只填 IPv4、IPv6 或另一個網域；DNS 只能對應 IP，不能指定埠號'; }, d: '不能寫埠號；要用不同埠號的服務，請對應到反向代理那一台。' }
				]
			}) + K.fields([
				{ k: 'main.rewrites_public', t: 'flag', l: '自訂網域對應也開放給外面', def: '0', pro: 1, d: '關閉（預設）：從外面用 DoH／DoT 連進來的，當作沒有這些對應。打開後外面也會拿到這裡設的答案，包括區網的 IP。' }
			]), { id: 'kuroshio-rewrites' });
			h += K.card('自訂規則', '<p class="tw-lead">最高原則：這裡的規則永遠優先於所有訂閱清單。一行一條，例：||ads.example.com^ 封鎖、@@||good.example.com^ 白名單、! 或 # 開頭是註解。分類段落用「! @begin 分類」開頭、「! @end」結尾。</p>' +
				/* 3.7.0 */
				'<details class="kr-more"><summary>只套用在某幾台裝置、改寫答案的寫法</summary><p class="tw-small">從 AdGuard Home 複製過來的規則可以直接用，也支援 $client（指定裝置）、$ctag（標籤）、$denyallow、$dnstype、$dnsrewrite（改寫答案）、$important、$badfilter。這幾個只在自訂規則有效，訂閱清單不能用。裝置名稱在「基本設定」的「裝置」取。</p>' +
				K.pre('||*^$client=192.168.2.50\n||example.com^$client=客廳電視\n||nas.example.com^$dnsrewrite=192.168.2.10') + '</details>' +
				(rules == null ? U.stateBox('unavailable', '讀不到自訂規則檔') :
					K.fileArea('custom-rules.txt', { cls: 'kr-rules', rows: 14, label: '自訂規則', ph: '||ads.example.com^' })) +
				'<p class="tw-small tw-muted">按「儲存並套用」後 3 秒內生效，不用重新啟動黑潮 DNS；檔案在 /etc/storage/kuroshio/custom-rules.txt。</p>' +
				'<div class="tw-actions">' + K.btn('檢查規則', 'lintRules', { id: 'kuroshio-lint-rules' }) + K.btn('恢復預設自訂規則', 'resetRules', { danger: true, id: 'kuroshio-reset-rules' }) + '</div><div id="kr-rules-out" class="kr-out" role="status"></div>');
			h += K.card('規則檢查', '<div class="tw-actions"><input type="text" id="kr-check-name" placeholder="ads.example.com" style="max-width:24em" aria-label="要檢查的網域">' +
				'<input type="text" id="kr-check-client" placeholder="裝置（選填：IP 或名稱）" style="max-width:16em" aria-label="裝置">' +
				K.btn('檢查', 'check', { primary: true }) + K.btn('立即更新清單', 'update') + '</div><div id="kr-check-out" class="kr-out" role="status"></div>');
			return h;
		},
		after: function () {
			var n = U.$('kr-check-name');
			if (n) n.addEventListener('keydown', function (e) { if (e.key == 'Enter') { e.preventDefault(); KURO_FILTER_CHECK(); } });
		},
		hooks: { beforeSave: rewritesBad, act: {
			check: function () { return KURO_FILTER_CHECK(); },
			lintRules: function () {
				if (K.fileDirty().indexOf('custom-rules.txt') >= 0) U.toast('檢查的是已經儲存的規則，剛才的修改還沒算進去', 'warn');
				return K.view('/api/filter/rules-check').then(function (r) { U.set('kr-rules-out', lintHtml(r)); });
			},
			update: function () { return K.updateLists(); },
			/* 3.2.0：恢復預設清單（預設值來自 op=defaults 的 filter.lists） */
			restoreLists: function () {
				var defs = K.def('filter.lists');
				if (!Array.isArray(defs) || !defs.length) { U.toast('讀不到這個版本的預設清單，沒有變更', 'bad'); return; }
				return K.core().then(function (core) {
					var P = planner(core), cur = currentLists(), plan = null;
					/* 比對失敗時說明原因並停用按鈕（同 LuCI 3.2.1），不要讓按鈕按了沒反應 */
					var calc = function (removeOwn) {
						try { plan = P.plan(cur, defs, removeOwn); return P.summary(plan.changes); }
						catch (e) { plan = null; return K.note('無法比對目前的清單：' + esc(e && e.message || e), 'bad'); }
					};
					var p = U.dialog({ title: '恢復預設清單', ok: '恢復預設清單', danger: true,
						body: '<p>把訂閱清單改回這個版本的預設：名稱、網址、分類、啟用狀態與順序。網址不在預設裡的清單是你自己加的，會保留並排在預設清單後面。</p>' +
							'<div id="kuroshio-restore-summary">' + calc(false) + '</div>' +
							'<p><label class="kr-inline-check"><input type="checkbox" id="kuroshio-restore-own"> 一併移除我自己加的清單</label></p>' +
							'<p class="tw-small tw-muted">按下「恢復預設清單」後，還要按「儲存並套用」才會生效。</p>' });
					var own = U.$('kuroshio-restore-own'), ok = U.$('tw-dialog-ok');
					var draw = function () { U.$('kuroshio-restore-summary').innerHTML = calc(own.checked); ok.disabled = !plan || !plan.changes.count; };
					own.onchange = draw;
					ok.disabled = !plan || !plan.changes.count;
					return p.then(function (y) {
						if (!y || !plan) return;
						applyRestore(cur, plan);
						K.redrawGrid('filter_list');
						U.toast('已改成這個版本的預設清單（' + plan.changes.count + ' 項變更），按「儲存並套用」後生效', 'ok');
					});
				});
			},
			/* 3.2.0：恢復預設自訂規則（服務會先備份成 custom-rules.txt.bak） */
			resetRules: function () {
				return U.dialog({ title: '恢復預設自訂規則？', ok: '恢復預設', danger: true,
					body: '<p>把自訂規則換成這個版本的預設規則，3 秒內生效。</p><p>目前的內容會先備份成同一個資料夾的 custom-rules.txt.bak（只保留最近一次）。</p>' +
						'<p class="tw-small tw-muted">這裡還沒儲存的自訂規則修改會一併捨棄。</p>' }).then(function (y) {
					if (!y) return;
					return K.action('/api/filter/reset-rules').then(function (r) {
						var x = K.done(r);
						if (!x) return;
						var t = x.changed === false ? '自訂規則已經是這個版本的預設，不需要變更。' : '已恢復預設自訂規則，3 秒內生效。原本的內容備份在 ' + (x.backup || 'custom-rules.txt.bak');
						U.toast(t, 'ok');
						/* 檔案是黑潮改的：重新讀一次，文字框換成新的內容 */
						return K.fileReload(true).then(function () { K.render(); U.set('kr-rules-out', esc(t)); },
							function () { U.set('kr-rules-out', esc(t) + ' <a href="#filter" onclick="location.reload();return false;">重新整理頁面</a>看新的內容。'); });
					});
				});
			}
		} }
	});
	/* 3.6.8：工具的結果一鍵複製（給 AI），前面加一行名稱與時間 */
	var COPY = {};
	function copyBtn(title, text) {
		var id = title.split('：')[0];
		COPY[id] = title + '（' + K.time(Date.now(), 'sec') + '）\n' + text;
		return '<div class="tw-actions" style="margin-top:8px">' + K.btn('複製結果（給 AI）', 'copyOut', { arg: id }) + '</div>';
	}
	K.ACT.copyOut = function (id) { return K.copyText(COPY[id] || ''); };
	/* 3.7.0：/api/filter/rules-check 的結果（哪一行寫錯、不支援、不會生效）；規則內容是使用者打的，一律跳脫 */
	function lintHtml(r) {
		var x = r && r.ok !== false && (r.result || r);
		if (!x || x.rules == null) return K.badge((r && r.error) || '服務沒有回應，或這版黑潮 DNS 還沒有這個功能（3.7.0 起）', 'err');
		var bad = x.errors || 0, warn = x.warnings || 0;
		return '<p>' + (bad || warn ? K.badge(bad + ' 行沒有採用、' + warn + ' 行要留意', bad ? 'err' : 'warn') + ' 其他 ' + esc(x.rules) + ' 條照常生效。' : K.badge('沒有發現問題', 'ok') + ' ' + esc(x.rules) + ' 條規則都有採用。') + '</p>' +
			[].concat(x.files || []).map(function (f) {
				var iss = f.issues || [], more = (f.errors || 0) + (f.warnings || 0) - iss.length;
				return (f.error ? '<p>' + esc(f.file + '：' + f.error) + '</p>' : '') + (f.truncated ? '<p class="tw-small">' + esc(f.file) + ' 太大，只檢查前面的部分。</p>' : '') +
					(iss.length ? K.table(['行', '規則', '原因'], iss.map(function (i) { return [esc(i.line), '<code class="kr-break">' + esc(i.text) + '</code>', esc((i.level === 'error' ? '沒有採用：' : '') + i.message)]; })) : '') +
					(more > 0 ? '<p class="tw-small">還有 ' + more + ' 筆沒有列出，先修正上面的再檢查一次。</p>' : '');
			}).join('');
	}
	window.KURO_FILTER_CHECK = function () {
		var name = (U.$('kr-check-name').value || '').trim(), out = U.$('kr-check-out'), dev = (U.$('kr-check-client').value || '').trim();
		if (!name) return;
		return K.api('api', '/api/filter/check', dev ? { name: name, client: dev } : { name: name }).then(function (r) {
			if (!r || r.ok === false) { out.innerHTML = K.badge((r && r.error) || '服務沒有回應', 'err'); return; }
			var x = r.result || {};
			var verdict = x.action === 'block' ? '會被封鎖' : x.action === 'allow' ? '白名單放行' : x.action === 'rewrite' ? '會被改寫' : '沒有命中任何規則';
			/* 3.7.0：回什麼答案、是哪一台裝置 */
			if (x.answer) verdict += '，回「' + x.answer + '」';
			if (x.client) verdict += '（裝置：' + (x.client.name ? x.client.name + ' ' : '') + x.client.ip + '）';
			else if (x.deviceRules) verdict += '（有只套用在某些裝置的規則，這裡沒有算進去；要看某一台的結果請填裝置）';
			out.innerHTML = '<p>' + K.badge(verdict, x.action === 'block' ? 'err' : x.action === 'allow' ? 'ok' : 'off') + ' ' + esc((x.rule ? x.rule : '') + (x.tier ? '（' + (x.tier === 'custom' ? '自訂規則' : '訂閱清單') + '）' : '')) + '</p>' + copyBtn('黑潮 DNS 過濾規則檢查：' + name, '結果：' + verdict + (x.rule ? ' — ' + x.rule : '') + '\n' + JSON.stringify(x, null, 2)) + K.pre(JSON.stringify(x, null, 2));
		});
	};

	/* =====================================================================
	 * CDN 台灣節點（cdn.js）
	 * ===================================================================== */
	var LABELS = { cloudflare: 'Cloudflare', cloudfront: 'Amazon CloudFront', fastly: 'Fastly', gcore: 'Gcore', azure: 'Azure Front Door / CDN', akamai: 'Akamai', other: '其他 CDN', edgio: 'Edgio / Edgecast',
		cdnetworks: 'CDNetworks', tencent: '騰訊雲 CDN / EdgeOne', alibaba: '阿里雲 CDN', wangsu: '網宿', bytedance: '字節跳動 BytePlus', apple: 'Apple CDN' };
	var ANYCAST = { cloudflare: 1, cloudfront: 1, fastly: 1, gcore: 1, azure: 1 };
	function pools(r) {
		if (!r) return '<em class="tw-muted">服務沒有執行，或還沒建立節點池。</em>';
		return K.table(['CDN', 'IPv4 可用 / 全部', 'IPv6', '最快節點', '/24 掃描'], Object.keys(r).map(function (k) {
			var p = r[k], ok4 = (p.v4 || []).filter(function (x) { return !x.bad; });
			return [esc(LABELS[k] || k), ok4.length + ' / ' + (p.v4 || []).length, String((p.v6 || []).length),
				'<span class="kr-break">' + esc(ok4.slice(0, 4).map(function (x) { return x.ip + (x.ms != null ? ' (' + Math.round(x.ms) + 'ms)' : ''); }).join(', ') || '-') + '</span>',
				p.scan ? esc('TW ' + p.scan.tw + ' · Global ' + p.scan.global + ' · Dead ' + p.scan.dead) : '-'];
		}), '還沒有節點池', [1, 2]);
	}
	K.page('cdn', {
		needDefaults: true,
		render: function () {
			var pro = K.isPro(), n = function (k, l, dp, d, v) { return { k: 'cdn.' + k, t: 'text', l: l, dp: dp, d: d, v: v || 'uint' }; };
			var h = '<p class="tw-lead">Cloudflare、CloudFront 等常把台灣用戶導去國外機房。這裡把答案換成台北、高雄節點，並先用 HTTPS 實際連線驗證網站能正常運作才換；Akamai 等 DNS 分流型 CDN 則帶台灣網段的 ECS 找出更近的節點。</p>';
			h += K.card('節點置換', K.fields([
				{ k: 'cdn.enabled', t: 'flag', l: '啟用 CDN 台灣節點置換', def: '1' },
				{ k: 'cdn.trial_mode', t: 'select', l: '未驗證的網站', def: K.def('cdn.trialMode') || 'original', opts: [['original', '先回原始結果，驗證通過才換（推薦）'], ['alias', '先換台灣節點，驗證失敗再改回']], d: '還沒驗證過的網站要怎麼回答。「先回原始結果」最穩：驗證通過後下一次查詢才換台灣節點。' },
				{ k: 'cdn.v6_policy', t: 'select', l: '沒有台灣 IPv6 節點時', def: K.def('cdn.v6Policy') || 'drop', opts: [['drop', '丟棄該 CDN 的 IPv6 位址（避免 IPv6 繞回國外，推薦）'], ['keep', '保留']] },
				/* 3.5.2：積極台灣節點（cdn.twFirst；UCI option tw_first，不寫＝開） */
				{ k: 'cdn.tw_first', t: 'flag', l: '積極台灣節點', def: K.def('cdn.twFirst') === false ? '0' : '1', d: '盡可能轉向台灣節點：CDN 網站的 IPv6 換不到台灣節點、IPv4 已經是驗證過的台灣節點時，先不回 IPv6 的位址（60 秒後重新判斷），讓手機、電腦改走 IPv4 的台灣節點；有 IPv6 的裝置會先走 IPv6，不這樣做會繞去國外。IPv4 也換不到台灣、還在驗證，或 IPv4 的台灣節點很塞時照常回 IPv6。只影響黑潮認得的 CDN 網域，只有 IPv6 的服務不受影響。關掉＝3.5.1 的行為。' },
				/* 3.7.0 */
				{ k: 'cdn.v6_slow_skip', t: 'flag', l: 'IPv6 比較慢時先走 IPv4', def: K.def('cdn.v6SlowSkip') === false ? '0' : '1', d: '同一個網站（不限 CDN）的 IPv6 明顯比 IPv4 慢，或 IPv6 連不上、IPv4 可以時，先不回 IPv6 的位址，讓裝置走 IPv4。IPv6 恢復後自動照常回，沒把握時也照常回。偏好 IPv6 優先，或家裡有只用 IPv6 的裝置時關掉。' },
				{ k: 'cdn.watch', t: 'flag', l: '節點故障時立刻換備用', def: K.def('cdn.watch') === false ? '0' : '1', d: '每 30 秒看一次正在用的節點還連不連得上（小機器 60 秒），壞了馬上換這個網站驗證過的另一個節點，都沒有就照原本的答案；恢復後自動用回來。沒有人用的不看。' }
			]) + (pro ? '<h3 class="kr-h3">驗證</h3>' + K.fields([
				n('trial_ttl', '未驗證時的 TTL（秒）', 'cdn.trialTtl'),
				n('verify_ok_hours', '驗證通過有效時間（小時）', 'cdn.verifyOkHours', '熱門網域到期前會自動複驗。'),
				n('verify_fail_hours', '驗證失敗後重試（小時）', 'cdn.verifyFailHours', '每次失敗加倍。'),
				n('verify_fail_max_days', '重試間隔上限（天）', 'cdn.verifyFailMaxDays'),
				n('verify_timeout_ms', '驗證逾時（毫秒）', 'cdn.verifyTimeoutMs'),
				n('verify_concurrency', '同時驗證數', 'cdn.verifyConcurrency'),
				n('nearest_min_gain_ms', '沒有台灣 POP 時最少快幾毫秒才換', 'cdn.nearestMinGainMs', 'Fastly 等：換到鄰近國家節點的門檻。'),
				/* 3.5.0 F12：新網域很多時的驗證節流 */
				{ k: 'cdn.verify_pacing', t: 'flag', l: '新網域很多時 CDN 驗證自動減量', def: K.def('cdn.verifyPacing') === false ? '0' : '1', d: '每分鐘的驗證有上限，並依黑潮自己用掉的 CPU 自動調整（55% 以上減半、30% 以下慢慢加回）。名額用完或 CPU 很忙時只問過 1 次的網域先不驗證（照常回原本的答案），問過 2 次以上的照常驗證；壓力解除後幾分鐘自己恢復。關掉＝只有小機器有每分鐘 30 個的上限。' },
				{ k: 'cdn.verify_per_min', t: 'text', l: 'CDN 驗證每分鐘上限', ph: '自動', v: function (v) { return v === '' || v === 'auto' || (/^\d+$/.test(v) && +v >= 6 && +v <= 1200) || '請填 6～1200 的整數，或留空（自動）'; }, d: '留空 = 自動：小機器 30；沒有 AES 指令的（MT7621 類）核心數 × 30；有 AES 的核心數 × 60、最多 480。範圍 6～1200。' }
			]) + '<h3 class="kr-h3">節點池</h3>' + K.fields([
				n('serve_count', '每次回幾個台灣 IP', 'cdn.serveCount'),
				n('min_pool', '可用節點少於幾個就重建', 'cdn.minPool'),
				n('health_interval_min', '節點池健檢間隔（分鐘）', 'cdn.healthIntervalMin'),
				n('quality_interval_min', '鄰近節點品質重測（分鐘）', 'cdn.qualityIntervalMin', 'Fastly：海纜壅塞、掉包變多時自動換 POP。')
			]) + '<h3 class="kr-h3">跨 CDN 備援</h3>' + K.fields([
				{ k: 'cdn.cross_enabled', t: 'flag', l: '啟用跨 CDN 備援', def: K.def('cdn.cross.enabled') === false ? '0' : '1', d: '原本的 CDN 在台灣沒有節點（例如 Fastly）時，測試同一個網站是不是也放在 Cloudflare、CloudFront、Azure、Akamai 的台灣節點上；憑證與網頁內容都一致才採用。' },
				n('cross_min_orig_ms', '原本延遲超過幾毫秒才嘗試', 'cdn.cross.minOrigMs'),
				n('cross_recheck_hours', '複驗間隔（小時）', 'cdn.cross.recheckHours'),
				n('cross_fail_days', '失敗後幾天再試', 'cdn.cross.failDays'),
				n('cross_akamai_max_ms', 'Akamai 台灣節點延遲上限（毫秒）', 'cdn.cross.akamaiMaxMs'),
				n('cross_concurrency', '同時測試數', 'cdn.cross.concurrency'),
				/* 3.5.0 */
				{ k: 'cdn.cross_request_score', t: 'flag', l: '握手也要比較快才換', def: K.def('cdn.cross.requestScore') === false ? '0' : '1', d: '原本的條件都通過之後，再比連線＋TLS 握手的時間（不含網站自己產生內容的時間）：比原站快 5% 以上才採用；已經在用的，差 10% 以內都留著。關掉＝3.4.x：只看 TCP 連線的延遲。' }
			]) + '<h3 class="kr-h3">其他</h3>' + K.fields([
				/* 3.5.0 */
				{ k: 'cdn.multi_cdn', t: 'flag', l: '尊重多來源 CDN', def: K.def('cdn.multiCdn') === false ? '0' : '1', d: '網站自己在多家 CDN 之間分流時，每一家各自驗證、各自換成那一家的台灣節點，不硬綁其中一家，也不替它換到別家；網站換了 CDN 或第一層 CNAME 時，舊的跨 CDN 與 ECS 結果失效、重新驗證。關掉＝3.4.x 的行為。' },
				{ k: 'cdn.app_layer', t: 'flag', l: 'App 自己選節點的服務不改寫', def: K.def('cdn.appLayer') === false ? '0' : '1', d: '影音、系統更新這類由 App 或服務自己決定連哪個節點的 CDN（目前：Google、Apple）只辨識與統計，不換節點。' },
				n('max_entries', 'CDN 網域資料庫上限（筆）', 'cdn.maxEntries', '記憶體較小的機器可以調低。'),
				/* 3.5.0 F8 */
				{ k: 'cdn.db_disk_budget_kb', t: 'text', l: 'CDN 網域資料的磁碟預算（KB）', ph: '自動', v: function (v) { return v === '' || v === 'auto' || /^\d+$/.test(v) || '請填整數（KB）、0（不限），或留空（自動）'; }, d: '留空 = 自動：狀態目錄所在的儲存空間小於 64 MB（路由器的 Flash）時用總容量的 30%，超過時淘汰最久沒用的網域，把空間留給過濾清單的本機副本；64 MB 以上不限。0 = 不限。下限 512 KB。' }
			]) : ''));
			h += K.card('各家 CDN', '<p class="tw-lead">任播型（Cloudflare、CloudFront、Fastly、Gcore、Azure）用 IP 置換；DNS 分流型（Akamai 等）用 ECS 找台灣節點。</p>' + K.grid({
				type: 'cdn_provider', quick: 'enabled', empty: '設定檔裡沒有 CDN 業者',
				title: function (s) { return LABELS[s.id] || s.id; },
				summary: function (s) { return '<span class="tw-small tw-muted">' + (ANYCAST[s.id] ? '任播 · IP 置換' : 'DNS 分流 · ECS') + '</span>'; },
				cols: [
					{ k: 'enabled', t: 'flag', l: '啟用', def: '1' },
					{ k: 'ecs', t: 'flag', l: '用 ECS 找台灣節點', def: '0', pro: 1 },
					{ k: 'serve_count', t: 'text', l: '每次回幾個 IP', v: 'uint', ph: String(K.def('cdn.serveCount') || 4), pro: 1 },
					{ k: 'seed_v4', t: 'list', l: '種子節點（IPv4）', v: 'ip4', pro: 1, d: '節點池還沒建立前先用這些台灣 IP，每日工作會自動更新節點池。' }
				]
			}) + (pro ? '' : '<p class="tw-small tw-muted">切換到「專業」可以調整每家的 ECS、回應 IP 數與種子節點。</p>'));
			h += K.card('ECS 突破（DNS 分流型 CDN）', '<p class="tw-lead">帶不同的台灣網段（沒有夠近的再帶鄰近國家的）去問支援 ECS 的 DNS，找到明顯更近且 HTTPS 驗證通過的節點才換。本機對外 IP 的 /24 會自動放在最前面。</p>' + K.fields([
				{ k: 'ecs.tw_subnet', t: 'list', l: '台灣網段', v: 'cidr4', d: '放你用戶實際所在的 ISP 網段效果最好。' },
				/* 3.7.0 */
				{ k: 'ecs.learn', t: 'flag', l: '自己收集各家 CDN 的節點', def: K.def('cdn.ecs.learn') === false ? '0' : '1', d: '全部 CDN（沒收錄的也算）都找更近的節點：先用台灣網段問，沒有夠近的再問鄰近國家，挑品質最好的。找到的節點會留著給同一家 CDN 的其他網站試，每個網站都要用 HTTPS 驗證過才換。原本就快的網站不動。' },
				{ k: 'ecs.near_subnet', t: 'list', l: '鄰近國家網段', v: 'cidr4', pro: 1, def: [].concat(K.def('cdn.ecs.nearSubnets') || []), dep: { 'ecs.learn': '1' }, d: '台灣問不到夠近的節點時才問。預設依序是香港、沖繩、福岡、大阪、東京、首爾、馬尼拉、新加坡；清空＝回到預設。' },
				{ k: 'ecs.resolver', t: 'list', l: '支援 ECS 的 DNS', pro: 1, d: 'Cloudflare 1.1.1.1 不支援 ECS。' },
				{ k: 'ecs.min_gain_ms', t: 'text', l: '至少快幾毫秒', v: 'uint', dp: 'cdn.ecs.minGainMs', pro: 1 },
				{ k: 'ecs.min_gain_ratio', t: 'text', l: '且至少快幾成', v: 'ufloat', dp: 'cdn.ecs.minGainRatio', pro: 1, d: '0.3 = 30%' },
				{ k: 'ecs.result_hours', t: 'text', l: '結果有效時間（小時）', v: 'uint', dp: 'cdn.ecs.resultHours', pro: 1 },
				{ k: 'ecs.concurrency', t: 'text', l: '同時查詢數', v: 'uint', dp: 'cdn.ecs.concurrency', pro: 1 }
			]));
			h += K.card('台灣節點池', '<p class="tw-small tw-muted">每天 05:30 重建，每 30 分鐘健檢。</p><div id="kr-pools">' + U.stateBox('loading') + '</div><div class="tw-actions" style="margin-top:12px">' +
				K.btn('重新整理', 'pools') + K.btn('立即重建節點池', 'rebuild', { primary: true }) + '</div>');
			/* 3.7.0：/api/cdn/status 的 ecsNodes、down */
			h += K.card('自己收集的節點', '<div id="kr-ecsnodes">' + U.stateBox('loading') + '</div>', { id: 'kuroshio-ecsnodes' });
			h += K.card('網域工具', '<p class="tw-lead">追蹤一個網域的完整解析過程，或手動指定要不要換台灣節點。</p><div class="tw-actions"><input type="text" id="kr-cdn-name" placeholder="www.example.com" style="max-width:22em" aria-label="網域">' +
				K.btn('追蹤', 'trace', { primary: true }) + K.btn('為什麼沒換到台灣', 'explain') + K.btn('重新驗證', 'verify') + K.btn('ECS 突破', 'ecs') +
				'<select id="kr-cdn-policy" style="width:auto" aria-label="策略"><option value="auto">自動驗證</option><option value="always">一律置換</option><option value="never">永不置換</option></select>' + K.btn('套用策略', 'policy') + '</div><div id="kr-cdn-out" class="kr-out"></div>');
			return h;
		},
		after: function () { loadPools(); loadEcsNodes(); },
		hooks: { act: {
			pools: function () { return loadPools(); },
			rebuild: function () { return K.action('/api/jobs/run', { name: 'cdn-pool' }).then(function (r) { K.done(r, '已排入背景執行，完成後自動套用'); }); },
			trace: function () { var n = cdnName(); if (n) return K.api('api', '/api/trace', { name: n, type: 'A' }).then(showCdn); },
			verify: function () { var n = cdnName(); if (n) return K.action('/api/cdn/verify', { name: n, family: 4 }).then(showCdn); },
			ecs: function () { var n = cdnName(); if (n) return K.action('/api/cdn/ecs', { name: n }).then(showCdn); },
			/* 3.5.0：這個網域的決定與原因（rewritten、already-tw、pool-changed、nearest、dedicated-ip…），只讀、不發請求 */
			explain: function () { var n = cdnName(); if (n) return K.api('api', '/api/cdn/explain', { name: n }).then(showCdn); },
			policy: function () { var n = cdnName(); if (n) return K.action('/api/cdn/policy', { name: n, policy: U.$('kr-cdn-policy').value }).then(showCdn); }
		} }
	});
	function loadPools() { return K.view('/api/cdn/pools').then(function (r) { panel('kr-pools', pools(r)); }); }
	/* 自己收集的節點與現在連不上的節點（3.7.0）；舊版沒有這兩個欄位時說明版本 */
	function loadEcsNodes() {
		return K.view('/api/cdn/status').then(function (r) {
			var x = r && (r.result || r), n = x && x.ecsNodes, list, down = [].concat((x && x.down) || []);
			if (!x || r.ok === false) { panel('kr-ecsnodes', '<em class="tw-muted">服務沒有執行，無法讀取。</em>'); return; }
			if (n === undefined && x.down === undefined) { panel('kr-ecsnodes', '<em class="tw-muted">這版黑潮 DNS 還沒有這個功能（3.7.0 起）。</em>'); return; }
			list = Array.isArray(n) ? n : Object.keys(n || {}).map(function (k) { var o = n[k] || {}; if (!o.label) o.label = LABELS[k] || k; return o; });
			panel('kr-ecsnodes', K.table(['CDN', '節點', '最快', '換上的次數', ''], list.map(function (o) {
				return [esc(LABELS[o.label] || o.label || o.id || '-'), esc(Array.isArray(o.nodes) ? o.nodes.length : K.fmtNum(o.nodes)), o.bestMs != null ? esc(Math.round(o.bestMs)) + ' ms' : '-', esc(K.fmtNum(o.wins)), o.paused ? K.badge('暫停中', 'warn') : ''];
			}), '還沒有收集到節點（正常上網一段時間後會慢慢出現）', [1, 2, 3]) +
				(down.length ? '<h3 class="kr-h3">現在連不上的節點</h3>' + K.table(['IP', '從什麼時候開始', '次數'], down.map(function (d) { return [esc(d.ip), esc(K.time(d.since)), esc(K.fmtNum(d.times))]; }), '', [2]) : ''));
		});
	}
	function cdnName() { var v = (U.$('kr-cdn-name').value || '').trim().toLowerCase(); if (!v) U.toast('請輸入網域', 'warn'); return v; }
	function showCdn(r) {
		var out = U.$('kr-cdn-out');
		if (!r || r.ok === false) { out.innerHTML = K.badge((r && r.error) || '操作失敗', 'err'); return; }
		/* explain 之類有整句說明（text）的，先把那句放在最前面，下面才是完整內容 */
		var x = r.result || {}, tf = x.twFirst;
		/* 3.5.2：積極台灣節點的判斷（suppress、v4-busy 的說明 3.5.2 已經接在整體 text 後面，其他的在這裡另外列一行） */
		var tfp = tf && typeof tf.text === 'string' && tf.text && !(typeof x.text === 'string' && x.text.indexOf(tf.text) >= 0) ?
			'<p class="tw-small">' + (tf.decision ? K.badge(tf.decision, 'off') + ' ' : '') + esc(tf.text) + '</p>' : '';
		out.innerHTML = (typeof x.text === 'string' && x.text ? '<p>' + (x.decision ? K.badge(x.decision, 'off') + ' ' : '') + esc(x.text) + '</p>' : '') + tfp + copyBtn('黑潮 DNS 網域工具：' + (U.$('kr-cdn-name').value || '').trim(), JSON.stringify(x, null, 2)) + K.pre(JSON.stringify(x, null, 2));
	}

	/* =====================================================================
	 * 進階（advanced.js）＋學習資料匯出
	 * ===================================================================== */
	var WEEKDAYS = ['週日', '週一', '週二', '週三', '週四', '週五', '週六'];
	var JOBN = { dns_benchmark: 'DNS 評測（選出最佳上游組合、剔除汙染）', cdn_ranges: '抓 CDN 官方 IP 範圍', cdn_scan: 'CDN 網段分類（台灣 / 國外 / 失效）', cdn_pool: '重建台灣節點池（延遲、掉包、下載速度）' };
	var BENCH = [['iplist.txt', '一般 DNS 候選名單', '一行一個 IP。'], ['dohlist.txt', 'DoH 候選名單', '一行一個 https:// 網址（每一個也會自動用 HTTP/3 測）。'],
		['dotlist.txt', 'DoT 候選名單', '一行一個 tls://主機[:埠]。'], ['doqlist.txt', 'DoQ 候選名單', '一行一個 quic://主機[:埠]。'],
		['web.txt', '評測用網域', '用來判斷各 DNS 速度、汙染、封殺的網域。'], ['blacklist.txt', '自己加的淘汰名單', '不想讓評測使用的 DNS，一行一個。']];
	function backupCard() {
		/* 3.5.3：匯入分成兩個入口（照 LuCI advanced.js）。由使用者按的入口決定怎麼合併，不照檔案自己寫的種類：
		 * 「匯入分享資料」只收分享檔，「還原完整備份」只收完整備份（還原前確認）。檔案種類跟入口不合時黑潮拒絕並說明原因 */
		return K.card('備份與分享', '<p class="tw-lead">換路由器時把累積的學習資料帶過去，或分享給朋友手動匯入。匯入是「合併」：本機比較新的資料會留著，不會被蓋掉。朋友給的分享檔用「匯入分享資料」；自己的完整備份用「還原完整備份」（兩個入口各自只收對應的檔案）。</p><ul class="kr-ul">' +
			'<li><b>完整備份</b>：全部學習資料、自訂規則、社群身分與好友。含私鑰，請自己保管，不要給別人。</li>' +
			'<li><b>分享給朋友</b>：CDN 網域驗證紀錄（只有網域名稱與驗證結果，不含查詢次數與時間）、台灣節點池（匯入的一方只當候選，本機驗證通過才使用）。上游評測與黑名單由每台機器自己判定，不放進分享檔。沒有身分、金鑰、統計與自訂規則。</li></ul>' +
			'<div class="tw-actions">' + K.btn('下載完整備份', 'export', { primary: true, arg: 'full' }) + K.btn('下載分享檔', 'export', { arg: 'share' }) +
			K.btn('匯入分享資料…', 'import', { arg: 'share', id: 'kuroshio-import-share' }) + K.btn('還原完整備份…', 'import', { arg: 'restore', id: 'kuroshio-import-restore' }) + '</div>' +
			'<p class="tw-small tw-muted">匯入分享資料只當候選，本機驗證通過才使用；還原完整備份會改到上游評測結果、汙染 DNS 黑名單、自訂過濾規則與社群身分（本機比較新的資料保留）。匯入時黑潮 DNS 會重新載入一次（幾秒，不改用業者 DNS）。黑潮 3.5.2 以前不分入口，照檔案的種類合併。</p>' +
			'<div id="kr-export-out" class="kr-out" role="status"></div>', { id: 'kuroshio-backup' }) +
			K.card('直接編輯設定檔', '<p class="tw-lead">熟悉 UCI 格式的話，可以在舊版頁面直接編輯整份設定檔（CR6608 的 RWFS 資料區也在那裡啟用）。網域、Token、DDNS、DoT／DoQ／DoH、對外開放、來源模式以這裡的表單為準，在設定檔裡改不會生效。</p>' +
				'<div class="tw-actions">' + U.button('開啟舊版頁面', { small: true, href: 'Advanced_kuroshio.asp' }) + '</div>');
	}
	function num(sec, k, l, dp, d, v) { return { k: sec + '.' + k, t: 'text', l: l, dp: dp, d: d, v: v || 'uint' }; }
	function flag(sec, k, l, dp, d) { return { k: sec + '.' + k, t: 'flag', l: l, def: K.def(dp) === false ? '0' : '1', d: d }; }
	K.page('advanced', {
		needDefaults: true,
		render: function () {
			if (!K.isPro()) return K.card('進階', '<p>這裡是上游、解析時間、測速、排程與評測的細部參數。為了避免誤改，請先切換到右上角的「專業」模式。</p>') + backupCard();
			var h = '<p class="tw-lead">空白欄位使用程式內建預設值（顯示在欄位裡）。</p>';
			h += K.card('上游 DNS', '<p class="tw-lead">格式：udp://IP、tcp://IP、tls://主機、https://主機/dns-query。每日評測會自動選出最佳組合，以下是固定參與與備援。</p>' + K.fields([
				{ k: 'upstream.pinned', t: 'list', l: '固定上游', d: '每次查詢都參與、不會被評測淘汰。不要填路由器自己。' },
				{ k: 'upstream.fallback', t: 'list', l: '備援', d: '固定與自動上游都失敗時才用。' },
				{ k: 'upstream.bootstrap', t: 'list', l: 'Bootstrap', v: 'ip', d: '解析 DoH / DoT 上游主機名稱用，只能填 IP。' },
				{ k: 'upstream.last_resort', t: 'list', l: '最後手段', d: '所有上游都沒回應時。' },
				num('upstream', 'auto_max', '自動上游最多幾台', 'upstream.autoMax'),
				{ k: 'upstream.auto_type', t: 'multi', l: '自動上游可用協定', def: K.def('upstream.autoTypes') || ['udp', 'doh', 'dot'], opts: [['udp', 'UDP'], ['doh', 'DoH'], ['dot', 'DoT']] },
				/* 3.5.0 F4 */
				flag('upstream', 'round_aware_failures', '上游成敗照整輪判斷', 'upstream.roundAwareFailures', '別的上游先答完、這台還沒回來就被取消的（來不及），也記下來：沒有延遲紀錄的不再永遠排第一，連續 8 次都來不及、而且沒成功過才算 1 次失敗。大家都答不出來的那一輪（網域本身壞掉、整台斷網）不算個別上游失敗；SERVFAIL 另外計。關掉＝3.4.x 的記法。'),
				/* 3.3.6 */
				flag('upstream', 'path_check', '路徑檢查', 'upstream.pathCheck', '啟動後、每 6 小時、網際網路變動時檢查路上有沒有人動手腳：一般 DNS 被接走（上游路由器、業者）、「不存在」被改成廣告頁、加密協定被擋、TLS 中途攔截、IPv6 能不能用。評測與上游選擇照結果調整。'),
				{ k: 'upstream.intercept_policy', t: 'select', l: '一般 DNS 被接走時', def: 'skip-plain', opts: [['skip-plain', '評測不測一般 DNS（建議）'], ['warn', '只提醒，照常測'], ['ignore', '不理會']], d: '路上有人把 53 埠接走時，一般 DNS 的答案其實都是攔截者給的。' },
				flag('upstream', 'chain', '自動串接上游的黑潮', 'upstream.chain', '前面的路由器也跑黑潮（3.4.0 起）時，直接問它並共用它的評測結果與 CDN 節點，這台不用再自己跑評測與 CDN 掃描（過濾清單由這台自己下載）。關閉 = 自己重做，重複使用網路。'),
				/* 3.4.3：只跟指定的那一台串接；3.4.4 起指紋不符就不串接、也不向它登記主機名稱 */
				{ k: 'upstream.chain_pin', t: 'text', l: '只串接這個指紋的上游', pro: 1, d: '空白 = 不限定。填上游黑潮狀態頁「這台的指紋」；大小寫、冒號、空格都可以。指紋不符時不串接、用自己的上游，也不會把這台的主機名稱登記給它。' },
				flag('upstream', 'allow_downstream', '提供資料給下游的黑潮', 'upstream.allowDownstream', '後面接的路由器也跑黑潮時，提供評測結果與 CDN 節點給它。關閉 = 下游自己重做評測與掃描。有啟用「繞過防護」清單時建議關閉。'),
				/* 3.3.6：kuroshio.sh 在路由器的 IPv6 關閉時一律帶 0（只改執行用的副本） */
				{ k: 'upstream.ipv6', t: 'select', l: '用 IPv6 連上游', def: 'auto', opts: [['auto', '自動'], ['1', '使用'], ['0', '不用']], d: '自動：依這台的 IPv6 路由判斷，連線遇到「沒有路由」會暫停 IPv6 10 分鐘。路由器的 IPv6 關閉時一律不用。' }
			]));
			h += K.card('解析行為', K.fields([
				num('resolver', 'timeout_ms', '上游逾時（毫秒）', 'resolver.timeoutMs'),
				num('resolver', 'collect_window_ms', '收集其他上游答案的時間（毫秒）', 'resolver.collectWindowMs', '第一個回應之後再等多久，用來合併 IP 測速。'),
				flag('resolver', 'fast_path', '先回第一個正常回應', 'resolver.fastPath'),
				num('resolver', 'fast_path_ttl', '快速回應的 TTL（秒）', 'resolver.fastPathTtl', '測速排序完成後，下一次查詢就拿到最佳 IP。'),
				flag('resolver', 'rank_ips', '合併所有上游 IP 並測速排序', 'resolver.rankIps'),
				num('resolver', 'max_ips', '每個回應最多幾個 IP', 'resolver.maxIps'),
				num('resolver', 'max_ttl', 'TTL 上限（秒）', 'resolver.maxTtl'),
				num('resolver', 'min_ttl', 'TTL 下限（秒）', 'resolver.minTtl'),
				num('resolver', 'negative_max_ttl', '不存在網域的 TTL 上限（秒）', 'resolver.negativeMaxTtl'),
				num('resolver', 'serve_stale_sec', '過期後仍可先回舊資料（秒）', 'resolver.serveStaleSec'),
				/* 3.7.0 */
				flag('resolver', 'prefetch', '快過期就預取', 'resolver.prefetch', '最近有人查、或很熱門的網域在過期前先在背景更新。關掉時不提早更新，過期的照樣先回舊資料、背景更新。'),
				num('resolver', 'prefetch_threshold_sec', '剩餘 TTL 低於幾秒就預取', 'resolver.prefetchThresholdSec'),
				num('resolver', 'prefetch_recent_sec', '最近幾秒內有人查才預取', 'resolver.prefetchRecentSec'),
				{ k: 'resolver.warm_rate', t: 'text', l: '開機預熱（每秒最多幾個）', ph: '自動', opts: [['auto', '自動'], ['0', '關閉'], ['5', '5'], ['10', '10'], ['20', '20']],
					v: function (v) { return v === 'auto' || (/^\d+$/.test(v) && +v <= 200) || '請填 auto（自動）、0（關閉）或 1～200 的整數'; }, d: '重開機後把上次常用的網域先查一遍。留空或 auto = 自動（依 CPU 核心數，5～20 個）、0 = 關閉，也可以自己填 1～200。從每秒 2 個開始，照每台上游的狀況加快或放慢。' },
				num('resolver', 'cache_max', '快取筆數上限', 'resolver.cacheMax', '留空 = 自動：依實體記憶體換算（實體記憶體的 8%，每筆約 600 bytes；4,000～100 萬筆）。實際大小再由記憶體控制依可用記憶體決定。'),
				flag('resolver', 'send_ecs', '對上游附帶 ECS（本機對外 IP 的 /24）', 'resolver.sendEcs'),
				flag('resolver', 'android_probe_fast', 'Android 私人 DNS 驗證查詢立即回覆', 'resolver.androidProbeFast'),
				/* 3.5.1 */
				flag('resolver', 'special_use', '特殊用途網域在本機回答', 'resolver.specialUse', 'RFC 6761：.invalid、.test、.onion、.example 直接回「不存在」，localhost 回本機位址，不問上游、不算進排行。區域網路網域轉給 dnsmasq 的照樣優先。'),
				/* 3.4.0 背景補問 */
				{ k: 'resolver.backfill', t: 'select', l: '背景補問', def: 'cdn', opts: [['cdn', 'CDN 相關與抽樣（建議）'], ['off', '不補問（3.3.7 的行為）']], d: '只同時問最快幾台上游時（同時問幾個上游有限制），CDN 相關的查詢與抽樣的查詢在回答之後，於背景再問這次沒問到的上游，合併節點與比對汙染。不增加回答的等待。' },
				num('resolver', 'backfill_sample', '非 CDN 查詢每幾次抽一次補問', 'resolver.backfillSample', '0 = 不抽樣（CDN 相關的照樣補問）。')
			]));
			h += K.card('IP 測速', '<p class="tw-lead">以 TCP 連線測量每個 IP 的延遲。</p>' + K.fields([
				num('iprank', 'port', '測速埠號', 'iprank.port', null, 'port'), num('iprank', 'timeout_ms', '逾時（毫秒）', 'iprank.timeoutMs'),
				num('iprank', 'ok_ttl_sec', '成功結果保留（秒）', 'iprank.okTtlSec'), num('iprank', 'fail_ttl_sec', '失敗結果保留（秒）', 'iprank.failTtlSec'),
				num('iprank', 'concurrency', '同時測速數', 'iprank.concurrency')
			]));
			h += K.card('排程工作（台北時間）', '<p class="tw-lead">到時間以獨立程序在背景執行，不影響 DNS 回應。路由器在排定時間沒開機，下次啟動會自動補跑。</p>' +
				K.fields([{ k: 'main.catchup_window', t: 'text', l: '補跑時段', ph: '01:00-06:00', d: '剛刷機、學習資料不見或很久沒跑時的補跑（DNS 評測、CDN 掃描等）只在這段時間進行，期間先用預設上游；排定時間與手動執行不受影響。空白 = 開機後幾分鐘就補跑。（黑潮 3.4.0 起）' }]) + K.grid({
				type: 'job', quick: 'enabled', empty: '設定檔裡沒有排程工作',
				title: function (s) { return JOBN[s.id] || s.id; },
				summary: function (s) {
					var at = K.uci.list(s.id, 'at'), wd = K.uci.list(s.id, 'weekday');
					return '<span class="tw-small tw-muted">' + esc((at.length ? at.join(', ') : '預設時間') + ' · ' + (wd.length ? wd.map(function (i) { return WEEKDAYS[+i]; }).join(' ') : '每天')) + '</span>';
				},
				cols: [
					{ k: 'enabled', t: 'flag', l: '啟用', def: '1' },
					{ k: 'at', t: 'list', l: '時間', v: 'hhmm', d: 'HH:MM，可以多個。' },
					{ k: 'weekday', t: 'multi', l: '星期', opts: WEEKDAYS.map(function (w, i) { return [String(i), w]; }), d: '都不選 = 每天' },
					{ k: 'start_delay_sec', t: 'text', l: '補跑延遲（秒）', v: 'uint' },
					{ k: 'timeout_min', t: 'text', l: '逾時（分鐘）', v: 'uint' }
				]
			}));
			h += K.card('每日 DNS 評測', K.fields([
				num('benchmark', 'concurrency', '同時測試數', 'benchmark.concurrency'), num('benchmark', 'timeout_ms', '逾時（毫秒）', 'benchmark.timeoutMs'),
				num('benchmark', 'max_timeouts', '容許逾時次數', 'benchmark.maxTimeouts'),
				num('benchmark', 'coverage_target', '涵蓋率目標', 'benchmark.coverageTarget', '0.97 = 97%。選出的上游合起來回過的（網域, 位址）占倖存候選合起來的比例到這個值就不再加；候選遍布各地、CDN 依地區給不同位址，通常先到台數上限。', 'ufloat'),
				/* 3.4.0 上游多樣性 */
				{ k: 'benchmark.coverage_region', t: 'select', l: '覆蓋上游的範圍', def: 'near', opts: [['near', '鄰近優先（建議）'], ['any', '不分遠近（3.3.7 的行為）']], d: '鄰近優先：選「覆蓋」上游時先選鄰近的（台灣、日本、香港、新加坡，或延遲低的任播上游），CDN 才比較會回亞洲的節點；還有名額才選其他的。' },
				/* 3.5.0 分級評測與惡意網站探測 */
				{ k: 'benchmark.tiers', t: 'select', l: '評測範圍', def: 'auto', opts: [['auto', '自動（依記憶體）'], ['a', '只用 A 級（B 級不測、不選）'], ['ab', '全部都測']], d: '預設名單分成 A 級（經營者明確的公共 DNS、電信商）與 B 級（品質都過、經營者看不出來）。只用 A 級：只測、只選 A 級與自己加的上游，B 級一個都不測，連前一天選上的 B 級也不用；介意 B 級的人選這個（A 級的經營者或類型不夠時只在 judge.log 寫明，不從 B 級補）。自動：記憶體小於 256 MB 時減量（A 級為主，B 級只測前一天選上的、補位最多 32 個與輪流探索 40 個，B 級仍可能選上），其他全部都測。' },
				{ k: 'benchmark.malware_probe', t: 'flag', l: '惡意網站探測', def: '1', d: '評測時用探測網域判出「有擋惡意網站的 DNS」，這類不選來用（不記可疑、不進黑名單）。探測網域是 probe.txt（手動指定，可以留空）加上從這台已下載的惡意類清單抽樣的。評測只做 DNS 查詢、不連線；但抽到的是還在活動的惡意網域，線路上的資安設備可能把這台記成「有裝置中毒」（每天十幾個查詢）。企業或學校網路建議關掉。' },
				{ k: 'benchmark.probe_sample', t: 'flag', l: '探測網域從已下載的清單抽樣', def: K.def('benchmark.probeSample') === false ? '0' : '1', dep: { 'benchmark.malware_probe': '1' }, d: '每次評測前從這台已經下載的惡意類過濾清單（本機副本）抽 60 個網域，先確認還解析得到（留最多 30 個），再跟 probe.txt 合併；有回答的至少 6 個、擋了一半以上才算有擋。TW165、TWNIC-RPZ、新註冊網域不抽。記憶體吃緊、清單停用中、沒有本機副本時這次不抽（不為了抽樣多下載）；小 Flash 存不下副本時，清單下載時順便抽 120 個存成幾 KB 的小檔（7 天重抽一次），評測用這份。關掉＝只用 probe.txt。' },
				num('benchmark', 'near_max_ms', '鄰近的延遲上限（毫秒）', 'benchmark.nearMaxMs', '最低延遲在這以內就算鄰近（不管國別）；台灣、日本、香港、新加坡的上游放寬到兩倍。'),
				num('benchmark', 'min_auto', '至少選幾台', 'benchmark.minAuto'), num('benchmark', 'max_avg_latency_ms', '平均延遲上限（毫秒）', 'benchmark.maxAvgLatencyMs'),
				num('benchmark', 'keep_days', '報表保留天數', 'benchmark.keepDays')
			]));
			h += K.card('CDN 網段掃描', K.fields([num('scan', 'samples_per_subnet', '每個 /24 抽樣幾個 IP', 'scan.samplesPerSubnet'), num('scan', 'concurrency', '同時連線數', 'scan.concurrency'),
				/* 3.5.0 */
				num('scan', 'max_per_sec', '每秒最多新連線', 'scan.maxPerSec', '每秒最多開始幾個探測；預設依 CPU 核心數（每核心 50，50～200），小記憶體減量時再減半。避免一秒上千條新連線塞滿連線追蹤表。'),
				num('scan', 'timeout_ms', '逾時（毫秒）', 'scan.timeoutMs')]));
			h += K.card('節點池建立', K.fields([num('pool', 'candidates_per_provider', '每家 CDN 候選 IP 數', 'pool.candidatesPerProvider'), num('pool', 'pool_size', '節點池大小', 'pool.poolSize'),
				num('pool', 'speed_top', '取前幾名測下載速度', 'pool.speedTop'), num('pool', 'speed_seconds', '每次下載測速秒數', 'pool.speedSeconds'),
				/* 3.5.0 */
				flag('pool', 'relative_speed', '測速用相對評分', 'pool.relativeSpeed', '節點慢不慢跟同一家其他節點比（低於中位數的一半才算慢），「幾乎一樣」的範圍依實際傳輸時間決定，速度分不出來的節點由延遲決定名次。關掉＝3.4.x：低於 1 MB/s 算慢、5% 以內才算一樣、直接比速度。')]));
			h += K.card('評測名單', '<p class="tw-lead">只放自己要加的；韌體附帶的預設名單會自動一起測，更新韌體時更新。</p>' +
				'<p class="tw-small tw-muted">存檔後不用重新啟動，下次每日評測時使用；檔案在 /etc/storage/kuroshio/benchmark/。</p>' +
				BENCH.map(function (f) {
					return '<div class="tw-field kr-wide"><span class="tw-field-label">' + esc(f[1]) + ' <small class="tw-muted">' + esc(f[0]) + '</small></span>' +
						K.fileArea('benchmark/' + f[0], { rows: 5, label: f[1], ph: '（沒有自己加的）' }) + '<div class="tw-help">' + esc(f[2]) + '</div></div>';
				}).join('') + '<p class="tw-small tw-muted">評測自動淘汰的 DNS（每一筆都實際驗證過）記在學習資料的 blacklist.txt，可以在「儀表板」的上游區塊查看。</p>');
			return h + backupCard();
		},
		hooks: { act: {
			/* op=backup-export（POST）→ 下載 /kuroshio_backup.kuroshio（下載後路由器端刪除） */
			export: function (kind) {
				var out = U.$('kr-export-out');
				out.textContent = '匯出中…';
				return K.api('backup-export', null, null, true, kind == 'share' ? '&q=share' : '').then(function (r) {
					if (!r || !r.ok) { out.textContent = ''; U.toast('匯出失敗：' + ((r && r.error) || ''), 'bad'); return; }
					var name = 'kuroshio-' + kind + '-' + K.time(Date.now(), 'date').replace(/-/g, '') + '.kuroshio';
					var a = document.createElement('a');
					a.href = '/kuroshio_backup.kuroshio'; a.download = name; a.style.display = 'none';
					document.body.appendChild(a); a.click();
					setTimeout(function () { a.remove(); }, 2000);
					out.textContent = '已下載 ' + name + '（' + Math.ceil((r.size || 0) / 1024) + ' KB）' + (kind == 'full' ? '。含私鑰，請自己保管。' : '');
				});
			},
			/*
			 * 匯入：上傳到 /kuroshio_import.cgi（httpd 檢查開頭是 zstd、最大 16 MB）→ kuroshio.sh 交給黑潮的
			 * /api/backup/import → 黑潮重新載入時合併，結果在 /api/backup/last-import（importedAt 跟送出前不同就是這次）
			 */
			'import': function (mode) {
				/* 3.5.3：mode 是使用者按的入口（share／restore）。還原完整備份先確認，再上傳到 /kuroshio_import.cgi-restore
				 * （httpd 依網址帶 mode=restore 給黑潮；POST 的網址查詢字串 httpd 不解析，所以放在路徑），其他一律是 share */
				mode = mode === 'restore' ? 'restore' : 'share';
				if (mode === 'restore') return U.dialog({ title: '還原完整備份', ok: '選擇檔案並還原', danger: true,
					body: '<p>完整還原會改到上游評測結果、汙染 DNS 黑名單、自訂過濾規則與社群身分（本機比較新的資料保留）。</p><p>只還原你自己匯出的完整備份；別人給的檔案請用「匯入分享資料」。</p>' }).then(function (y) { if (y) pick(); });
				pick();
				function pick() {
					var out = U.$('kr-export-out'), inp = document.createElement('input');
					inp.type = 'file'; inp.accept = '.kuroshio'; inp.style.display = 'none';
					document.body.appendChild(inp);
					inp.addEventListener('change', function () {
						var f = inp.files && inp.files[0];
						inp.remove();
						if (!f) return;
						if (f.size > 16 * 1048576) { U.toast('檔案太大（超過 16 MB）', 'bad'); return; }
						var prev = null, fd = new FormData();
						fd.append('file', f, f.name);
						out.textContent = '上傳中…（' + Math.ceil(f.size / 1024) + ' KB）';
						/* 先記下上一次匯入的時間（路由器與電腦的時鐘可能不同，不拿電腦的時間比） */
						K.view('/api/backup/last-import').then(function (li) { prev = (li && li.importedAt) || 0; })
							.then(function () { return fetch(mode === 'restore' ? '/kuroshio_import.cgi-restore' : '/kuroshio_import.cgi', { method: 'POST', credentials: 'same-origin', cache: 'no-store', headers: { 'X-TW-Request': '1' }, body: fd }); })
							.then(function (r) { return r.text(); })
							.then(function (t) { try { return JSON.parse(t); } catch (e) { return { ok: false, error: '回應格式錯誤' }; } },
								function (e) { return { ok: false, error: '連不到路由器：' + (e && e.message || e) }; })
							.then(function (r) {
								var res = r && r.ok && r.result;
								if (!res || res.ok === false) { out.textContent = ''; U.toast('匯入失敗：' + ((r && r.error) || (res && res.error) || ''), 'bad'); return; }
								var label = (res.preview && res.preview.kindLabel) || '備份';
								/* 3.5.3：完整還原會改到哪幾類（preview.restore.text，純文字） */
								var rs = res.preview && res.preview.restore && typeof res.preview.restore.text === 'string' ? res.preview.restore.text : '';
								out.textContent = '已收到' + label + '，黑潮 DNS 重新載入後合併…' + (rs ? '（' + rs + '）' : '');
								var tries = 0;
								(function wait() {
									K.view('/api/backup/last-import').then(function (li) {
										if (li && li.importedAt && li.importedAt !== prev) {
											var items = (li.items || []).map(function (i) {
												var n = [['added', '新增'], ['updated', '更新'], ['kept', '保留本機'], ['skipped', '略過']]
													.filter(function (k) { return i[k[0]]; }).map(function (k) { return k[1] + ' ' + K.fmtNum(i[k[0]]); });
												return (i.label || i.file) + (i.error ? '：失敗（' + i.error + '）' : (n.length ? '：' + n.join('、') : ''));
											});
											out.textContent = (li.ok === false ? '匯入有部分失敗：' : '匯入完成：') + (items.join('；') || label);
											U.toast(li.ok === false ? '匯入有部分失敗，詳細在下方' : '匯入完成', li.ok === false ? 'bad' : 'ok');
											return;
										}
										if (++tries > 30) { out.textContent = '已送出，但 60 秒內沒看到合併結果，請稍後看「日誌」'; return; }
										setTimeout(wait, 2000);
									});
								})();
							});
					});
					inp.click();
				}
			}
		} }
	});
})(KURO);
