# 下載與刷機

1. 到 [Releases](https://github.com/candy999/padavan-tw/releases) 下載對應機型的 `.trx`，並用 `SHA256SUMS-*.txt` 核對檔案。
   每個機型有兩種：標準版（CPU 880 MHz）與檔名有 `-oc1000` 的超頻版（1000 MHz，CPU 快約 13%，關閉硬體 NAT 走軟體路徑時較有餘裕）。不確定就用標準版。
   想試最新修改，可以到 [Actions](https://github.com/candy999/padavan-tw/actions) 下載 Artifacts（保留 14 天）。
2. 刷機：
   - **Newifi D3**：先刷 Breed，再從 Breed 網頁刷入 `.trx`。
   - 已經在跑 Padavan 的機器：可以直接在「系統管理 → 韌體更新」更新。
3. 預設值：管理頁面 `http://192.168.2.1`，帳號密碼 `admin` / `admin`，Wi-Fi 密碼 `1234567890`。**第一次登入請立刻修改。**

> 刷機有變磚風險，請確認有救援方式（Breed、TTL 或編程器）再操作。

---
[← 回首頁](../README.md)
