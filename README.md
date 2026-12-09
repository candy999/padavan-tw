![padavan-tw：為台灣網路打造的路由器韌體（Newifi D3、小米 CR6608）](docs/images/banner.jpg)

# padavan-tw

**為台灣網路環境打造的 Padavan 路由器韌體。** `main` 分支是 **Linux 5.10** 版，目前支援 **Newifi D3**；
**小米 CR6608** 與其他 50 多個機型請用 [`legacy/4.4`](https://github.com/candy999/padavan-tw/tree/legacy/4.4) 分支（Linux 4.4）。

Padavan 用的是聯發科原廠的閉源無線與硬體 NAT 驅動，長年以「刷了就不用管」的穩定度著稱。
padavan-tw 以目前仍持續維護的 [TurBoTse/padavan](https://github.com/TurBoTse/padavan) 為基底，
逐一檢視各家分支的修補，只留下穩定、安全、台灣用得到的部分，並重新做了完整的台灣中文介面。

## 兩條分支：Linux 5.10 與 4.4

| | `main` | [`legacy/4.4`](https://github.com/candy999/padavan-tw/tree/legacy/4.4) |
|---|---|---|
| 核心 | Linux 5.10.276 | Linux 4.4.198（聯發科原廠樹） |
| 機型 | Newifi D3 | Newifi D3、小米 CR6608，以及 50 多個社群機型 |
| 維護方式 | 新功能都在這裡 | 只修 bug、更新黑潮 DNS，不加新功能 |

兩條分支的驅動與後台是同一份程式碼，差在核心。

### 差異（Newifi D3 實測：同一台機器、同樣 1000 MHz）

| 項目 | 4.4 | 5.10 |
|---|---|---|
| 核心安全修正 | 上游 4.4 已在 2022 年停止維護；原廠樹停在 4.4.198，之後 100 多版的修正都沒有進來 | 5.10.276 是 kernel.org 的最後一版（2026-12 停止）；之後改收 [CIP](https://www.cip-project.org/) 專案的 5.10 修正（維護到 2031 年），一樣是補修補，不跳大版本 |
| 可用記憶體 | 447 MB | **508 MB**（多約 60 MB） |
| 硬體 NAT 有線速度（下載／上傳） | 474／517 Mbps | 478／502 Mbps（相同，差異在量測誤差內） |
| 全部走 CPU（關掉硬體 NAT 與 SFE） | 368／375 Mbps | 320／401 Mbps |
| 封包排序（SQM） | 沒有 | **硬體佇列排序＋塞車時自動介入**，有線與 Wi-Fi 都管；限速時遊戲、通話這類互動流量的延遲從 18～39 ms 降到 3 ms，CPU 約 1% |
| 硬體 NAT 讓 Wi-Fi 下載卡住 | 有同樣的程式錯誤，但預設設定（沒有 SQM、不清硬體 NAT 表）碰不到 | 修好兩個會讓整條連線停約 14 秒的問題：清表時壞格保護被清掉、綁定時硬體同時改寫同一個條目；48 小時長測中 4,000 多次小檔下載 0 次卡住 |
| ER35（MT7621 二級快取勘誤） | 原廠完整處理 | 不做（只搬一半的版本會當機）；資料正確性測試全部雜湊相符：路由器收檔 20/20、有線 8/8、Wi-Fi 4/4 |
| 2.4G 開機後啟動 | 9.8 秒 | 12.3 秒 |
| USB 隨身碟 NTFS | antfs（核心內） | NTFS-3G |
| 驗證時間 | 2026-11-20 起正式發布 | 2026-12 起試驗；第一個正式版等 48 小時長測通過才發布 |

**怎麼選：** Newifi D3 建議用 5.10（多 60 MB 記憶體、有 SQM、之後還有安全修正可收）；想用驗證時間最久的版本可以留在 4.4。其他機型目前只有 4.4，原因見下方「其他機型與 5.10」。

## 為什麼選 padavan-tw 養老

| | padavan-tw 的做法 |
|---|---|
| **真正修好「有標示、沒作用」的功能** | 逐一實測後台標示的功能，修好切了沒作用、設定值寫錯的部分：802.11k/v 開關在網頁上切了沒作用、CR6608 的 802.11r 設定值錯誤、「硬體看門狗」要載入的模組這版核心根本沒有（等於沒開，現在系統卡死 60 秒真的會重開，D3 開機還會記下上次重開的原因）、硬體 NAT 選「只卸載有線」在 Wi-Fi 重啟後又被卸載 |
| **Wi-Fi 小封包掉包、延遲修好了** | 上游核心把硬體 NAT 表開到 16K，但硬體把送往 Wi-Fi 的封包交回 CPU 時，條目編號只帶得了 12 位元（最多 4096）：編號超過的連線被查成錯的條目、送到有線介面丟掉，Wi-Fi 裝置下載小檔案偶爾卡 14～60 秒。在轉送路徑加上計數器與追蹤記錄抓到原因後，改回 MTK 預設的 4K 並鎖死（選別的大小編譯會直接失敗）。D3 實測：修正前 228 次下載卡住 11 次，修正後 459 次 0 次；Wi-Fi 也走硬體 NAT、不佔 CPU（代價是有線同時加速的連線數 16K → 4K，家用足夠，超過的改走 CPU、不會斷） |
| **穩定優先** | 沿用 hanwckf 系列長期驗證過的閉源驅動與舊版硬體 NAT；不收實驗性驅動、預設不超頻 |
| **一台做到好，其他機型也能用** | `main`（5.10）專心做 Newifi D3，每次修改都編譯、上實機驗證；小米 CR6608 與其他 50 多個機型在 `legacy/4.4` 分支照常編譯、修 bug、更新黑潮 DNS |
| **真正的台灣中文** | 介面 2,037 條全部以英文原文重新翻譯成台灣網通用語，不是簡轉繁；同時修正簡中版本的大量錯譯（例如把「穿透」譯成「通道」、把「數據機」譯成「網卡」、單位與預設值寫錯等） |
| **台灣預設值** | 時區臺北、NTP 用國家時間與頻率標準實驗室、斷線偵測改用 HiNet 與 TWNIC，不再依賴中國的 DNS 與網站 |
| **乾淨** | 移除科學上網、廣告外掛、中國雲端服務、校園網認證、KMS 等與台灣網路無關的功能 |
| **補安全漏洞** | OpenSSH 從 9.7p1 升到 9.9p2（修補 regreSSHion 等漏洞）、miniupnpd 從 2.0 升到 2.3.7（CVE-2019-12107～12111、CallStranger）；其餘套件跟著 TurBoTse 的版本（OpenSSL 3.0、curl 8.21、dnsmasq 2.90） |
| **自動編譯** | GitHub Actions 每次修改都自動編譯；發布版附 SHA256 校驗 |
| **修補有紀錄** | 收了什麼、沒收什麼、為什麼，都寫在 [docs/PATCH-REVIEW.md](docs/PATCH-REVIEW.md) |

## 支援機型

### 這個分支（Linux 5.10）

| 機型 | 編譯名稱 | 晶片 | 無線 |
|---|---|---|---|
| Newifi D3（新路由 3、OpenWrt 稱 Newifi D2） | `NEWIFI3-K510` | MT7621A | MT7603E 2.4G＋MT7612E 5G |

### 小米 CR6608 與社群機型

小米 CR6608（CR660x 系列）與 50 多個社群機型都在 [`legacy/4.4`](https://github.com/candy999/padavan-tw/tree/legacy/4.4) 分支：機型清單、相容度預測、請求支援與自己編譯的方法都寫在那邊的 README。

### 其他機型與 5.10

55 個機型全部是 MT7621，核心、有線網路、硬體 NAT 的移植成果都能共用；差在快閃記憶體與 Wi-Fi 晶片。照要補的工作可以分成四組：

| 組 | 快閃 | Wi-Fi 晶片 | 機型數 | 除了每台的裝置樹與實機測試，還要做的 |
|---|---|---|---|---|
| 1 | NOR | MT7603＋MT7612（同 Newifi D3） | 9 | 沒有（驅動都已移植） |
| 2 | NAND | MT7603＋MT7612 | 4 | NAND 驅動 |
| 3 | NOR 13 台、NAND 11 台 | MT7615（其中 3 台另有 MT7603） | 24 | MT7615 驅動；NAND 機型另加 NAND 驅動 |
| 4 | NAND 17 台、NOR 1 台 | MT7915（Wi-Fi 6，含小米 CR6608） | 18 | MT7915 驅動與 NAND 驅動 |

裝置樹描述每台的快閃分割、按鍵、燈號與網路孔，寫錯可能覆寫 Factory 分割裡每台獨有的 Wi-Fi 校準資料，所以每台都要有實機才能做。維護者手邊只有 Newifi D3。

## 功能

**包含**
- 有線：MT7621 硬體 NAT（HWNAT）、SFE 軟體加速、IPv6、fullcone NAT
- **Wi-Fi 穩定性**：Wi-Fi 重新啟動後立刻恢復連線（急速連線；原本 STP 要等 30 秒，裝置在這段時間連上會拿不到 IP）；修正 4.4 核心硬體 NAT 殘留標記讓 2.4G 被 STP 誤判成迴圈、中斷約 50 秒的問題（已回報上游）；修正硬體 NAT 卸載 Wi-Fi 時下載卡住（硬體 NAT 表 16K 但交回 CPU 的封包只帶得了 12 位元的條目編號，改回 4K）
- 硬體看門狗：系統卡死 60 秒自動重開（D3 的 32 MB Flash 改用 4-byte 專用指令，看門狗重開後能正常開機）；D3 開機時系統記錄寫出上次重開機的原因（正常重開、看門狗、核心當機或斷電），卡住前最後的核心訊息留在 `/tmp/kernel-last.log`
- 硬體 NAT 預設有線與 Wi-Fi 都卸載；有實測證據的穩定性設定鎖定（Greenfield 關、硬體看門狗開、連線追蹤上限不低於出廠值），後台不能改，被改掉的下次開機改回來
- Wi-Fi 出廠預設（D3 實測後定案）：5G 80 MHz、自動選頻（避開強的緊鄰頻道）、TxBurst 開、混合模式（關閉 Greenfield）；2.4G 40 MHz（只用頻段中間的 3＋7、4＋8、5＋9，不選靠近邊緣的組合）、TxBurst 開、Greenfield 關；每天凌晨 4 點起、Wi-Fi 閒置時自動重選頻道。從舊版升級時，還是舊預設（Greenfield 開）的機器會自動換成關閉（只做一次，系統記錄會寫出改了什麼）
- IPv6：接在另一台路由器後面、上一層沒有可分配的前綴時，區網自動改用 NAT66（可關閉）
- Wi-Fi 國家碼預設台灣（NCC）：頻道與功率**只標示、不鎖定**，DFS 頻段、非台灣頻段在選單上標示；自動選頻只選台灣免雷達偵測的頻道
- 無線：閉源驅動、Beamforming（TxBF，原廠有校正資料的機型才有）、802.11k/v/r（預設開，實際支援程度依機型，見下方說明）、AP 中繼自動重連
- 漫遊：**AP 互助漫遊**（`tw-roamd`）：家裡多台 padavan-tw 自動互相找到、交換頻段與裝置資訊；「建議」模式用 11k 請手機量附近的 AP，明顯比較好時用 11v 建議它換過去，暫時掉到 2.4G 的手機回來後建議回 5G；**永遠不踢人**（預設觀察模式，在 Wi-Fi 頁切換）
- **IoT 網路**：訪客網路那一格改成 `<家用名稱>_IoT`，不宣告 11k/v/r，給舊的智慧家電、出單機連；可選 2.4G／5G、同名、能不能連區網
- DNS：**[黑潮 DNS](https://github.com/candy999/kuroshio-dns)**（預設開啟，目前 3.6.3；見下方「黑潮 DNS」）
  - 找出台灣 CDN 節點、每天挑最快且沒汙染的上游、過濾廣告與詐騙網站
  - 串接模式預設開：前面還有一台跑黑潮的路由器時，共用它的評測結果與 CDN 節點
  - 選用：DoT／DoH／DoQ 加密 DNS、DDNS 與 Let's Encrypt 憑證（Cloudflare、DuckDNS、Dynu、deSEC）
  - 沒有回應時自動改用業者 DNS，恢復後自動切回
  - 選用「積極劫持」：區網裝置自己指定的 DNS（IPv4 與 IPv6）也轉回路由器過濾
- VPN：WireGuard（核心內建；後台顯示哪些裝置正在連線、最後連線時間與流量）、OpenVPN、L2TP／PPTP 伺服器
- IPTV：**中華電信 MOD 自動設定**（自動偵測機上盒接的 LAN 孔並設成 MOD 專用孔，記住機上盒，之後路由器重開、換孔都會自動跟著；網際網路頁的「MOD／IPTV 接法」卡片可手動選孔、設 VLAN 與群播）、msd_lite、xUPnPd、IGMP proxy（預設開；修正 igmpproxy 0.3 群組過期時當機）
- 管理：OpenSSH（含 SFTP）、ttyd 網頁終端機
- Newifi D3 另有 USB：Samba、FTP、NTFS／exFAT／ext4

**刻意不包含**
- 科學上網（Shadowsocks、Xray、V2Ray、Trojan、sing-box 等）
- 廣告外掛（adbyby、AdGuardHome）：改由黑潮 DNS 負責過濾
- 中國服務（阿里 DDNS、ddnsto、阿里雲盤）、校園網認證、KMS 模擬器
- 預設超頻（另外提供 `-oc1000` 超頻版，自行選用）

## 下載與刷機

1. 到 [Releases](https://github.com/candy999/padavan-tw/releases) 下載對應機型的 `.trx`，並用 `SHA256SUMS-*.txt` 核對檔案。
   每個機型有兩種：標準版（CPU 880 MHz）與檔名有 `-oc1000` 的超頻版（1000 MHz，CPU 快約 13%，關閉硬體 NAT 走軟體路徑時較有餘裕）。不確定就用標準版。
   想試最新修改，可以到 [Actions](https://github.com/candy999/padavan-tw/actions) 下載 Artifacts（保留 14 天）。
2. 刷機：
   - **Newifi D3**：先刷 Breed，再從 Breed 網頁刷入 `.trx`。
   - 已經在跑 Padavan 的機器：可以直接在「系統管理 → 韌體更新」更新。
3. 預設值：管理頁面 `http://192.168.2.1`，帳號密碼 `admin` / `admin`，Wi-Fi 密碼 `1234567890`。**第一次登入請立刻修改。**

> 刷機有變磚風險，請確認有救援方式（Breed、TTL 或編程器）再操作。

## 黑潮 DNS

韌體內建[黑潮 DNS](https://github.com/candy999/kuroshio-dns)，取代原本的 SmartDNS，作為 dnsmasq 的上游（DHCP 與區網主機名稱照常由 dnsmasq 處理）。在後台「網際網路 → 黑潮 DNS」管理。

- **後台**：跟黑潮官方的 OpenWrt（LuCI）介面同步移植，簡易／專業兩種模式
  - 狀態：今天的查詢與攔截、拉回台灣的 CDN 連線、發現、資料新鮮度、這條線到得了哪些台灣機房、上游與評測範圍、排程工作
  - 儀表板：直接使用黑潮附的儀表板（查詢量、加速成效、上游、CDN 節點池與網域資料庫）
  - 設定：基本設定、連線來源、廣告過濾、CDN 台灣節點（含 3.5.2 的「積極台灣節點」：IPv6 換不到台灣節點時先讓裝置走 IPv4 的台灣節點）、社群、進階（全部欄位與 LuCI 版一致）
  - 日誌：黑潮的系統日誌，以及只放在記憶體、最長 60 分鐘的查詢紀錄
- **網域與憑證**（設定頁「網域與憑證」）：DNS 業者可選 Cloudflare、DuckDNS、Dynu、deSEC，頁面附申請步驟；網域跟業者對不上時（例如 DuckDNS 只能用 `*.duckdns.org`）存檔前就擋下。憑證到期前三分之一自動續期，網域改了會重新申請
- **接管方式**（設定頁「服務」）：預設「dnsmasq 上游」只回答問路由器的查詢。改成「積極劫持」後：
  - IPv4：DHCP 發路由器當 DNS，裝置自己指定的 DNS（例如 8.8.8.8）在防火牆轉回路由器
  - IPv6：路由器的區網多一個固定的 ULA 位址（`fd` 開頭，由 MAC 算出），RA 與 DHCPv6 發它當 DNS，裝置自己指定的 IPv6 DNS 也轉到它。用 ULA 是因為業者發的前綴會變，ULA 不會。改回「dnsmasq 上游」後位址留到重新開機：裝置記住的 IPv6 DNS（Windows 最久記一天）照樣查得到
  - 查詢一律經 dnsmasq 再到黑潮，黑潮停掉時照樣改用業者 DNS，不會斷網
  - 加密 DNS（DoH、DoT、Private Relay）攔不到；這跟 OpenWrt 版一樣
- **負載保護**（韌體這邊做的）：
  - 黑潮放在獨立的記憶體 cgroup，上限是實體記憶體的 80%（nvram `kuroshio_mem_limit` 可以調）：記憶體真的不夠時只回收或重啟黑潮，不會拖垮整台
  - 看門狗的優先權比黑潮高：整台很忙時照樣切得到業者 DNS
  - dnsmasq 同時轉送的查詢上限 512（原本 150，黑潮一慢就頂滿）
  - 256 MB 以上的機型，連線追蹤上限預設 65,536（每秒大量新網域時 32,768 會滿）
- **學習資料**：存在 Flash 的獨立分割區（D3）或 RWFS，寫入有每日上限；更新韌體或斷電前，可以在狀態頁按「立即儲存學習資料」
- **每天的背景工作**（台北時間）：04:10 評測上游、05:30 重建台灣節點池，每週日更新 CDN 官方範圍與網段分類；路由器在那時沒開機的話，開機後自動補跑（可以在「進階」指定只在某段時間補跑）

## 使用建議

- **SQM（封包排序）**：用 MT7621 的硬體佇列（QDMA）排序，不用軟體 cake（cake 在 MT7621 上雙向同時滿載合計只剩約 430 Mbps）。預設「排序＋自動介入」：線路不塞時只排序、不限速；量到延遲變高才往下壓速率，最多壓到峰值的 75%，只壓下載方向。每個選項的說明與實測在 SQM 設定頁。
- **DFS 頻段（5 GHz 52–64、100–140）**：台灣規定要有雷達偵測，Padavan 沒有啟用。選單上會標示，自動選頻不會選到；手動選用請自行評估。
- **802.11k/v** 設定預設開（只是提供鄰近 AP 清單、建議切換，不會踢掉裝置）：小米 CR6608 的驅動本來就有 11k/v/r；Newifi D3 兩個頻段的 11k、11v 都是台灣版補編、修好的（5G 另外補了 Beacon Report 回報給漫遊中控）。**802.11r（快速漫遊）** 2026-11-20 起預設開（Wi-Fi 頁「多台 AP 與漫遊」可關）：換 AP、換頻段時省掉重新驗證；家裡每台 padavan-tw 同名同密碼時自動在同一個漫遊群組（Mobility Domain 由 SSID 算出）。少數舊裝置看到 802.11r 會連不上，請讓它們改連 **IoT 網路**（不宣告 k/v/r）。升級韌體不會改掉原本的設定，要開請到 Wi-Fi 頁打開。
- **AP 互助漫遊**（Wi-Fi 頁「多台 AP 與漫遊」）：預設「觀察」只記錄。改成「建議」後，支援 11k／11v 的手機會收到換 AP／換頻段的建議，手機可以不理會；不理會就退避，每台每天最多 6 次，每台 AP 每小時超過 12 次自動退回觀察。2.4G 與 5G 要同名同密碼才有效。規則與各晶片的支援見 [docs/ROAM-COOP.md](docs/ROAM-COOP.md)。
- **Wi-Fi 迴圈保護／急速連線**（診斷頁）：平常不用調整。某個 Wi-Fi 頻段收到其他裝置的 STP 封包（家裡有橋接器或中繼器）時，那個頻段會自動改回標準保護並寫進系統記錄。
- **中華電信 MOD**：機上盒直接接路由器的 LAN 孔即可，自動偵測預設開。第一次要等機上盒重新要位址（機上盒開機，約 1～2 分鐘後系統記錄會寫出偵測到哪個孔），或在網際網路頁手動選孔。記住機上盒之後：路由器重開會自己找回來、機上盒換孔會跟著換、MOD 孔改接別的裝置且機上盒 10 分鐘都不在時自動取消。
- **USB Wi-Fi 網卡**：部分網卡（例如 AIC8800）在 D3 上相容性不好：大量上傳時可能斷線；5G 單一連線下載很慢，多條連線正常。原因還在查。
- **2.4G 40 MHz**（v2026.12.01.3 起預設）：共存偵測沒有開，鄰近 AP 多時也不會退回 20 MHz——壅擠的環境硬擠還是比較快。自動選頻（開機與每天凌晨）只用頻段中間的 3＋7、4＋8、5＋9，不選 1＋5、2＋6 這類貼著頻段邊緣、比較容易被頻譜遮罩限制的組合。改回 20 MHz 在 2.4G 頻寬設定。
- **核心安全更新**：5.10 的 kernel.org 維護已在 2026-12 結束，之後的安全修正改從 CIP 的 5.10 取得。不論哪個版本，都不建議把管理頁面或 SSH 開放到 WAN。

## 自行編譯

用 GitHub Actions（建議）：按右上角 **Fork**，到你 Fork 的 **Actions** 頁面啟用 workflow，選 **Firmware 5.10** → **Run workflow**，大約一小時後在該次執行的 **Artifacts** 下載 `.trx`（保留 14 天）。

在自己的電腦（Ubuntu 24.04）：

```bash
sudo apt-get install -y bison flex gperf help2man libtool-bin texinfo python3-docutils autopoint gettext ccache autoconf automake liblzma-dev libltdl-dev liblzo2-dev
```

5.10 另外要這幾個套件：

```bash
sudo apt-get install -y bc libssl-dev libelf-dev kmod pkg-config libgcrypt20-dev
```

先組出 5.10 核心樹（下載 kernel.org 5.10.276 與 OpenWrt 的 MT7621 補丁，再放入 padavan 的驅動），再編韌體：

```bash
MODE=prepare bash tools/kernel-510/build.sh
```

```bash
make NEWIFI3-K510
```

要超頻版就加 `OC=1000`。第一次會自動下載預編好的 musl 工具鏈。韌體會出現在 `trunk/images/`。4.4 的機型（`make CR660x`、`make K2P` 等）請到 `legacy/4.4` 分支編譯。

設定檔的組合方式：

1. `trunk/configs/templates/<機型>.config`：上游的機型設定，**保持不改**，方便之後同步 TurBoTse
2. `trunk/configs/tw/common.config`：台灣版共用設定（所有機型都套用）
3. `trunk/configs/tw/<機型>.config`：機型專屬調整（有才套用）

後面的值會覆蓋前面的值。要調整功能，改第 2 或第 3 個檔案裡的 `CONFIG_FIRMWARE_INCLUDE_*`。

## 路線圖

完整計畫見 [docs/ROADMAP.md](docs/ROADMAP.md)。重點：

- [x] 以 TurBoTse/padavan 為基底，檢視 hanwckf、MeIsReallyBa、vb1980、simonchen 的修補
- [x] 台灣中文介面、台灣預設值、移除無關功能
- [x] OpenSSH 安全更新、修正 KVR bug、自動編譯（標準版與 OC 1000 版）
- [x] 新後台框架：全站 RWD、亮暗色、手機表格卡片化
- [x] 總覽儀表板、網路診斷、裝置詳情（24 小時訊號、斷線、漫遊紀錄）；總覽與網際網路頁顯示黑潮 DNS 的統計與憑證到期日，診斷頁有延遲掉包與事件時間軸
- [x] 整合[黑潮 DNS](https://github.com/candy999/kuroshio-dns)（取代 SmartDNS，D3 實機驗證）
- [x] Wi-Fi 國家碼改為台灣（只標示、不鎖定）
- [x] Wi-Fi 穩定性：修正 2.4G 被 STP 誤判成迴圈（4.4 核心硬體 NAT 殘留標記）、Wi-Fi 重啟後急速連線、igmpproxy 當機、自動 NAT66
- [x] 中華電信 MOD：自動偵測機上盒孔、網際網路頁 MOD／IPTV 設定
- [x] miniupnpd 2.3.7、5G／2.4G 出廠預設值實測定案
- [x] 第一個正式版 v2026.11.20；v2026.11.22（黑潮 DNS 3.4.4、AP 互助漫遊、連不出去時自動重新連線）；v2026.11.23（整晚壓測後的修正：開機 dnsmasq、每日選頻不再每天斷線、Wi-Fi 出廠預設與升級遷移、後台接上黑潮統計）；v2026.11.24（黑潮 DNS 3.5.0、安全修正、後台全頁巡查）
- [x] 黑潮 DNS 壓測後的韌體修正：記憶體 cgroup 與看門狗優先權、dnsmasq 同時轉送上限 512、256 MB 以上機型連線追蹤上限 65,536
- [x] v2026.11.27：黑潮 DNS 3.5.1（後台跟上 3.5.1 的發現、資料新鮮度、線路、查詢紀錄與新增的設定欄位）、壓測後的負載保護
- [x] v2026.12.01.2：修正 Wi-Fi 下載卡住的根本原因（硬體 NAT 表改回 4K）、硬體看門狗、D3 Flash 4-byte 指令、待機記錄整理
- [x] v2026.12.01.3：硬體 NAT 預設改回有線與 Wi-Fi 都卸載、2.4G 預設 40 MHz；Greenfield 關、硬體看門狗開、連線追蹤上限鎖定
- [x] v2026.12.01.4：黑潮 DNS 3.5.2（積極台灣節點）；每日選頻後把裝置請回 5G、2.4G 40 MHz 也做每日選頻；開機時 dnsmasq 不再失敗一次；硬體 NAT 保活判斷修正；D3 記下上次重開機原因
- [x] v2026.12.01.5：2.4G 40 MHz 不選靠近頻段邊緣的頻道（只用 3＋7、4＋8、5＋9）
- [x] v2026.12.01.6：黑潮 DNS 3.5.3（安全修正：外來文字當純文字、串接金鑰換了要確認、公開詳細頁隨機網址、匯入分成分享與還原兩個入口）
- [x] v2026.12.02：修 5G 驅動收到沒附 beacon 內容的 Beacon Report 會核心當機（D3 長測實際遇到），Beacon Report 格式不對時不讀出界；每日選頻掃描 5G 時掉到 2.4G 的裝置掃完請回 5G
- [x] v2026.12.05：黑潮 DNS 3.6.2；DDNS 與憑證支援 DuckDNS、Dynu、deSEC；黑潮「積極劫持」接管方式（IPv4＋IPv6，IPv6 用 ULA）
- [x] v2026.12.05.2：積極劫持改回「dnsmasq 上游」後 ULA 留到重新開機（裝置記住的 IPv6 DNS 照樣查得到）
- [x] v2026.12.09：第一個 Linux 5.10 版（Newifi D3）：SQM、硬體 NAT 讓 Wi-Fi 下載卡住的兩個修正、網頁與 rc 安全修正、黑潮 DNS 3.6.3
- [ ] 小米 CR6608 實機測試（legacy/4.4）
- [x] 社群機型相容度預測（[docs/COMPAT.md](docs/COMPAT.md)、`tools/compat/predict.py`）
- [ ] AP 互助漫遊：AP 在區網互相交換資訊，用 11k Beacon Report 比較、11v 只建議不踢；暫時掉到 2.4G 的手機建議回 5G（設計見 [docs/ROAM-COOP.md](docs/ROAM-COOP.md)）。程式已完成；D3＋手機實機（2026-11-21～22）兩個頻段都問得到 Beacon Report、手機會回 11v 建議，**多台 AP 實測還沒做**
- [ ] IoT 網路（取代「自適應 11r」，不用改驅動）：D3 實機確認 IoT 網路不宣告 11k／v／r；舊的 IoT 裝置過夜回歸還沒做
- [x] Linux 5.10 核心（Newifi D3）：原廠驅動加版本相容層，4.4 與 5.10 用同一份程式碼
- [x] SQM：硬體佇列排序＋延遲感知自動介入（5.10），Wi-Fi 上傳下載都經硬體佇列
- [ ] 5.10 第一個正式版（48 小時長測通過後）
- [ ] 5.10 改收 CIP 5.10 的安全修正

## 致謝與授權

本專案建立在許多人的成果上：Andy Padavan 的 [rt-n56u](https://gitlab.com/padavan/rt-n56u)、
[hanwckf](https://github.com/hanwckf/padavan-4.4)、[tsl0922](https://github.com/tsl0922/padavan)、
[TurBoTse](https://github.com/TurBoTse/padavan)、[vb1980](https://github.com/vb1980/padavan-4.4)、
[MeIsReallyBa](https://github.com/MeIsReallyBa/padavan-4.4)、padavanonly、[simonchen](https://github.com/simonchen/padavan-4.4)，
以及 [padavan-ng](https://gitlab.com/hadzhioglu/padavan-ng) 社群。

授權依各元件原本的授權（主要為 GPL-2.0），詳見 `trunk/License`。
