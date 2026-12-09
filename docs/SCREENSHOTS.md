# 後台截圖

每一頁都有電腦版與手機版，也支援深色模式（跟著系統設定切換）。

> 截圖用的是**示範資料**（`tools/ui-preview` 的預覽伺服器，裝置、流量、版本號都是假的），不是真實路由器的數字。

| 頁面 | 做什麼 |
|---|---|
| [總覽](#總覽) | 一眼看出網路正不正常、哪一段有問題 |
| [裝置](#裝置) | 誰在線上、訊號好不好、一鍵暫停上網 |
| [Wi-Fi](#wi-fi) | 名稱密碼、QR 碼分享、IoT 網路、漫遊 |
| [網際網路](#網際網路) | 連線方式（中華電信等業者範本）、MOD／IPTV、DNS |
| [封包排序（SQM）](#封包排序sqm) | 有人大量下載時，遊戲、通話照樣順 |
| [黑潮 DNS](#黑潮-dns) | 台灣 CDN 節點、擋廣告與詐騙、加密 DNS |
| [診斷](#診斷) | 延遲掉包 24 小時、事件時間軸、一鍵檢查 |
| [遠端與分享](#遠端與分享) | 外出連回家（WireGuard）、遊戲主機與 NAS 開孔、網域與憑證 |
| [系統](#系統) | 韌體更新、設定備份、管理密碼 |

## 總覽

<img src="images/ui/home-desktop.png" alt="總覽（電腦版）" width="72%"> <img src="images/ui/home-mobile.png" alt="總覽（手機版）" width="24%">

## 裝置

<img src="images/ui/devices-desktop.png" alt="裝置（電腦版）" width="72%"> <img src="images/ui/devices-mobile.png" alt="裝置（手機版）" width="24%">

## Wi-Fi

<img src="images/ui/wifi-desktop.png" alt="Wi-Fi（電腦版）" width="72%"> <img src="images/ui/wifi-mobile.png" alt="Wi-Fi（手機版）" width="24%">

## 網際網路

<img src="images/ui/internet-desktop.png" alt="網際網路（電腦版）" width="72%"> <img src="images/ui/internet-mobile.png" alt="網際網路（手機版）" width="24%">

## 封包排序（SQM）

<img src="images/ui/sqm-desktop.png" alt="封包排序（SQM）（電腦版）" width="72%"> <img src="images/ui/sqm-mobile.png" alt="封包排序（SQM）（手機版）" width="24%">

## 黑潮 DNS

<img src="images/ui/kuroshio-desktop.png" alt="黑潮 DNS（電腦版）" width="72%"> <img src="images/ui/kuroshio-mobile.png" alt="黑潮 DNS（手機版）" width="24%">

## 診斷

<img src="images/ui/diag-desktop.png" alt="診斷（電腦版）" width="72%"> <img src="images/ui/diag-mobile.png" alt="診斷（手機版）" width="24%">

## 遠端與分享

<img src="images/ui/remote-desktop.png" alt="遠端與分享（電腦版）" width="72%"> <img src="images/ui/remote-mobile.png" alt="遠端與分享（手機版）" width="24%">

## 系統

<img src="images/ui/system-desktop.png" alt="系統（電腦版）" width="72%"> <img src="images/ui/system-mobile.png" alt="系統（手機版）" width="24%">

## 深色模式

<img src="images/ui/home-desktop-dark.png" alt="總覽（電腦版、深色）" width="72%"> <img src="images/ui/home-mobile-dark.png" alt="總覽（手機版、深色）" width="24%">

## 自己重拍

```bash
python3 tools/ui-preview/serve.py --port 8088
node tools/ui-preview/shoot-edge.mjs docs/images/ui-new index.asp tw_devices.asp tw_wifi.asp
```

`shoot-edge.mjs` 直接用系統裝好的 Edge 或 Chrome，不用另外裝 Playwright；`SCHEME=dark` 拍深色、`FULL=1` 拍整頁。

---
[← 回首頁](../README.md)
