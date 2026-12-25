![padavan-tw：為台灣網路打造的路由器韌體（Newifi D3、小米 CR6608）](docs/images/banner.jpg)

# padavan-tw

**為台灣網路環境打造的 Padavan 路由器韌體**，專門支援 **Newifi D3**、**小米 CR6608** 與**小米路由器 Mini**。

> **這是 `legacy/4.4` 分支（Linux 4.4）。** 2026-12 起新功能都在 [`main`](https://github.com/candy999/padavan-tw)（Linux 5.10，三台都支援），
> **這條分支持續維護**：三台的 4.4 版與 50 多個社群機型，**只修 bug、更新黑潮 DNS**（多台 AP 是例外，2026-12 帶了過來）。
> 兩個版本的差異（實測數字）與怎麼選，見 main 的 README「為什麼要換 5.10」與 [實測數據](https://github.com/candy999/padavan-tw/blob/main/docs/PERFORMANCE.md)。

Padavan 用的是聯發科原廠的閉源無線與硬體 NAT 驅動，長年以「刷了就不用管」的穩定度著稱。
padavan-tw 以目前仍持續維護的 [TurBoTse/padavan](https://github.com/TurBoTse/padavan) 為基底，
逐一檢視各家分支的修補，只留下穩定、安全、台灣用得到的部分，並重新做了完整的台灣中文介面。

## 為什麼選 padavan-tw 養老

| | padavan-tw 的做法 |
|---|---|
| **真正修好「有標示、沒作用」的功能** | 逐一實測後台標示的功能，修好切了沒作用、設定值寫錯的部分：802.11k/v 開關在網頁上切了沒作用、CR6608 的 802.11r 設定值錯誤、「硬體看門狗」要載入的模組這版核心根本沒有（等於沒開，現在系統卡死 60 秒真的會重開，D3 開機還會記下上次重開的原因）、硬體 NAT 選「只卸載有線」在 Wi-Fi 重啟後又被卸載 |
| **Wi-Fi 小封包掉包、延遲修好了** | 上游核心把硬體 NAT 表開到 16K，但硬體把送往 Wi-Fi 的封包交回 CPU 時，條目編號只帶得了 12 位元（最多 4096）：編號超過的連線被查成錯的條目、送到有線介面丟掉，Wi-Fi 裝置下載小檔案偶爾卡 14～60 秒。在轉送路徑加上計數器與追蹤記錄抓到原因後，改回 MTK 預設的 4K 並鎖死（選別的大小編譯會直接失敗）。D3 實測：修正前 228 次下載卡住 11 次，修正後 459 次 0 次；Wi-Fi 也走硬體 NAT、不佔 CPU（代價是有線同時加速的連線數 16K → 4K，家用足夠，超過的改走 CPU、不會斷） |
| **穩定優先** | 沿用 hanwckf 系列長期驗證過的閉源驅動與舊版硬體 NAT；不收實驗性驅動。D3、CR660x 的韌體預設 1000 MHz（檔名有 `-oc1000`，原廠 880 MHz），小米 Mini 是 620 MHz |
| **三台做到好，其他機型也能用** | 正式維護 Newifi D3、小米 CR6608、小米路由器 Mini，每次修改都會編譯這三台確認；其他 50 多個機型可以開 Issue 請求或自己一鍵編譯 |
| **真正的台灣中文** | 介面 2,037 條全部以英文原文重新翻譯成台灣網通用語，不是簡轉繁；同時修正簡中版本的大量錯譯（例如把「穿透」譯成「通道」、把「數據機」譯成「網卡」、單位與預設值寫錯等） |
| **台灣預設值** | 時區臺北、NTP 用國家時間與頻率標準實驗室、斷線偵測改用 HiNet 與 TWNIC，不再依賴中國的 DNS 與網站 |
| **乾淨** | 移除科學上網、廣告外掛、中國雲端服務、校園網認證、KMS 等與台灣網路無關的功能 |
| **補安全漏洞** | OpenSSH 從 9.7p1 升到 9.9p2（修補 regreSSHion 等漏洞）、miniupnpd 從 2.0 升到 2.3.7（CVE-2019-12107～12111、CallStranger）；其餘套件跟著 TurBoTse 的版本（OpenSSL 3.0、curl 8.21、dnsmasq 2.90） |
| **自動編譯** | GitHub Actions 每次修改都自動編譯三台的韌體；發布版附 SHA256 校驗 |
| **修補有紀錄** | 收了什麼、沒收什麼、為什麼，都寫在 [docs/PATCH-REVIEW.md](docs/PATCH-REVIEW.md) |

## 支援機型

### 正式維護

每次修改都會自動編譯，並發布 Release。三台都有實機驗證過；各版本驗到哪裡，寫在該版的發布說明。

| 機型 | 編譯名稱 | 晶片 | 無線 |
|---|---|---|---|
| Newifi D3（新路由 3、OpenWrt 稱 Newifi D2） | `NEWIFI3` | MT7621A | MT7603E 2.4G＋MT7612E 5G |
| 小米 CR6608（CR660x 系列） | `CR660x` | MT7621A | MT7905DAN＋MT7975DN（Wi-Fi 6 AX1800） |
| 小米路由器 Mini（要先有 Breed；沒有硬體 NAT；當 AP 用要 v4.4-2026.12.24.2 以後） | `MI-MINI` | MT7620A | 晶片內建 2.4G＋MT7612E 5G |

CR660x 的設定檔理論上也適用 CR6606、CR6609。

### 社群支援

以下機型沿用上游 TurBoTse/padavan 的設定檔，都能用本專案編譯，編譯時同樣套用台灣版設定
（台灣中文介面、移除無關功能、SFE 等）。
**維護者手邊沒有這些機器，沒有實機測試。** 需要的話請看下一節「請求支援」。

「台灣版預測」是依本專案的修改推測套用台灣版後的狀況（只讀設定檔，沒有編譯、沒有實機），每台的待確認點與怎麼改見 [docs/COMPAT.md](docs/COMPAT.md)。

「上游說明」是 TurBoTse README 對該設定檔的註記：**已實測**＝上游作者或提供者實機測試可用；**未實測**＝上游也沒有機器測試；空白＝上游沒有特別註記（多半是 hanwckf 時代就有的機型）。

| 編譯名稱 | 機型 | 上游說明 | 台灣版預測 |
|---|---|---|---|
| `360-T6M`、`360-T6M-PB` | 360 T6M（PB＝pb-boot 版） | 未實測 | 預期可用（有小差異） |
| `B70` | B70 | | 預期可用（有小差異） |
| `BELL-A040WQ` | Bell A040WQ | | 大致可用，要實測 |
| `C-Life-XG1` | C-Life XG1 | 未實測 | 預期可用（有小差異） |
| `DIR-878` | D-Link DIR-878 | | 大致可用，要實測 |
| `DIR-882` | D-Link DIR-882 | | 需要調整才能用 |
| `EA7500` | Linksys EA7500 | 未實測 | 大致可用，要實測 |
| `G-AX1800` | 富春江 G-AX1800（白色） | 已實測 | 預期可用（有小差異） |
| `G-AX1800-B` | 富春江 G-AX1800（黑色，網路孔配置與白色版不同） | 已實測 | 預期可用（有小差異） |
| `GHL` | GHL | 未實測 | 預期可用（有小差異） |
| `HAR-20S2U1` | HAR-20S2U1 | 未實測 | 預期可用（有小差異） |
| `JCG-836PRO` | JCG 836PRO | | 需要調整才能用 |
| `JCG-AC860M` | JCG AC860M | | 需要調整才能用 |
| `JCG-Q10Pro`、`JCG-Q10Pro-PB` | JCG Q10 Pro | 未實測 | 預期可用（有小差異） |
| `JCG-Q11Pro` | JCG Q11 Pro | 未實測 | 預期可用（有小差異） |
| `JCG-Q20`、`JCG-Q20-PB` | JCG Q20 | | 預期可用（有小差異） |
| `JCG-Y2` | JCG Y2 | | 需要調整才能用 |
| `JDCLOUD-RE-CP-02` | 京東雲無線寶 魯班（RE-CP-02） | 未實測 | 預期可用（有小差異） |
| `JDCLOUD-RE-SP-01B` | 京東雲 RE-SP-01B | 未實測 | 大致可用，要實測 |
| `K2P`、`K2P-USB`、`K2P-NANO` | 斐訊 K2P（USB 版、精簡版） | | 大致可用，要實測 |
| `KOMI-A8` | 康佳 KOMI A8 | 未實測 | 預期可用（有小差異） |
| `MI-4` | 小米路由器 4 | | 大致可用，要實測 |
| `MI-R3G` | 小米路由器 3G | | 預期可用 |
| `MI-R3P`、`MI-R3P-PB`、`MI-R3P-SPI` | 小米路由器 3 Pro | | 大致可用，要實測 |
| `MI-R4A` | 小米路由器 4A 千兆版 | 已實測 | 大致可用，要實測 |
| `MR2600` | MR2600 | | 需要調整才能用 |
| `MSG1500` | MSG1500 | | 大致可用，要實測 |
| `MSG1500-Z` | MSG1500-Z | 已實測 | 需要調整才能用 |
| `NETGEAR-BZV` | Netgear BZV | | 大致可用，要實測 |
| `NETGEAR-R6800` | Netgear R6800 | 未實測 | 大致可用，要實測 |
| `NETGEAR-R7450` | Netgear R7450 | 已實測 | 大致可用，要實測 |
| `NEWIFI` | Newifi（舊版設定，Newifi D3 請用 `NEWIFI3`） | | 預期可用（有小差異） |
| `QM-B1` | QM-B1 | 未實測 | 大致可用，要實測 |
| `R2100` | 小米 AC2100 | | 大致可用，要實測 |
| `RM2100` | Redmi AC2100 | | 大致可用，要實測 |
| `RT-AC85P` | ASUS RT-AC85P | | 大致可用，要實測 |
| `SIM-AX1800T` | SIM AX1800T | 未實測 | 預期可用（有小差異） |
| `TX1801` | TX1801 Plus | 未實測 | 預期可用（有小差異） |
| `WDR8620` | TP-Link WDR8620 | 未實測 | 需要調整才能用 |
| `WE410443-TC` | WE410443-TC | 未實測 | 不建議 |
| `WIA3300-10` | 西加雲杉 WIA3300-10 | 已實測 | 大致可用，要實測 |
| `WR1200JS` | WR1200JS | | 預期可用（有小差異） |
| `WRL18M4GD` | WRL18M4GD | 未實測 | 預期可用（有小差異） |
| `XY-C1` | XY-C1 | | 大致可用，要實測 |
| `ZTE-E8820S` | 中興 E8820S | | 預期可用 |
| `ZTE-E8820V2` | 中興 E8820 V2 | | 需要調整才能用 |
| `ZTT-RX6000` | 中天科技 RX6000（Wi-Fi 6 電信業者機） | 已實測 | 預期可用（有小差異） |

上游對 `NEWIFI3` 的註記是「部分來自 GH-X/padavan-4.4，不需要拆 C48 電容，上游未實測」；本專案已在 D3 實機驗證（有線網路與重開機另外修過，見 docs/ROADMAP.md A9、A10）。

### 請求支援

想在社群支援機型、或清單以外的機型上使用 padavan-tw，有兩種方式：

1. **開 Issue 請維護者協助**：到 [Issues](https://github.com/candy999/padavan-tw/issues/new/choose) 選「機型支援請求」，填寫機型與硬體資訊。
   維護者會幫你編譯並發布該機型的測試版 Release；你測試後回報結果，確認可用的機型會在表格裡標註。
   清單以外的新機型，需要有 Padavan 或 OpenWrt 的現成支援可以參考，請在 Issue 裡附上連結。
2. **自己編譯（不用等）**：
   1. 按右上角 **Fork** 複製本專案到你的帳號。
   2. 到你 Fork 的 **Actions** 頁面，第一次需要按「I understand my workflows, go ahead and enable them」。
   3. 選左邊的 **Build Firmware** → **Run workflow**，在「機型」選你的編譯名稱 → **Run workflow**。
   4. 大約 30–60 分鐘後，在該次執行的 **Artifacts** 下載 `.trx`（保留 14 天）。
   5. 想改功能，編輯 `trunk/configs/tw/<編譯名稱>.config`（新增檔案即可，會覆蓋共用設定），再執行一次。

> 社群支援機型的 Flash 空間差異很大，16 MB 的機型如果編譯失敗或韌體超過分割區大小，請在 Issue 裡提出，我們一起調整功能。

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
- IPTV：**中華電信 MOD 自動設定**（自動認出機上盒並記住，之後路由器重開、換孔都不用再設定；只轉送機上盒這一台，**插哪個 LAN 孔、接在交換器或 AP 後面都可以**（小米 CR660x、Newifi D3、小米 Mini）；網際網路頁的「MOD／IPTV 接法」卡片可手動選孔、設 VLAN 與群播）、msd_lite、xUPnPd、IGMP proxy（預設開；修正 igmpproxy 0.3 群組過期時當機）
- 管理：OpenSSH（含 SFTP）、ttyd 網頁終端機
- Newifi D3 另有 USB：Samba、FTP、NTFS／exFAT／ext4
- **手機 USB 線上網**（2026-12）：Android 手機插上 USB、打開「USB 網路共用」，在「網際網路 → 連線方式」選「手機 USB 線」。小米 Mini 接三星手機實測約 80 Mbps（5.10 與 4.4 相同）。
  - 線鬆掉再接上約 1 秒恢復，IP 不變；電腦上的連線保留，但單純在等資料的下載要等程式再送出封包才會繼續
  - 手機離開超過 20 秒（有插網路線時 5 秒）改用網路線；10 分鐘內斷 4 次以上會提醒換線
  - 接觸不良到核心不再辨識時，自動把 USB 孔斷電重開（小米 Mini 已實測；Newifi D3 有同樣的控制但還沒實測）
  - **限制**：拔線或 USB 孔斷電後，手機會變回「傳輸檔案」，要在手機重新打開分享；Android 開發人員選項的「預設 USB 設定」可以改成一插上就分享，手機通常要先解鎖（這項我們還沒實測）。無人看管的地方建議改用 Wi-Fi 熱點。不支援 iPhone

**刻意不包含**
- 科學上網（Shadowsocks、Xray、V2Ray、Trojan、sing-box 等）
- 廣告外掛（adbyby、AdGuardHome）：改由黑潮 DNS 負責過濾
- 中國服務（阿里 DDNS、ddnsto、阿里雲盤）、校園網認證、KMS 模擬器
- SQM／QoS（軟體 cake、硬體 QDMA 都不提供）：見下方「使用建議」

## 下載與刷機

1. 到 [Releases](https://github.com/candy999/padavan-tw/releases) 下載對應機型的 `.trx`，並用 `SHA256SUMS-*.txt` 核對檔案。
   D3 與 CR660x 的 CPU 用 1000 MHz（檔名有 `-oc1000`），小米 Mini 用 620 MHz，都只有一個版本。
   想試最新修改，可以到 [Actions](https://github.com/candy999/padavan-tw/actions) 下載 Artifacts（保留 14 天）。
2. 刷機：
   - **Newifi D3**：先刷 Breed，再從 Breed 網頁刷入 `.trx`。
   - **小米 CR6608**：要先解鎖 SSH 並刷入支援 Padavan 的 bootloader，步驟依原廠韌體版本而不同，請先查好再動手。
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

- **SQM／QoS 都不提供**：軟體 SQM（cake）在 MT7621 上負擔太大（PPPoE 約 400 Mbps 就到頂），已從韌體移除；硬體 QoS（QDMA）實測 CPU 負擔約 3 倍、延遲沒有改善，也已捨棄。
- **DFS 頻段（5 GHz 52–64、100–140）**：台灣規定要有雷達偵測，Padavan 沒有啟用。選單上會標示，自動選頻不會選到；手動選用請自行評估。
- **802.11k/v** 設定預設開（只是提供鄰近 AP 清單、建議切換，不會踢掉裝置）：小米 CR6608 的驅動本來就有 11k/v/r；Newifi D3 兩個頻段的 11k、11v 都是台灣版補編、修好的（5G 另外補了 Beacon Report 回報給漫遊中控）。**802.11r（快速漫遊）** 2026-11-20 起預設開（Wi-Fi 頁「多台 AP 與漫遊」可關）：換 AP、換頻段時省掉重新驗證；家裡每台 padavan-tw 同名同密碼時自動在同一個漫遊群組（Mobility Domain 由 SSID 算出）。少數舊裝置看到 802.11r 會連不上，請讓它們改連 **IoT 網路**（不宣告 k/v/r）。升級韌體不會改掉原本的設定，要開請到 Wi-Fi 頁打開。
- **AP 互助漫遊**（Wi-Fi 頁「多台 AP 與漫遊」）：預設「觀察」只記錄。改成「建議」後，支援 11k／11v 的手機會收到換 AP／換頻段的建議，手機可以不理會；不理會就退避，每台每天最多 6 次，每台 AP 每小時超過 12 次自動退回觀察。2.4G 與 5G 要同名同密碼才有效。規則與各晶片的支援見 [docs/ROAM-COOP.md](docs/ROAM-COOP.md)。
- **Wi-Fi 迴圈保護／急速連線**（診斷頁）：平常不用調整。某個 Wi-Fi 頻段收到其他裝置的 STP 封包（家裡有橋接器或中繼器）時，那個頻段會自動改回標準保護並寫進系統記錄。
- **中華電信 MOD**：機上盒直接接路由器的 LAN 孔即可，自動偵測預設開。第一次要等機上盒重新要位址（機上盒開機，約 1～2 分鐘後系統記錄會寫出偵測到哪個孔），或在網際網路頁手動選孔。記住機上盒之後：路由器重開會自己找回來、機上盒換孔會跟著換、MOD 孔改接別的裝置且機上盒 10 分鐘都不在時自動取消。不用專用孔：認出機上盒後只轉送它的封包，同一個孔、同一台交換器上的電腦照常上網（小米 CR660x、Newifi D3、小米 Mini；其他機型照舊設成專用孔）。CR6608 當主路由器、機上盒接在另一台後面實測連看 7.5 分鐘沒有掉包，同時滿載下載也沒有。市售網管型交換器如果直播沒畫面，要關掉它的 IGMP Snooping。
- **USB Wi-Fi 網卡**：部分網卡（例如 AIC8800）在 D3 上相容性不好：大量上傳時可能斷線；5G 單一連線下載很慢，多條連線正常。原因還在查。
- **2.4G 40 MHz**（v2026.12.01.3 起預設）：共存偵測沒有開，鄰近 AP 多時也不會退回 20 MHz——壅擠的環境硬擠還是比較快。自動選頻（開機與每天凌晨）只用頻段中間的 3＋7、4＋8、5＋9，不選 1＋5、2＋6 這類貼著頻段邊緣、比較容易被頻譜遮罩限制的組合。改回 20 MHz 在 2.4G 頻寬設定。
- **Linux 4.4 核心已停止官方維護。** 本韌體選擇閉源驅動的穩定度，代價是核心不再有上游安全更新。不建議把管理頁面或 SSH 開放到 WAN。Newifi D3 可以改用 main 分支的 5.10 版。

## 自行編譯

用 GitHub Actions（建議）：步驟見上方「請求支援 → 自己編譯」。推送 `v*` 標籤會自動發布 Release。

在自己的電腦（Ubuntu 24.04）：

```bash
sudo apt-get install -y bison flex gperf help2man libtool-bin texinfo python3-docutils autopoint gettext ccache autoconf automake liblzma-dev libltdl-dev liblzo2-dev
```

```bash
make NEWIFI3
```

```bash
make CR660x
```

第一次會自動下載預編好的 musl 工具鏈。韌體會出現在 `trunk/images/`。任何 `trunk/configs/templates/` 裡的機型都能用同樣方式編譯，例如 `make K2P`。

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
- [x] v4.4-2026.12.09：4.4 線第一版（只修 bug）：網頁與 rc 安全修正、NTFS／ipset 模組沒進韌體、iperf3 開關、黑潮資料目錄被分享；黑潮 DNS 3.6.3
- [x] v4.4-2026.12.10：修硬體 NAT 兩顆 CPU 同時綁定時條目混到別條連線（Wi-Fi 連線偶爾卡約 14 秒），同 5.10 的 v2026.12.10
- [x] v4.4-2026.12.11：修 D3 Wi-Fi 裝置大量下載中斷線時同頻段其他裝置卡 2～4 秒（5G、2.4G，同 5.10 的 v2026.12.11／v2026.12.11.2）、黑潮 DNS 3.6.4
- [ ] 小米 CR6608 實機測試
- [x] 社群機型相容度預測（[docs/COMPAT.md](docs/COMPAT.md)、`tools/compat/predict.py`）
- [ ] AP 互助漫遊：AP 在區網互相交換資訊，用 11k Beacon Report 比較、11v 只建議不踢；暫時掉到 2.4G 的手機建議回 5G（設計見 [docs/ROAM-COOP.md](docs/ROAM-COOP.md)）。程式已完成；D3＋手機實機（2026-11-21～22）兩個頻段都問得到 Beacon Report、手機會回 11v 建議，**多台 AP 實測還沒做**
- [ ] IoT 網路（取代「自適應 11r」，不用改驅動）：D3 實機確認 IoT 網路不宣告 11k／v／r；舊的 IoT 裝置過夜回歸還沒做
- ~~軟體 SQM、硬體 QoS~~：負擔太大或實測沒有改善，已捨棄

## 致謝與授權

本專案建立在許多人的成果上：Andy Padavan 的 [rt-n56u](https://gitlab.com/padavan/rt-n56u)、
[hanwckf](https://github.com/hanwckf/padavan-4.4)、[tsl0922](https://github.com/tsl0922/padavan)、
[TurBoTse](https://github.com/TurBoTse/padavan)、[vb1980](https://github.com/vb1980/padavan-4.4)、
[MeIsReallyBa](https://github.com/MeIsReallyBa/padavan-4.4)、padavanonly、[simonchen](https://github.com/simonchen/padavan-4.4)，
以及 [padavan-ng](https://gitlab.com/hadzhioglu/padavan-ng) 社群。

授權依各元件原本的授權（主要為 GPL-2.0），詳見 `trunk/License`。
