# 用 Wi-Fi 上網（Wi-Fi 當 WAN）

> 2026-12-22。頁面 `tw_wifiwan.asp`（網際網路 → 網路從哪裡來 → 更換）。**還沒在實機測過。**

```
手機、筆電 ──▶ 這台路由器（NAT＋防火牆＋黑潮 DNS）──Wi-Fi──▶ 飯店、店家、手機分享
```

- 用上游原本的 WISP：中繼頻段 `*_mode_x`=4、`*_sta_wisp`=1。`check_apcli_wan()` 發現 WAN 介面換了就重啟 WAN，
  `config_apcli_wisp()` 把 WAN 指到 apcli 介面，NAT 與防火牆照 WAN 介面產生。
- WAN 只能是一個頻段（`get_apcli_wisp_ifname()` 先看 2.4G），頁面會關掉另一個頻段的中繼。
  兩個頻段都有時，5G 訊號 -70 dBm 以上用 5G，否則 2.4G；可以自己改。
- 改用 Wi-Fi 時 `wan_proto` 改成 dhcp，原本的方式存在 `tw_wire_proto`；改回網路線時還原，PPPoE 帳號密碼不動。
- 上層換頻道或斷線：`tw_apcli_keep()` 重新搜尋（跟多台 AP 共用）。
- 搜尋清單、密碼欄沿用 `tw_p_uplink.js`（`UL.how='wan'`）。

## 決定不做（2026-12-22 使用者）

先只要 Wi-Fi 能當 WAN，DNS 有黑潮就好。以下不做：路由器當 WireGuard 用戶端連回家、斷線保護、DNS 走家裡、飯店登入頁偵測、網段相撞的額外提醒。
手機、筆電要連回家，用 WireGuard App 連家裡那台的伺服器（遠端與分享），可選「只連家裡」或「全部經過家裡」。

查到的事實，之後要做時再看：`wireguard.sh` 的 `start_client()` 只建立通道，沒有設定路由，區網流量不會走 wg0。

## 之後

小米 Mini（MT7620A）移植 5.10 後，用它的 USB 測手機 USB 分享當 WAN，在同一頁加第三個選項。
