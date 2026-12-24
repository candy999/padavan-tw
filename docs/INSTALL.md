# 下載與刷機

## 1. 下載

到 [Releases](https://github.com/candy999/padavan-tw/releases/latest)（最新版是 `main` 的 Linux 5.10）下載對應機型的 `.trx`，並用同一頁的 `SHA256SUMS-*.txt` 核對檔案。

| 機型 | 檔案 |
|---|---|
| Newifi D3 | `padavan-tw-NEWIFI3-K510-<日期>-<提交>.trx` |
| 小米 CR6606／CR6608／CR6609 | `padavan-tw-CR660x-K510-<日期>-<提交>.trx` |
| 小米路由器 Mini | `padavan-tw-MI-MINI-K510-<日期>-<提交>.trx` |
| 其他機型（Linux 4.4） | [Releases](https://github.com/candy999/padavan-tw/releases) 裡標籤是 `v4.4-*` 的版本，檔名是 `padavan-tw-<機型>-<日期>-<提交>.trx` |

- D3 與 CR660x 的韌體 CPU 用 1000 MHz（檔名有 `-oc1000`），小米 Mini 用 620 MHz（晶片上限），都只有一個版本。5.10 的 D3 與 CR660x 可以在後台按「開始自動超頻」再往上找。
- 想試最新修改，可以到 [Actions](https://github.com/candy999/padavan-tw/actions) 下載 Artifacts（保留 14 天）；名稱有 `-r4k` 的是試驗版，不要拿來日常使用。
- CR6606、CR6609 跟 CR6608 用同一個韌體（4.4 也是），但只有 CR6608 在實機上驗證過。

## 2. 刷入

### 已經在跑 Padavan（包括 4.4 版）

後台「系統管理 → 韌體更新」上傳 `.trx`，約 2～3 分鐘後自己開回來。從 4.4 換到 5.10 不用先清設定，原本的設定（LAN、Wi-Fi、撥號、MOD）會保留。

### Newifi D3

第一次刷：先刷 Breed，再從 Breed 網頁刷入 `.trx`。之後一樣可以從後台更新；刷壞了就進 Breed 重刷。

### 小米路由器 Mini

先有 Breed，再從 Breed 網頁刷入 `.trx`（這一步要先取得原廠韌體的權限，本專案不提供教學）。之後從後台更新；刷壞了就進 Breed 重刷。目前沒有硬體 NAT，燈號與按鈕還沒全部驗證。

### 小米 CR6608（CR660x）

- 從 Padavan 4.4 版換到 5.10：照上面「已經在跑 Padavan」直接更新即可（CR6608 實機用 SSH 走同一條寫入流程刷過）。PB-Boot 開得了 5.10 的核心，設定與黑潮 DNS 的學習資料（RWFS）都會保留。
- 從小米原廠韌體第一次刷：要先取得 SSH 並刷入第三方 bootloader（例如 PB-Boot、Breed），這一步本專案不提供教學，請參考社群文件。
- **PB-Boot 網頁救援**（刷壞、開不了機時；這是 PB-Boot 本身的功能，本專案還沒有實際演練過）：
  1. 拔掉電源，用細針按住 Reset 不放，插上電源，幾秒後放開
  2. 電腦接 LAN 孔，網卡設固定 IP `192.168.1.2`、子網路遮罩 `255.255.255.0`
  3. 瀏覽器開 `http://192.168.1.1`，上傳 `.trx`，等它寫完自己重開
  4. 刷完把電腦網卡改回自動取得 IP（路由器的位址是 `192.168.2.1`）
- 5.10 把 Bootloader 分割設成唯讀，韌體更新不會動到 PB-Boot。
- 想刷回 4.4：用後台或 PB-Boot 刷 `v4.4-*` 的 CR660x 版本。刷回的流程實機做過，但 5.10 用過一段時間後的設定能不能讓 4.4 完整讀回還沒正式驗證，**刷回前先在後台備份設定**。

## 3. 第一次登入

管理頁面 `http://192.168.2.1`，帳號密碼 `admin` / `admin`，Wi-Fi 密碼 `1234567890`。**第一次登入請立刻修改。**

> 刷機有變磚風險，請確認有救援方式（Breed、PB-Boot、TTL 或編程器）再操作。

---
[← 回首頁](../README.md)
