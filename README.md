![padavan-tw：為台灣網路打造的路由器韌體（Newifi D3、小米 CR6608）](docs/images/banner.jpg)

# padavan-tw

**為台灣網路打造的路由器韌體：刷了就不用管。**

- 🧭 **看得懂的後台**：台灣用語、手機好操作，一眼看出網路哪一段出問題
- 🌊 **黑潮 DNS 內建**：連到台灣的 CDN 節點、擋廣告與詐騙網站
- 🎮 **封包排序（SQM）**：有人在大量下載，遊戲、視訊照樣順
- 🛡️ **穩定優先**：每個修改都在實機上長時間測過才發布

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

| 你的路由器 | 用這個 |
|---|---|
| **Newifi D3**（新路由 3） | **`main`：Linux 5.10** ← 建議 |
| 小米 CR6608、其他 50 多個機型 | [`legacy/4.4`](https://github.com/candy999/padavan-tw/tree/legacy/4.4)：Linux 4.4 |

### 為什麼 Newifi D3 要換 5.10

| | 4.4 | **5.10** |
|---|---|---|
| 可用記憶體 | 447 MB | **508 MB** |
| 封包排序（SQM） | 沒有 | **有**（限速時遊戲延遲從 18～39 ms 降到 3 ms） |
| 核心安全修正 | 2022 年起就沒有 | **可以收到 2031 年**（CIP 長期維護，正在接上） |
| 有線速度（硬體 NAT） | 474／517 Mbps | 478／502 Mbps（一樣快） |

完整比較、實測數據與機型分組 → [docs/BRANCHES.md](docs/BRANCHES.md)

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

其他也有：中華電信 MOD 自動設定、WireGuard 外出連回家、DDNS 與憑證、深色模式。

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

1. 到 [Releases](https://github.com/candy999/padavan-tw/releases/latest) 下載 `.trx`（不確定就選**沒有** `-oc1000` 的標準版）
2. 已經在跑 Padavan：後台「系統 → 韌體更新」上傳；第一次刷：先刷 Breed，再從 Breed 刷入
3. 開 `http://192.168.2.1`，帳號密碼 `admin` / `admin`，**登入後立刻改密碼**

> ⚠️ 刷機有變磚風險，請先確認有救援方式（Breed、TTL 或編程器）。詳細步驟 → [docs/INSTALL.md](docs/INSTALL.md)

## 更多說明

| 想知道 | 看這裡 |
|---|---|
| 5.10 和 4.4 差在哪、其他機型何時支援 | [BRANCHES.md](docs/BRANCHES.md) |
| 每個功能、修了哪些問題、設定建議 | [FEATURES.md](docs/FEATURES.md) |
| 黑潮 DNS 的設定與保護機制 | [KUROSHIO.md](docs/KUROSHIO.md) |
| 自己編譯韌體 | [BUILD.md](docs/BUILD.md) |
| 每個版本改了什麼 | [HISTORY.md](docs/HISTORY.md) |
| 收了哪些修補、為什麼 | [PATCH-REVIEW.md](docs/PATCH-REVIEW.md) |

## 致謝與授權

建立在 Andy Padavan 的 [rt-n56u](https://gitlab.com/padavan/rt-n56u)，以及[hanwckf](https://github.com/hanwckf/padavan-4.4)、[tsl0922](https://github.com/tsl0922/padavan)、[TurBoTse](https://github.com/TurBoTse/padavan)、[vb1980](https://github.com/vb1980/padavan-4.4)、[MeIsReallyBa](https://github.com/MeIsReallyBa/padavan-4.4)、padavanonly、[simonchen](https://github.com/simonchen/padavan-4.4)與 [padavan-ng](https://gitlab.com/hadzhioglu/padavan-ng) 社群的成果上。授權依各元件原本的授權（主要為 GPL-2.0），詳見 `trunk/License`。
