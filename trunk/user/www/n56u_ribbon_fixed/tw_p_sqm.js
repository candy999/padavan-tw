/*
 * padavan-tw：封包排序（SQM）頁
 * 每個選項、每個值的說明都寫在 SQ_F（同一份內容也在 核心移植試編/SQM頁面選項說明.md）。
 * 設定存 nvram twq_*，套用走防火牆重建（rc 會執行 tw-sqm start，約 1 秒、不斷線）。
 * 狀態：/tw_api.asp?q=sqm（/tmp/twq/status.json）
 * 注意：httpd 會處理 .js 裡的範本標記，這個檔案不能出現「小於號＋百分比」或「小於號＋井字號」的連續字元。
 */
var SQ = { st: null };

/* type：opt＝選項卡、num＝數字、text＝文字。v：每個值的說明；lo／hi：調小／調大會怎樣 */
var SQ_F = {
	mode: { label: '模式', type: 'opt', def: '2', v: [
		{ val: '0', title: '關閉', desc: '完全不動，跟沒有 SQM 一樣。所有流量進同一個硬體佇列，先到先送。', cost: 'CPU 0' },
		{ val: '1', title: '只排序', desc: '互動流量（遊戲、通話、網頁點擊、ACK）走優先通道，大量傳輸（下載、更新、影片）走一般通道。沒有任何速率上限。線路不塞時感覺不出差別，塞的時候互動流量先走。', cost: 'CPU 約 1%；實測 519／527 Mbps，延遲跟關閉一樣' },
		{ val: '2', title: '排序＋自動介入', desc: '包含「只排序」，另外量延遲。線路塞車（延遲變高、流量又大）時，才暫時把那個方向壓在實際速率下方一點，讓優先通道有作用；延遲恢復就逐步放開，最後完全解除。', cost: '平常每 5 秒 1 個 ping；有負載時每秒 ping 全部目標（最多 4 個）' }
	] },
	threaded: { label: '多執行緒收包', type: 'opt', def: '1', v: [
		{ val: '1', title: '開：低延遲', desc: '有線網卡收到的封包交給獨立的處理執行緒，系統把它排到比較閒的 CPU0。原本處理收包的 CPU1 從約 70% 降到約 50%，封包排隊等處理的時間比較短。', cost: '實測：CPU 忙時延遲中位數較低（11～17 → 3～11 ms）；總 CPU 多約 7 個百分點、速率少約 2%' },
		{ val: '0', title: '關：最大速率', desc: '收包留在網卡中斷所在的 CPU1 直接處理，少一次執行緒切換，總 CPU 用量最低、速率最高。', cost: '實測：下載 500 Mbps、路由器忙碌 35～37%' }
	], note: '硬體 NAT 開著時，大部分封包不經過 CPU，兩種差別很小；只開 SFE 或有軟體整形時差別才明顯。差別主要在延遲中位數，95% 延遲兩種差不多。可以隨時切換，不會斷線。' },
	wifi: { label: 'Wi-Fi 也排序', type: 'opt', def: '1', v: [
		{ val: '1', title: '開', desc: 'Wi-Fi 裝置的上傳、下載也照類別進優先／一般通道（跟有線同一組硬體佇列）。下載另外在無線介面上讓小封包先送，並把小封包改成影音等級（WMM），在空中搶到比較前面的傳送機會。', cost: 'Wi-Fi 下載本來就經過 CPU，只多一個封包大小比對。實測（D3）滿載時延遲中位 16–22 ms（關：46–49 ms），速度 246–254 Mbps（關：228–234）' },
		{ val: '0', title: '關', desc: 'Wi-Fi 維持原樣，只有有線裝置排序。', cost: '' }
	], note: 'Wi-Fi 下載也經過硬體佇列，自動介入限速時會跟有線一起被管住；關掉時 Wi-Fi 下載會繞過上限。' },
	plan_down: { label: '申裝下載速率', type: 'num', unit: 'Mbps', min: 0, max: 1000, def: '0', only: 2,
		v: [{ val: '0', desc: '自動學習：記下最近觀察到的最高速率，每小時自動降 2%（不確定就用 0）' }, { val: '1～1000', desc: '用你填的數字，不學習' }],
		lo: '比實際低：介入後上限只會加回到這個數字，等於多了一個自己設的上限', hi: '比實際高：比較晚才判定「滿載」，介入變慢' },
	plan_up: { label: '申裝上傳速率', type: 'num', unit: 'Mbps', min: 0, max: 1000, def: '0', only: 2,
		v: [{ val: '0', desc: '自動學習（同上）' }, { val: '1～1000', desc: '用你填的數字' }], lo: '同下載', hi: '同下載' },
	down_mode: { label: '下載方向介入', type: 'opt', def: '1', only: 2, v: [
		{ val: '1', title: '介入', desc: '下載塞車時暫時限速，讓優先通道生效。', cost: '實測：限速時互動延遲從 18～39 ms 降到 3 ms' },
		{ val: '0', title: '不介入', desc: '下載塞車時不處理（排序照常）。', cost: '' }
	] },
	up_mode: { label: '上傳方向介入', type: 'opt', def: '0', only: 2, v: [
		{ val: '0', title: '不介入', desc: '只管下載方向；上傳照常排序，但不限速。', cost: '' },
		{ val: '1', title: '介入（不丟包）', desc: '上傳塞車時也暫時限速。其他裝置的互動流量可能受益；正在大量上傳的那台裝置自己會變慢很多（交換器叫它暫停，它自己的封包一起等）。', cost: '限上傳時，正在上傳的那台裝置自己的延遲會升到數百 ms（實測 309～621 ms）' }
	] },

	class_method: { label: '判斷方式', type: 'opt', def: 'avg', v: [
		{ val: 'avg', title: '看平均封包大小', desc: '看這條連線到目前為止、這個方向的平均封包大小。下載的資料方向平均約 1400 位元組，歸一般通道；同一條連線的 ACK 方向平均約 52～80，歸優先通道。比較不會被偶然的小封包騙。', cost: '會打開連線追蹤的位元組計數（nf_conntrack_acct），只對之後新建的連線有效' },
		{ val: 'len', title: '看單一封包大小', desc: '只看硬體接手那一刻的那個封包。大量下載碰巧在小封包時被接手，整條下載會被錯放進優先通道。', cost: '不用打開位元組計數；連線交給硬體之後就不會再重新判斷，判斷錯了要等這條連線結束' }
	] },
	small_len: { label: '小封包門檻', type: 'num', unit: '位元組', min: 64, max: 600, def: '256',
		v: [{ val: '64～128', desc: '很嚴格：只有純 ACK、ping、極小的遊戲封包算互動。漏掉的多，錯放的少' },
			{ val: '129～256', desc: '一般：ACK、SSH、大多數遊戲、語音通話（不含視訊）算互動' },
			{ val: '257～600', desc: '寬鬆：網頁的小請求、部分遊戲的大封包也算互動；大量傳輸被錯放的機會增加' }],
		note: 'Wi-Fi 下載的比對只能用 128／256／512，會取最接近的值。' },
	udp_rt_len: { label: 'UDP 即時流量門檻', type: 'num', unit: '位元組', min: 0, max: 1400, def: '0',
		v: [{ val: '0', desc: '關閉，UDP 跟其他流量用同一個小封包門檻' },
			{ val: '300～1400', desc: 'UDP（不含 443 埠，避開 QUIC 下載）平均封包在這個值以下就算互動。1200 可以抓到大多數視訊通話，但 BT 的 uTP 也是 UDP，可能被錯放進優先通道' }] },
	trust_dscp: { label: '信任裝置的優先標記（DSCP）', type: 'opt', def: '0', v: [
		{ val: '0', title: '不理會', desc: '只照封包大小、連接埠、裝置判斷。', cost: '' },
		{ val: '1', title: '信任', desc: '區網裝置送出的封包標了 EF、CS4～CS6、AF4x（遊戲主機、視訊會議軟體常用）就直接算互動。只看上傳方向；業者送進來的標記通常已經被清掉。', cost: '' }
	] },
	prio_ports: { label: '互動連接埠', type: 'text', def: '', ph: 'tcp:22,udp:3074,udp:27000-27100',
		v: [{ val: '空白', desc: '不指定' }, { val: '協定:埠 或 協定:起-迄', desc: '逗號分隔，最多 15 段。列在這裡的一律走優先通道，不看封包大小（用在上面判斷漏掉的程式）' }] },
	prio_ips: { label: '互動裝置', type: 'text', def: '', ph: '192.168.1.50',
		v: [{ val: '空白', desc: '不指定' }, { val: '區網 IP', desc: '逗號分隔，最多 8 個（IPv4、IPv6 都可以）。這些裝置的所有流量都走優先通道；注意它下載更新時也會走優先通道' }] },
	bulk_ports: { label: '背景連接埠', type: 'text', def: '', ph: 'tcp:6881-6889,udp:6881-6889',
		v: [{ val: '空白', desc: '不指定' }, { val: '協定:埠', desc: '格式同互動連接埠。順位最後（例如 BT、NAS 備份）；兩條通道時併入一般通道，只保證不會被誤判成互動。優先度高於上面所有判斷' }] },
	bulk_ips: { label: '背景裝置', type: 'text', def: '', ph: '192.168.1.20',
		v: [{ val: '空白', desc: '不指定' }, { val: '區網 IP', desc: '逗號分隔，最多 8 個。這些裝置的流量走背景通道' }] },

	classes: { label: '通道數', type: 'opt', def: '4', v: [
		{ val: '4', title: '四條通道', desc: '即時（ping、DNS、連線建立）＋互動＋一般＋背景。萬一有大量傳輸被錯放進互動通道，ping 和 DNS 還有自己的車道，量延遲的 ping 也不受影響。', cost: '' },
		{ val: '2', title: '兩條通道', desc: '優先（互動與即時合併）＋一般（其他全部）。', cost: '被錯放進優先通道的大量傳輸，會跟 ping、DNS 擠同一條通道' }
	] },
	prio_rate: { label: '互動通道保證頻寬', type: 'num', unit: 'Mbps', min: 1, max: 200, def: '30',
		v: [{ val: '1～10', desc: '只夠 ping、遊戲、語音；互動流量超過這個量時，超過的部分跟一般流量一起排隊' },
			{ val: '11～50', desc: '一般家用：遊戲、語音、視訊通話、網頁都夠' },
			{ val: '51～200', desc: '很寬；如果有大量傳輸被錯放進互動通道，它也一起拿到優先權，反而擠到真正的互動流量' }],
		note: '這是下限，不是上限：互動流量用不完的部分，一般通道照用。自動介入時會自動降成「當時上限的 30%」以內。' },
	top_rate: { label: '即時通道保證頻寬', type: 'num', unit: 'Mbps', min: 1, max: 50, def: '5', only4: 1,
		v: [{ val: '1～50', desc: '給 ping、DNS、連線建立。這類流量很小，通常 5 Mbps 就用不完' }] },
	bg_weight: { label: '背景通道權重', type: 'num', unit: '', min: 1, max: 8, def: '1', only4: 1,
		v: [{ val: '1', desc: '背景通道只分到約 1/9，一般流量一來就讓出去' }, { val: '2～7', desc: '介於中間' }, { val: '8', desc: '跟一般通道平分，等於沒有降級' }],
		note: '保證頻寬都分完之後，剩下的頻寬照權重分（其他通道固定 8）。' },

	cap_method: { label: '上限下在哪裡', type: 'opt', def: 'B', only: 2, v: [
		{ val: 'B', title: '只限一般通道', desc: '只壓一般和背景通道，互動、即時通道和路由器自己的封包完全不受上限影響。', cost: '實測：下載限 150 Mbps 時延遲 3／8 ms（中位／95%）' },
		{ val: 'A', title: '限整個方向', desc: '整個方向一起壓，互動通道靠保證頻寬先走。', cost: '實測：下載限 150 Mbps 時延遲 4／7 ms' }
	] },
	reflectors: { label: '量延遲的目標', type: 'text', def: 'gw 1.1.1.1 8.8.8.8 101.101.101.101', only: 2,
		v: [{ val: '1 個', desc: '最省，但那個目標自己變慢會被當成線路塞車' }, { val: '2～3 個', desc: '建議' }, { val: '4 個', desc: '更穩，有負載時每秒 4 個 ping' }],
		note: '空白分隔的 IPv4 位址；寫 gw 代表自動找業者閘道（換業者、重新撥號都會跟著變）。預設是業者閘道、Cloudflare（1.1.1.1）、Google（8.8.8.8）、TWNIC（101.101.101.101），不綁特定業者。每輪同時 ping 全部、取最快的；閒置時每 5 秒只 ping 一個。' },
	idle_interval: { label: '閒置量測間隔', type: 'num', unit: '秒', min: 2, max: 60, def: '5', only: 2,
		lo: '2～4：基準延遲更新快，ping 比較多', hi: '16～60：最安靜；業者換路由後要比較久才學到新的正常延遲' },
	rtt_samples: { label: '延遲取樣數', type: 'num', unit: '輪', min: 3, max: 15, def: '5', only: 2,
		lo: '3：反應快，偶發的一個慢封包比較容易造成誤判', hi: '8～15：很穩，但塞車要持續比較久才看得出來' },
	base_window: { label: '正常延遲的視窗', type: 'num', unit: '秒', min: 60, max: 3600, def: '600', only: 2,
		lo: '60～300：很快跟上路由變化；長時間有負載時基準容易被拉高', hi: '601～3600：很穩；業者換路由後要比較久才更新' },
	rtt_high: { label: '介入門檻', type: 'num', unit: 'ms', min: 5, max: 200, def: '20', only: 2,
		lo: '5～15：很敏感，稍微排隊就介入，介入次數多', hi: '41～200：只管嚴重塞車', note: '延遲比平常高出多少毫秒算「塞車」。16～40 是玩遊戲、通話會開始感覺到的程度。' },
	rtt_low: { label: '恢復門檻', type: 'num', unit: 'ms', min: 2, max: 100, def: '8', only: 2,
		lo: '2～5：要降得很低才算恢復，上限放開得慢', hi: '16～100：很快就算恢復，上限容易放開又收緊', note: '必須小於介入門檻；兩個門檻中間不動作，防止反覆開關。' },
	load_pct: { label: '滿載判斷', type: 'num', unit: '% 峰值', min: 20, max: 95, def: '70', only: 2,
		lo: '20～40：流量不大也會介入', hi: '71～95：接近跑滿才介入', note: '延遲高但流量不大，表示塞車不在這條線上（例如遠端伺服器慢），就不介入。' },
	min_load: { label: '最低負載', type: 'num', unit: 'Mbps', min: 1, max: 500, def: '20', only: 2,
		v: [{ val: '1～500', desc: '還沒學到峰值、也沒填申裝速率時，流量超過這個值才算有負載' }] },
	confirm_n: { label: '確認輪數', type: 'num', unit: '輪', min: 3, max: 20, def: '6', only: 2,
		lo: '3：約 3 秒就決定', hi: '20：間歇性塞車也抓得到，但要 20 秒才決定', note: '連續量 N 輪（每輪 1 秒），其中至少 K 輪偏高才介入。' },
	confirm_k: { label: '其中偏高幾輪', type: 'num', unit: '輪', min: 1, max: 20, def: '4', only: 2,
		lo: '接近 1：容易介入', hi: '等於確認輪數：要每一輪都偏高才介入' },
	ctl_interval: { label: '介入中調整間隔', type: 'num', unit: '秒', min: 1, max: 10, def: '2', only: 2,
		lo: '1：調得勤、收斂快，可能來回擺動', hi: '10：穩但收斂慢' },
	settle_sec: { label: '調整後觀察', type: 'num', unit: '秒', min: 1, max: 15, def: '3', only: 2,
		lo: '1：硬體佇列還沒排空就下判斷，容易壓過頭', hi: '15：慢但準' },
	step_down: { label: '每次往下壓', type: 'num', unit: '%', min: 3, max: 30, def: '5', only: 2,
		lo: '3～5：壓得溫和，盡量保住速率，延遲降得慢一點', hi: '15～30：延遲降得快，速率掉得多' },
	step_up: { label: '每次加回', type: 'num', unit: '% 峰值', min: 1, max: 20, def: '5', only: 2,
		lo: '1～3：速率回升慢', hi: '10～20：放得快，容易又塞回去' },
	up_hold: { label: '幾個正常週期才加回', type: 'num', unit: '週期', min: 1, max: 30, def: '3', only: 2,
		lo: '1：放得快', hi: '30：很保守' },
	floor_pct: { label: '最多壓到', type: 'num', unit: '% 峰值', min: 20, max: 95, def: '75', only: 2,
		lo: '20～40：可以壓得很深，適合業者常大幅降速的線路', hi: '76～95：最多只少一點速率；塞車很嚴重時可能壓不下來，會走到「放棄」',
		note: '不管延遲多高，上限最低只壓到峰值的這個比例。預設 75%：不會變成大瓶頸。' },
	floor_min: { label: '絕對下限', type: 'num', unit: 'Mbps', min: 1, max: 100, def: '5', only: 2,
		v: [{ val: '1～100', desc: '上限永遠不低於這個值' }] },
	min_hold: { label: '介入最短時間', type: 'num', unit: '秒', min: 5, max: 300, def: '10', only: 2,
		lo: '5：解除快，可能馬上又介入', hi: '300：塞車結束後還多限一陣子' },
	release_pct: { label: '沒需求的判斷', type: 'num', unit: '% 上限', min: 10, max: 90, def: '50', only: 2,
		lo: '10～30：要幾乎沒流量才解除', hi: '60～90：流量一降就解除', note: '實際速率低於上限的這個比例，算「不需要上限了」。' },
	release_sec: { label: '沒需求多久解除', type: 'num', unit: '秒', min: 5, max: 600, def: '15', only: 2,
		lo: '5：下載一停就解除', hi: '600：保留上限比較久' },
	giveup_sec: { label: '放棄等待', type: 'num', unit: '秒', min: 5, max: 120, def: '20', only: 2,
		lo: '5：很快放棄，不浪費速率', hi: '120：試比較久', note: '壓到下限延遲還是高，表示塞車不在這段（Wi-Fi、遠端、量測目標本身），就解除上限。' },
	lockout_min: { label: '放棄後暫停', type: 'num', unit: '分鐘', min: 1, max: 120, def: '15', only: 2,
		lo: '1：很快又試', hi: '120：放棄後安靜比較久' },
	max_per_hour: { label: '每小時最多介入', type: 'num', unit: '次', min: 1, max: 30, def: '6', only: 2,
		lo: '1：很少介入', hi: '30：線路不穩時頻繁介入' },
	fail_rounds: { label: '量不到幾輪算失聯', type: 'num', unit: '輪', min: 2, max: 10, def: '3', only: 2,
		lo: '2：很快判定失聯', hi: '10：容忍目標偶爾不回' },
	fail_hold: { label: '失聯時上限保留', type: 'num', unit: '秒', min: 0, max: 60, def: '10', only: 2,
		v: [{ val: '0', desc: '一量不到就立刻解除上限' }, { val: '1～60', desc: '介入中量不到時，上限最多保留這麼久，之後一律解除' }] }
};
var SQ_SECTIONS = [
	{ id: 'basic', title: '基本設定', keys: ['mode', 'threaded', 'wifi'] },
	{ id: 'rate', title: '速率管理', lead: '只有「排序＋自動介入」會用到。預設取向：低延遲、小封包優先、盡量跑滿速，最多只壓到峰值的 75%。', keys: ['plan_down', 'plan_up', 'down_mode', 'up_mode'] },
	{ id: 'cls', title: '流量分類', lead: '分類只看每條連線開頭的幾十個封包；硬體 NAT 接手後，整條連線固定在那條通道。', keys: ['class_method', 'small_len', 'udp_rt_len', 'trust_dscp', 'prio_ports', 'prio_ips', 'bulk_ports', 'bulk_ips'], fixed: 1 },
	{ id: 'q', title: '進階：排序', fold: 1, keys: ['classes', 'prio_rate', 'top_rate', 'bg_weight'] },
	{ id: 'auto', title: '進階：自動介入', fold: 1, lead: '這些設定決定什麼時候算塞車、要壓到多少、多久放開。不確定時維持預設值；線路平常延遲就會跳動的，可以把「介入門檻」調大，減少誤判。', keys: ['cap_method', 'reflectors', 'idle_interval', 'rtt_samples', 'base_window', 'rtt_high', 'rtt_low', 'load_pct', 'min_load', 'confirm_n', 'confirm_k', 'ctl_interval', 'settle_sec', 'step_down', 'step_up', 'up_hold', 'floor_pct', 'floor_min', 'min_hold', 'release_pct', 'release_sec', 'giveup_sec', 'lockout_min', 'max_per_hour', 'fail_rounds', 'fail_hold'] }
];

function sq_cur(k) { var v = NV['twq_' + k]; return v == null || v === '' ? SQ_F[k].def : TW.unent(v); }
function sq_vals(f) {
	var h = '';
	if (f.v && f.type != 'opt') h += '<ul class="sq-vals">' + f.v.map(function (x) { return '<li><b>' + TW.esc(x.val) + '</b>' + TW.esc(x.desc) + '</li>'; }).join('') + '</ul>';
	if (f.lo || f.hi) h += '<ul class="sq-vals">' + (f.lo ? '<li><b>調小</b>' + TW.esc(f.lo) + '</li>' : '') + (f.hi ? '<li><b>調大</b>' + TW.esc(f.hi) + '</li>' : '') + '</ul>';
	if (f.note) h += '<div class="tw-help">' + TW.esc(f.note) + '</div>';
	return h;
}
function sq_field(k) {
	var U = TW, f = SQ_F[k], cur = sq_cur(k), h = '<div class="sq-field" id="sq-f-' + k + '">';
	var defTxt = f.type == 'opt' ? (f.v.filter(function (x) { return x.val == f.def; })[0] || {}).title : (f.def === '' ? '空白' : f.def + (f.unit ? ' ' + f.unit : ''));
	h += '<div class="sq-head"><span class="tw-field-label">' + U.esc(f.label) + '</span><span class="tw-small tw-muted">預設：' + U.esc(defTxt) + (f.type == 'num' ? '；範圍 ' + f.min + '～' + f.max + (f.unit ? ' ' + U.esc(f.unit) : '') : '') + '</span></div>';
	if (f.type == 'opt') {
		h += '<div class="tw-options" role="group" aria-label="' + U.esc(f.label) + '">' + f.v.map(function (x) {
			return '<button type="button" class="tw-option" data-k="' + k + '" data-v="' + U.esc(x.val) + '" aria-pressed="' + (x.val == cur) + '" onclick="sq_pick(this)">' +
				'<span class="tw-option-title">' + U.esc(x.title) + (x.val == f.def ? ' ' + U.chip('info', '預設') : '') + '</span>' +
				'<span class="tw-option-desc">' + U.esc(x.desc) + '</span>' + (x.cost ? '<span class="tw-option-cost tw-muted">' + U.esc(x.cost) + '</span>' : '') + '</button>';
		}).join('') + '</div>';
	} else {
		h += '<div class="sq-input"><input type="' + (f.type == 'num' ? 'number' : 'text') + '" id="sq-' + k + '"' +
			(f.type == 'num' ? ' min="' + f.min + '" max="' + f.max + '" step="1" inputmode="numeric"' : ' maxlength="200"') +
			(f.ph ? ' placeholder="' + U.esc(f.ph) + '"' : '') + ' value="' + U.esc(cur) + '">' + (f.unit ? '<span class="tw-muted">' + U.esc(f.unit) + '</span>' : '') + '</div>';
	}
	return h + sq_vals(f) + '</div>';
}
function sq_section(s) {
	var U = TW, body = (s.lead ? '<p class="tw-lead">' + U.esc(s.lead) + '</p>' : '') + s.keys.map(sq_field).join('');
	if (s.fixed) body += '<div class="sq-field"><span class="tw-field-label">固定規則（不能改）</span><ul class="sq-vals">' +
		'<li><b>最優先</b>ping、DNS（53）、DoT（853）、NTP（123）、TCP 連線建立／結束；四條通道時走「即時」，兩條時走優先通道</li>' +
		'<li><b>路由器自己</b>往外送的封包（黑潮 DNS 查詢、量延遲的 ping）照上傳方向分類；往區網送的不分類</li>' +
		'<li><b>區網對區網</b>不分類（不經過這組佇列）</li></ul></div>';
	if (s.fold) return '<details class="tw-adv-box sq-fold" id="sq-s-' + s.id + '"' + (location.hash == '#adv' ? ' open' : '') + '><summary>' + U.esc(s.title) + '</summary><div class="tw-adv-body">' + body + '</div></details>';
	return U.card({ title: s.title, id: 'sq-s-' + s.id, body: body });
}

function page_init() {
	var U = TW;
	var h = U.pageHead({ title: '封包排序（SQM）', crumbs: [{ label: '流量管理' }, { label: '封包排序' }],
		sub: '調整封包的先後順序：遊戲、通話、網頁點擊這類小封包先走，大量下載照跑。平常不限速，也不額外丟包。' });
	if (NV.sw_mode == '3') { U.mount(h + U.stateBox('unavailable', 'AP 模式沒有網際網路連線，不需要封包排序')); return; }
	if (NV.hw_nat_mode == '0') h += '<div class="tw-note tw-s-warn" style="margin-bottom:16px">硬體 NAT 目前關閉，排序不會生效（只有硬體 NAT 轉送的連線才進硬體佇列）。到 <a href="Advanced_WAN_Content.asp">原始 WAN 設定</a> 打開。</div>';
	h += U.card({ title: '目前狀態', id: 'sq-status-card', bodyId: 'sq-status', body: U.stateBox('loading') });
	h += SQ_SECTIONS.map(sq_section).join('');
	h += '<div class="tw-actions sq-bar">' + U.button('套用', { primary: true, onclick: 'sq_apply()' }) + U.button('全部改回預設值', { ghost: true, onclick: 'sq_defaults()' }) + '</div>';
	U.mount(h);
	sq_dim();
	U.poll(sq_poll, 3000);
}
function sq_pick(b) {
	var k = b.getAttribute('data-k');
	var bs = document.querySelectorAll('.tw-option[data-k="' + k + '"]');
	for (var i = 0; i < bs.length; i++) bs[i].setAttribute('aria-pressed', bs[i] === b ? 'true' : 'false');
	if (k == 'mode' || k == 'classes') sq_dim();
}
function sq_get(k) {
	var f = SQ_F[k];
	if (f.type == 'opt') { var b = document.querySelector('.tw-option[data-k="' + k + '"][aria-pressed="true"]'); return b ? b.getAttribute('data-v') : f.def; }
	var el = TW.$('sq-' + k); return el ? String(el.value).trim() : f.def;
}
/* 用不到的選項變淡（例如模式 1 時，自動介入的參數） */
function sq_dim() {
	var mode = sq_get('mode'), cls = sq_get('classes');
	Object.keys(SQ_F).forEach(function (k) {
		var f = SQ_F[k], el = TW.$('sq-f-' + k); if (!el) return;
		var off = (k != 'mode' && mode == '0') || (f.only == 2 && mode != '2') || (!!f.only4 && cls != '4');
		el.classList.toggle('sq-off', !!off);
	});
}
function sq_apply() {
	var U = TW, fields = {}, bad = [], changed = 0;
	Object.keys(SQ_F).forEach(function (k) {
		var f = SQ_F[k], v = sq_get(k);
		if (f.type == 'num') {
			if (!/^\d+$/.test(v) || +v < f.min || +v > f.max) { bad.push(f.label + '（' + f.min + '～' + f.max + '）'); return; }
			if (k == 'udp_rt_len' && +v > 0 && +v < 300) { bad.push(f.label + '（0 或 300～1400）'); return; }
		}
		if (k == 'reflectors' && !/^(gw|\d{1,3}(\.\d{1,3}){3})( +(gw|\d{1,3}(\.\d{1,3}){3})){0,3}$/.test(v)) { bad.push(f.label + '（1～4 個 IPv4 或 gw，空白分隔）'); return; }
		if ((k == 'prio_ports' || k == 'bulk_ports') && v && !/^((tcp|udp):\d{1,5}(-\d{1,5})?)(,(tcp|udp):\d{1,5}(-\d{1,5})?){0,14}$/.test(v.replace(/\s+/g, ''))) { bad.push(f.label + '（例如 tcp:22,udp:27000-27100）'); return; }
		if ((k == 'prio_ips' || k == 'bulk_ips') && v && !/^[0-9a-fA-F:.]+(,[0-9a-fA-F:.]+){0,7}$/.test(v.replace(/\s+/g, ''))) { bad.push(f.label + '（IP，逗號分隔，最多 8 個）'); return; }
		if (k.indexOf('ports') > 0 || k.indexOf('ips') > 0) v = v.replace(/\s+/g, '');
		fields['twq_' + k] = v;
		if (v != sq_cur(k)) changed++;
	});
	if (+fields.twq_rtt_low >= +fields.twq_rtt_high) bad.push('恢復門檻要小於介入門檻');
	if (+fields.twq_confirm_k > +fields.twq_confirm_n) bad.push('「其中偏高幾輪」不能大於確認輪數');
	if (bad.length) { U.toast('請修正：' + bad.join('、'), 'bad'); return; }
	if (!changed) { U.toast('沒有變更'); return; }
	var imp = ['重新套用分類規則與硬體佇列約 1 秒，不會斷線', '已經在傳的連線會重新分類一次（瞬間改走 CPU，之後回到硬體）'];
	if (fields.twq_threaded != sq_cur('threaded')) imp.push('多執行緒收包改成「' + (fields.twq_threaded == '1' ? '開：低延遲' : '關：最大速率') + '」');
	U.apply({ sid: 'TwqConf;', fields: fields, title: '套用封包排序設定？', impacts: imp });
}
function sq_defaults() {
	Object.keys(SQ_F).forEach(function (k) {
		var f = SQ_F[k];
		if (f.type == 'opt') { var b = document.querySelector('.tw-option[data-k="' + k + '"][data-v="' + f.def + '"]'); if (b) sq_pick(b); }
		else { var el = TW.$('sq-' + k); if (el) el.value = f.def; }
	});
	sq_dim();
	TW.toast('已填回預設值，按「套用」才會生效');
}

/* ---------- 狀態 ---------- */
var SQ_STATE = {
	off: ['off', '關閉', '封包排序沒有啟用'],
	sort: ['ok', '排序中', '互動流量走優先通道；沒有速率上限'],
	normal: ['ok', '排序中，線路正常', '沒有速率上限；有塞車時才會自動介入'],
	confirm: ['warn', '確認中', '延遲變高、流量很大，確認幾秒是不是真的塞車'],
	control: ['warn', '自動介入中', '暫時壓住大量傳輸，讓互動流量先走；延遲恢復就放開'],
	unsupported: ['off', '這台不支援', '沒有硬體佇列（QDMA）']
};
function sq_mbps(k) { return k == null ? '--' : TW.num(k / 1000, k >= 100000 ? 0 : 1); }
function sq_poll() {
	return TW.api('sqm').then(function (r) { SQ.st = r; sq_status(r); });
}
function sq_status(r) {
	var U = TW;
	var g = U.guard(r, { warming: '剛套用，狀態幾秒後出現', unavailable: '這個韌體還沒有封包排序' });
	if (g) { U.set('sq-status', g); return; }
	var s = SQ_STATE[r.state] || ['unknown', r.state, ''];
	var sub = s[2];
	if (r.note == 'nowan') { s = ['bad', '沒有網際網路連線', '連線恢復後自動繼續']; sub = s[2]; }
	if (r.note == 'inactive') { s = ['warn', '未生效', '硬體排序被關閉（硬體 NAT 關了或模組重新載入），等防火牆重建後恢復']; sub = s[2]; }
	if (r.lock_s > 0) sub = '上次介入沒有改善（塞車不在這段），' + U.fmtDur(r.lock_s) + '後才會再試';
	var h = U.conclusion({ state: s[0], title: s[1], sub: U.esc(sub) });
	h += '<div class="tw-grid tw-grid-metrics" style="margin-top:12px">';
	if (r.mode == 2) {
		h += U.metric({ label: '延遲（目前／平常）', value: r.rtt_ms == null ? '--' : U.num(r.rtt_ms, 1), unit: 'ms', ref: '平常 ' + (r.base_ms == null ? '學習中' : U.num(r.base_ms, 1) + ' ms') + (r.delta_ms != null ? '，高出 ' + U.num(r.delta_ms, 1) + ' ms' : '') });
		h += U.metric({ label: '下載', value: sq_mbps(r.dn_kbps), unit: 'Mbps', ref: (r.cap_dn_kbps ? '上限 ' + sq_mbps(r.cap_dn_kbps) + ' Mbps' : '沒有上限') + '；峰值 ' + sq_mbps(r.peak_dn_kbps) });
		h += U.metric({ label: '上傳', value: sq_mbps(r.up_kbps), unit: 'Mbps', ref: (r.cap_up_kbps ? '上限 ' + sq_mbps(r.cap_up_kbps) + ' Mbps' : '沒有上限') + '；峰值 ' + sq_mbps(r.peak_up_kbps) });
	}
	var th = String(r.threaded) == 'Y' || String(r.threaded) == '1';
	h += U.metric({ label: '多執行緒收包', value: r.threaded == null || r.threaded === '' ? '不支援' : th ? '開' : '關', ref: th ? '低延遲' : '最大速率' });
	h += U.metric({ label: 'Wi-Fi 下載排序', value: { ok: '運作中', nomod: '韌體不支援', notc: '韌體不支援', off: '關' }[r.wifi] || '--', ref: r.wifi == 'ok' ? '小封包先送＋WMM 影音等級' : '' });
	h += '</div>';
	if (r.events && r.events.length) {
		var ACT = { cap: '開始介入', release: '解除', giveup: '放棄' }, DIR = { dn: '下載', up: '上傳', all: '全部' };
		h += '<h3 class="sq-sub">最近的介入紀錄</h3>' + U.timeline(r.events.slice().reverse().map(function (e) {
			return { ts: e.t, level: e.act == 'cap' ? 'warn' : 'ok', type: 'info',
				text: (DIR[e.dir] || e.dir) + ' ' + (ACT[e.act] || e.act) + '：' + e.why + (e.cap_kbps ? '（上限 ' + sq_mbps(e.cap_kbps) + ' Mbps）' : '') };
		}));
	} else if (r.mode == 2) h += '<div class="tw-small tw-muted" style="margin-top:10px">還沒有介入紀錄（紀錄只放在記憶體，重開機清掉）</div>';
	U.set('sq-status', h);
}
