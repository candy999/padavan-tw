![padavan-tw：為台灣網路打造的路由器韌體（Newifi D3、小米 CR6608）](docs/images/banner.jpg)

# padavan-tw

**為台灣網路打造的路由器韌體：刷了就不用管。**

- 🧭 **看得懂的後台**：台灣用語、手機好操作，一眼看出網路哪一段出問題
- 🌊 **黑潮 DNS 內建**：連到台灣的 CDN 節點、擋廣告與詐騙網站
- 🎮 **封包排序（SQM）**：有人在大量下載，遊戲、視訊照樣順
- 🛡️ **穩定優先**：修改先在實機測過才發布；哪一台驗到哪裡，寫在每版的發布說明

[**⬇ 下載最新版**](https://github.com/candy999/padavan-tw/releases/latest) · [刷機步驟](docs/INSTALL.md) · [所有截圖](docs/SCREENSHOTS.md) · [全部功能](docs/FEATURES.md)

<table>
<tr>
<td width="72%"><img src="docs/images/ui/home-desktop.png" alt="總覽（電腦版）"></td>
<td width="28%"><img src="docs/images/ui/home-mobile.png" alt="總覽（手機版）"></td>
</tr>
<tr>
<td align="center">電腦版</td>
<td align="center">手機版</td>
</tr>
</table>

<sub>截圖為示範資料。</sub>

## 我該用哪一版？

| 你的路由器 | 分支 | 下載這個檔案 |
|---|---|---|
| **Newifi D3**（新路由 3） | **`main`：Linux 5.10** | [最新版](https://github.com/candy999/padavan-tw/releases/latest)的 `padavan-tw-NEWIFI3-K510-*.trx` |
| **小米 CR6608**（CR6606、CR6609 同一個韌體） | **`main`：Linux 5.10** | [最新版](https://github.com/candy999/padavan-tw/releases/latest)的 `padavan-tw-CR660x-K510-*.trx` |
| **小米路由器 Mini**（MT7620A） | **`main`：Linux 5.10** | [最新版](https://github.com/candy999/padavan-tw/releases/latest)的 `padavan-tw-MI-MINI-K510-*.trx` |
| 其他 50 多個 MT7621 機型 | [`legacy/4.4`](https://github.com/candy999/padavan-tw/tree/legacy/4.4)：Linux 4.4 | [Releases](https://github.com/candy999/padavan-tw/releases) 裡標籤是 `v4.4-*` 的版本 |

- D3 與 CR660x 的韌體預設 CPU 1000 MHz（檔名有 `-oc1000`）；5.10 可以在後台「系統 → CPU 頻率」按「開始自動超頻」，自己找出穩定的最高頻率。小米 Mini 固定在晶片上限 620 MHz。
- 小米 Mini 要先有 Breed，從 Breed 網頁刷入 `.trx`；目前沒有硬體 NAT，燈號與按鈕還沒全部驗證。要當 AP 用，請裝 v2026.12.24.2 以後的版本（之前的版本切成 AP 後網路線收不到資料）。
- CR6608 已在實機上驗證 5.10（開機、快閃記憶體、設定保留、有線、2.4G／5G、硬體 NAT、黑潮 DNS 壓測）；CR6606、CR6609 跟 CR6608 用同一個韌體，但還沒有實機測過。
- 想留在 4.4：D3、CR6608、小米 Mini 在 `legacy/4.4` 也有 4.4 版（只修 bug、更新黑潮 DNS）。

**兩個版本都持續維護**：新功能做在 5.10；4.4 收錯誤修正與黑潮 DNS 更新，兩邊會一起發布。

### 5.10 改了什麼

**4.4 沒有的：**

- **封包排序（SQM）**：有人大量下載時，遊戲、視訊的小封包先走
- **自動超頻**：自己找出這台穩定的最高頻率，不穩就退回
- **斷線備援、用 Wi-Fi 上網**：網路線斷了改用手機熱點
- **之後還有安全修正可以收**：4.4 核心 2022 年就停了，5.10 可以收到 2031 年
- **Newifi D3 多約 60 MB 可用記憶體**

**讓 5.10 反應更快、跑得更快的修改：**

- **封包成批處理**：以前每個封包都單獨走一遍防火牆、NAT、橋接；現在同一條連線連續到的封包合成一批，只走一次。這是效能超過 4.4 的主因
- **多執行緒收包：為了延遲，不是為了最大速率**。CPU 忙的時候封包少排隊（D3 實測延遲中位數 11～17 ms → 3～11 ms，速率少約 2%；CR6608 量不出差別）。想要最大速率可以在後台關掉
- **拿掉多餘的複製**：MOD 自動偵測以前會讓每個封包多複製一次（4.4 也修了）
- **DNS 不再用浮點運算**：這些晶片沒有浮點單元，要靠核心模擬，很慢（4.4 也修了）

### 為什麼要換 5.10

小米 CR6608（同一台機器輪流刷兩版，2026-12-23～25 實測，另外註明的除外；除了最後一列，兩版都固定 1000 MHz）：

| | 4.4 | **5.10** |
|---|---|---|
| 有線，不加速，下載／上傳 | 475／380 Mbps | **715／642 Mbps** |
| 有線，軟體加速（SFE），下載／上傳 | 840／840 Mbps，CPU 36%／34% | 874／836 Mbps，CPU 35%／32% |
| 中華電信 PPPoE，不加速，下載 | 439 Mbps，CPU 55% | **487 Mbps，CPU 46%** |
| 中華電信 PPPoE，硬體 NAT，下載 | 517 Mbps，CPU 1% | 498 Mbps，CPU 2%（都接近線路上限） |
| 5G，SFE，下載／上傳 | 222／289 Mbps，CPU 13%／**24%** | 200／268 Mbps，CPU 12%／32%（上限在測試用的單天線網卡） |
| DNS 轉送（已查過的網域） | **每秒約 1,730 筆** | 每秒約 1,320～1,450 筆（家用感覺不出來） |
| 黑潮 DNS 遇到大量新網域，回應時間中位 | 299 ms | **169 ms**（較早的版本量的） |
| 可用記憶體 | **多約 20 MB** | 少約 20 MB（原因還在查） |
| 封包排序（SQM） | 沒有 | **有** |
| 核心安全修正 | 2022 年起就沒有 | **可以收到 2031 年**（CIP 長期維護，正在接上） |
| 出廠設定（自動超頻到 1100 MHz、SFE、SQM 開），下載／上傳 | 沒有這些功能 | 890／855 Mbps，CPU 38%／36% |

其他機型：

- **小米 Mini**（網路孔上限 100 Mbps，兩版都跑滿）：5.10 的 CPU 較低，不加速 60% → **48%**，SFE 35% → **12%**；可用記憶體 40 → **54～60 MB**；DNS 兩版相當，每秒約 1,100～1,230 筆。5.10 把可用記憶體壓到剩 10 MB 再大量查詢，三輪黑潮都沒有重啟，平常感覺不出變慢，沒查過的網站偶爾要等 1～2 秒
- **Newifi D3**：可用記憶體 447 → **508 MB**；限速時開 SQM，遊戲延遲從 18～39 ms 降到 3 ms。轉送速度還沒用新版重測，晶片和 CR6608 相同
  - **要不要開 SQM，看線路**：TBC 有線寬頻實測，下載跑滿時的延遲從 [246 ms](https://www.speedtest.net/result/20077528991) 降到 [45 ms](https://www.speedtest.net/result/20077527264)（**少 82%**），代價是下載速率從 133 變成 121 Mbps（**少 9%**），值不值得可以自己評估。中華電信光世代這類線路本身品質就很好，跑滿時延遲也不太會升高，開了感覺不出改善 → [實測](docs/PERFORMANCE.md#封包排序sqm有沒有差看線路)

硬體 NAT 與 Wi-Fi 的速度兩版相當。4.4 仍較好的有兩項：手機從 Wi-Fi 上傳時有些情況 CPU 較低，DNS 每秒能轉送的筆數較多（家用感覺不出來）。Wi-Fi、中華電信 PPPoE、反應時間與原因 → [docs/PERFORMANCE.md](docs/PERFORMANCE.md)

完整比較與機型分組 → [docs/BRANCHES.md](docs/BRANCHES.md)

## 功能一覽

點圖片看大圖；每項的細節在下一層說明。

<table>
<tr>
<td width="33%" valign="top">
<b>網路健康一眼看完</b><br>
裝置 → Wi-Fi → 路由器 → 業者 → 網際網路，哪一段有問題直接標出來<br>
<a href="docs/images/ui/home-mobile.png"><img src="docs/images/ui/home-mobile.png" alt="總覽"></a>
</td>
<td width="33%" valign="top">
<b>裝置</b><br>
誰在線上、訊號強弱、今天斷線幾次；小孩的 Switch 一鍵暫停上網<br>
<a href="docs/images/ui/devices-mobile.png"><img src="docs/images/ui/devices-mobile.png" alt="裝置"></a>
</td>
<td width="33%" valign="top">
<b>Wi-Fi</b><br>
QR 碼分享給客人；舊家電用獨立的 IoT 網路；多台 AP 互助漫遊<br>
<a href="docs/images/ui/wifi-mobile.png"><img src="docs/images/ui/wifi-mobile.png" alt="Wi-Fi"></a>
</td>
</tr>
<tr>
<td valign="top">
<b>封包排序（SQM）</b><br>
小封包先走、大量下載照跑；不塞車時不限速<br>
<a href="docs/images/ui/sqm-mobile.png"><img src="docs/images/ui/sqm-mobile.png" alt="封包排序"></a>
</td>
<td valign="top">
<b>黑潮 DNS</b><br>
台灣 CDN 節點、每天挑最快的 DNS、擋廣告與詐騙<br>
→ <a href="docs/KUROSHIO.md">詳細說明</a><br>
<a href="docs/images/ui/kuroshio-mobile.png"><img src="docs/images/ui/kuroshio-mobile.png" alt="黑潮 DNS"></a>
</td>
<td valign="top">
<b>診斷</b><br>
24 小時延遲掉包圖、事件時間軸，一鍵檢查卡在哪一段<br>
<a href="docs/images/ui/diag-mobile.png"><img src="docs/images/ui/diag-mobile.png" alt="診斷"></a>
</td>
</tr>
</table>

**多台 AP 與斷線備援（2026-12 新增）**

- **多台 AP**：總覽直接看到所有 AP 的拓樸圖；一鍵把舊路由器變成 AP（有線為主、Wi-Fi 備援）；Wi-Fi 名稱與密碼同步；換頻道、改名、重新開機都能從主路由器操作 → [docs/MULTI-AP.md](docs/MULTI-AP.md)
- **斷線備援**：網路線斷了，自動改用登記過的手機熱點，恢復就切回來 → [docs/WAN-BACKUP.md](docs/WAN-BACKUP.md)
- **用 Wi-Fi 上網**：把別人的 Wi-Fi 當外線，自己的裝置在路由器後面 → [docs/TRAVEL-MODE.md](docs/TRAVEL-MODE.md)
- **用手機 USB 線上網**：Android 手機開 USB 網路共用就能當外線（小米 Mini 實測約 80 Mbps），線鬆掉約 1 秒接回 → [docs/FEATURES.md](docs/FEATURES.md)

- **中華電信 MOD 隨便插**：自動認出機上盒，插哪個 LAN 孔、接在交換器或 AP 後面都能看，不會把電視的流量灌到其他裝置；4.4 實測邊看直播邊滿載下載（316 Mbps）沒有掉包 → [docs/PERFORMANCE.md](docs/PERFORMANCE.md)

其他也有：WireGuard 外出連回家、DDNS 與憑證、深色模式。

### WireGuard 外出連回家有多快

Newifi D3（5.10）實測：電腦從另一條中華電信光纖連回家裡的 D3（PPPoE），用 iperf3 量 10 秒。

| | 不經 WireGuard（線路本身） | **經 WireGuard** |
|---|---|---|
| 從家裡下載到外面 | 300 Mbps | **約 100 Mbps** |
| 從外面上傳回家 | 403 Mbps | **約 130 Mbps**（8 條連線） |

- 瓶頸是 D3 的 CPU（MT7621）：WireGuard 加解密不能交給硬體，測試時 4 個執行緒都在 75～95%。同一台在家裡區網直連約 120～138 Mbps，走 PPPoE 再少一些
- 看影片、遠端桌面、拿家裡 NAS 的檔案都夠用；要搬大量檔案時大約是線路速度的三分之一
- 單一連線上傳只量到約 30 Mbps，多條連線就到 130 Mbps，比較像測試用的用戶端（wireproxy）的限制，實際手機、電腦用官方 App 通常會比這個好
- IPv4、IPv6 都能連（2026-12-15 測試，v2026.12.15.4）

→ [全部功能與使用建議](docs/FEATURES.md) · [每一頁的電腦版與手機版截圖](docs/SCREENSHOTS.md)

**刻意不放**：科學上網、廣告外掛、中國雲端服務、校園網認證。

## 三步驟開始

1. 到 [Releases](https://github.com/candy999/padavan-tw/releases/latest) 下載**自己機型**的 `.trx`（看上面的表），用同一頁的 `SHA256SUMS-*.txt` 核對
2. 刷入：
   - 已經在跑 Padavan（包括 4.4 版）：後台「系統 → 韌體更新」上傳
   - Newifi D3 第一次刷：先刷 Breed，再從 Breed 網頁刷入
   - 小米 CR6608 刷壞了：用 PB-Boot 網頁救援（按住 Reset 再插電，電腦設 192.168.1.2，開 `http://192.168.1.1` 上傳；步驟見 INSTALL）
3. 開 `http://192.168.2.1`，帳號密碼 `admin` / `admin`，**登入後立刻改密碼**

> ⚠️ 刷機有變磚風險，請先確認有救援方式（Breed、PB-Boot、TTL 或編程器）。詳細步驟 → [docs/INSTALL.md](docs/INSTALL.md)

## 更多說明

| 想知道 | 看這裡 |
|---|---|
| 5.10 和 4.4 差在哪、其他機型何時支援 | [BRANCHES.md](docs/BRANCHES.md) |
| 小米 CR660x 移到 5.10 的評估與實機紀錄 | [CR660X-510.md](docs/CR660X-510.md) |
| 每個功能、修了哪些問題、設定建議 | [FEATURES.md](docs/FEATURES.md) |
| 黑潮 DNS 的設定與保護機制 | [KUROSHIO.md](docs/KUROSHIO.md) |
| 自己編譯韌體 | [BUILD.md](docs/BUILD.md) |
| 每個版本改了什麼 | [HISTORY.md](docs/HISTORY.md) |
| 收了哪些修補、為什麼 | [PATCH-REVIEW.md](docs/PATCH-REVIEW.md) |

## 致謝與授權

建立在 Andy Padavan 的 [rt-n56u](https://gitlab.com/padavan/rt-n56u)，以及[hanwckf](https://github.com/hanwckf/padavan-4.4)、[tsl0922](https://github.com/tsl0922/padavan)、[TurBoTse](https://github.com/TurBoTse/padavan)、[vb1980](https://github.com/vb1980/padavan-4.4)、[MeIsReallyBa](https://github.com/MeIsReallyBa/padavan-4.4)、padavanonly、[simonchen](https://github.com/simonchen/padavan-4.4)與 [padavan-ng](https://gitlab.com/hadzhioglu/padavan-ng) 社群的成果上。授權依各元件原本的授權（主要為 GPL-2.0），詳見 `trunk/License`。
