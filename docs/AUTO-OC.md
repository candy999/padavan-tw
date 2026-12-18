# 自動超頻（tw-oc）

5.10 韌體（2026-12-18 起）只出一個版本：CPU 開機用 1000 MHz，使用者在後台「系統 → CPU 頻率」按「開始自動超頻」後，路由器自己一級一級往上試，找出這台能長期穩定運作的最高頻率。依據是《最後計畫-自動超頻-5.10》，跟舊研究（《規劃-自動超頻與穩定性測試》）衝突的地方以最後計畫為準。

> **狀態：CR6608 實機測過一輪（2026-12-18，見第 8 節），D3 還沒上機。** 斷電型當機的處理（第 5 節）是測完才加的，要再實測一次才能發布。

## 1. 規則（最後計畫）

| 項目 | 規則 |
|---|---|
| 基準頻率 | 1000 MHz，也是下限，不會低於 1000 |
| 冷開機（斷電、第一次開機） | 一律用 1000 MHz；校準過、高於 1000 的機器冷開機後**熱重開一次**套用目標頻率 |
| 一級 | PLL 的一個倍頻：40 MHz 晶振 20 MHz、25 MHz 晶振 25 MHz（依開機程式設的前除頻計算） |
| 上限 | 沒有人為上限，只有 PLL 欄位能表示的範圍（fbdiv 7 位元：每級 × 128） |
| 使用者選頻率 | 不行（沒有下拉選單，nvram 的 `tw_cpu_mhz` 也不開放表單修改） |
| 校準 | 從 1000 往上一級一級試；每級熱重開進精簡的「校準模式」，熱機 3 分鐘＋壓力測試與驗算 10 分鐘 |
| 第一個出問題的頻率 F | 算錯 → 候選 F−1 級；當機 → 候選 F−2 級 |
| 候選確認 | 1 小時；算錯再降 1 級、當機再降 2 級；最低 1000 |
| 校準中寫 Flash | 原則上不寫：核心直接擋住 MTD 的抹除與寫入，進度放保留記憶體頁。例外是每一級熱重開前，在剛通過測試的頻率（或基準頻率）短暫解鎖，把進度記到 nvram `tw_oc_cald`（斷電型當機用，第 5 節） |
| 斷電型當機 | 頻率太高時整台停住、看門狗也救不回來，使用者拔電重插後：正在試的那一級記成「當機（需要拔電）」，降兩級自動繼續確認 |
| nvram | 只在證明算得對的頻率寫；校準的結果回到 1000 MHz 才寫 |
| 日常背景驗算 | 每 10 分鐘一次，低優先權、約 4 秒；算錯一次降 1 級 |
| 日常當機 | 開機 10 分鐘內連續當機 2 次降 2 級 |
| 斷電 | 不算當機；但換頻率後 10 分鐘內斷電算一次當機 |
| 往上調 | 系統不會自己往上，只會往下；要重新找頻率請按「再次完整測試」 |

## 2. 組成

| 位置 | 內容 |
|---|---|
| `tools/kernel-510/files/arch/mips/ralink/tw-oc.c` | 核心：開機早期決定頻率、計算並寫入 PLL、保留頁、提早開看門狗、`/proc/tw_oc`、正常重開時歸零嘗試次數、Flash 寫入鎖 |
| `tools/kernel-510/files/include/linux/tw_oc.h` | `tw_oc_flash_locked()`、`tw_oc_clk_init()` 的宣告 |
| `tools/kernel-510/mt7621-oc.py` | 把上面兩個檔放進核心樹、加 Makefile、在 `ralink_clk_init` 讀 PLL 那一行後面呼叫 `tw_oc_clk_init()`、包住 `mtdcore.c` 的 `mtd_erase`／`mtd_write_oob`。錨點找不到就失敗 |
| `tools/kernel-510/glue/ralink.Kconfig` | `MT7621_OC`、`MT7621_CPU_FREQ`（基準 MHz，預設 "1000"，也相容 4.4 的 "0x312"） |
| `tools/kernel-510/dts/{cr660x,newifi3}.dts` | 開機參數 `memmap=4K$<位址> tw_oc_addr=<位址> watchdog.open_timeout=300`；CR660x 保留頁 0x0C000000、ramoops 0x04000000；D3 保留頁 0x0FDFF000、ramoops 0x0FE00000（未實測） |
| `tools/kernel-510/mt7621.fragment` | `WATCHDOG_HANDLE_BOOT_ENABLED=y`、不開 `WATCHDOG_NOWAYOUT` |
| `trunk/user/rc/src/tw_oc.c` | rc（`/sbin/tw-oc`）：開機早期判斷、校準狀態機、背景驗算、網頁狀態 JSON |
| `trunk/user/rc/src/tw_octest.c` | `/sbin/tw-octest`：壓力測試加驗算（獨立程式，連 zlib 與 pthread） |
| `trunk/user/httpd/src/web_ex.c` | `tw_api.asp?q=cpuoc`（狀態）、`tw_oc_api.cgi`（開始／取消） |
| `trunk/user/www/n56u_ribbon_fixed/tw_p_system.js` | 系統頁「CPU 頻率」卡片 |
| `docs/mockup-cpu-freq.html` | 卡片的靜態樣張（`tools/ui-preview/mockup-cpu-freq.py` 產生，不需要路由器） |

## 3. 開機流程

### 核心（`ralink_clk_init`，只有 CPU0、中斷關閉）

1. 讀晶振（SYSCFG0 bit 6～8）、PLL（MEMC 0x648）、`CUR_CLK_STS`。CPU 另外有分頻（ffiv≠ffrac）、每級不是整數 MHz、基準不是整數級 → 不動 PLL（`/proc/tw_oc` 的 `usable=0`、`reason=`）。
2. 保留頁位址要對齊 4 KB、在 448 MB 以內、確實被 `memmap=` 保留（`memblock_is_region_reserved`），否則不用（`reason=no-page`，只用基準）。
3. 簽章、版本、大小、CRC 都對 → 熱開機，`boot_count+1`；不對 → 冷開機，重設成 IDLE。
4. 狀態 ARMED／RUNNING／GOOD 且目標高於基準：
   - 嘗試次數已到上限（上次在這個頻率開機後沒有正常重開）→ FAILED（`fail=tries`），用基準；
   - 否則嘗試次數 +1、RUNNING、用目標頻率。
5. 用目標頻率的話先開硬體看門狗（65 秒，跟 `mt7621_wdt` 驅動同樣的設定），再寫 PLL：`(pll & ~0x7ff) | (fbdiv << 4) | 0x2`，`fbdiv = MHz / 每級 − 1`。前除頻與其他位元保持開機程式的值；低 4 位元沿用已經實機驗證的 0x312 的 0x2。基準頻率也每次明確寫入。
6. 用途是 `cal_step`／`cal_confirm` 而且跑在高於基準的頻率 → `tw_oc_flash_locked()` 為真，MTD 抹除／寫入回 `-EROFS`。

`late_initcall`：建 `/proc/tw_oc`；登記重開通知（正常重開把 RUNNING／GOOD 的嘗試次數歸零，所以只有 panic、看門狗、斷電才會累積）；跑在高頻或校準中時設 `panic_on_oops=1`、`panic_timeout=1`（oops 也當成當機，1 秒後重開讓嘗試次數記得到）。

### 看門狗交接

- 核心開的看門狗：`mt7621_wdt` probe 看到它在跑，會停一下再用同樣設定重開並設 `WDOG_HW_RUNNING`（5.10.276 原本就有，不用改驅動）；看門狗框架代餵（`HANDLE_BOOT_ENABLED`），最多 300 秒（`watchdog.open_timeout=300`）。
- rc 的 `tw-wdt`（`start_services_once`）打開 `/dev/watchdog` 接手，逾時 60 秒。開機 300 秒內 tw-wdt 都沒起來 → 框架停止代餵 → 65 秒後重開（在高頻開機卡住時正是要的行為）。
- `tw-wdt` 因為 Flash 是 4-byte 模式拒絕啟動時，改成 magic close 把核心開的看門狗關掉，避免 300 秒後誤重開。
- 刷機前 `tw_wdt_disarm_for_flash()` 本來就會 magic close，核心開的那一個也一起停。

### rc（`init_router`，`get_eeprom_params` 之後、`mount_rwfs_partition` 之前：`tw_oc_boot_early()`）

1. 保留頁是 `cal_step`／`cal_confirm` 且 RUNNING 在目標頻率 → **校準模式**：建 `/tmp/tw_oc/cal`，`init_router` 不提交 nvram、不掛 rwfs、不跑 `start_rwfs_optware`、自訂腳本與 `autostart.sh`（黑潮不啟動），服務起來後啟動 `tw-oc calrun`。
2. 是校準用途但 FAILED（在目標頻率當機）→ 推進狀態機（當機類），設好下一步直接熱重開。
3. `cal_finish`（在基準頻率）→ 寫 nvram（第 6 節），之後要用的頻率高於基準就熱重開套用，否則繼續開機。
4. nvram 說「校準中」但保留頁不是：
   - 冷開機而且 `tw_oc_cald` 有可用的進度紀錄 → 斷電型當機，照第 5 節「斷電型當機」自動繼續；
   - 其他（沒有紀錄、還沒測完任何一級、熱開機）→ 中途被打斷：回到 `tw_oc_prev`，`tw_oc_last=interrupted`。
5. `tw_oc_dev` 不等於這台的 LAN MAC（設定是別台還原來的）→ 結果清掉、回 1000。
6. 冷開機：
   - `tw_oc_bounce=1`（上次冷開機已經熱重開過、保留頁卻沒留下來）→ 開機程式會清記憶體，這台不能超頻（`/tmp/tw_oc/nopage`，網頁會說明）；
   - 要用的頻率高於基準：`tw_oc_newfreq=1`（換頻率後 10 分鐘內）→ 算一次當機，改成 2，核心最多嘗試 1 次；已經是 2 → 降 2 級（原因 power）；
   - 寫 `tw_oc_bounce=1`、提交，arm daily，熱重開。
7. 熱開機：daily FAILED（嘗試次數用完＝開機 10 分鐘內當機）→ 降 2 級（原因 crash）、提交、熱重開；跑的頻率跟設定不同 → 熱重開套用。

## 4. tw-octest（壓力測試加驗算）

全部都是「已知答案」或「互相比對」，不符一次就停：

| 項目 | 做法 |
|---|---|
| 整數雜湊 | 固定種子的 xorshift32 亂數 64 KB，自己實作的 SHA-256 與 CRC-32，跟編譯時算好的答案表（16 組）比對；兩個執行緒 |
| 記憶體複製 | 可用記憶體 1/4（4～64 MB）的兩塊緩衝區，隨機區塊複製、反相再反相，比 CRC 與內容；來源整塊定期重算 CRC |
| 壓縮往返 | zlib 壓縮再解壓比對；同一種子的壓縮結果 CRC 每次都要一樣 |
| coremark | `/usr/bin/coremark`，看「Correct operation validated」；被 SIGSEGV／SIGILL／SIGBUS／SIGFPE 殺掉算當機類 |
| 本機加密 | `openssl s_server`／`s_client` 在 127.0.0.1 傳 4 MB，兩端 SHA-256 比對；連不上不算錯（連 3 次失敗就不做） |
| 閒置與切換 | 每 150 秒：60 秒純負載、30 秒加 coremark 與加密、30 秒全部閒置、30 秒每秒切換 |
| 效能比 | 純負載時整數雜湊的速度 ÷（開始校準時量的每 MHz 速度 × 測試頻率），中位數 < 0.5 或 > 1.6 算異常 |

- 優先權：nice 19、`oom_score_adj` 1000；不會餓死 tw-wdt 與 httpd。
- 狀態：`--status` 每 2 秒寫 JSON（先寫暫存檔再改名）。
- 模式：`--bg`（約 4 秒、2 個執行緒、2 MB）、`--quick`（15 秒，開始前檢查並量效能基準）、`--cal --warmup 秒 --duration 秒 --freq MHz --bpm N`。
- 故障注入：`--inject-calc 秒`（到時間強制回報算錯）。
- 結束碼：0 通過、1 算錯、2 效能異常、3 加密連線內容不符、4 子程序異常結束、5 無法執行。
- 校準時另外看核心訊息：`Oops`、`BUG:`、`Unhandled kernel unaligned access`、`Cache error` 等的數量變多也算算錯類（不看驅動的一般警告，避免誤判）。

## 5. 狀態機

保留頁的核心狀態：`idle → armed →（開機）running →（rc 確認）good`；嘗試次數用完 → `failed`。用途：`daily`／`cal_step`／`cal_confirm`／`cal_finish`。

```
                     按「開始」（現在的頻率先 --quick 檢查、停黑潮、nvram tw_oc_state=cal、tw_oc_prev）
                                         │ arm cal_step 基準+1級，正常重開
                                         ▼
   ┌──────────────► 校準模式開機：測 cur（熱機＋10 分鐘）─────────────────────────┐
   │ 通過：cur+1級                     │算錯：候選 F−1級         │當機（看門狗／panic） │
   │ arm cal_step                      ▼                          ▼ 開機在基準：候選 F−2級
   └────────────────────────── 候選 ≤ 基準？── 是 ──► 結果＝基準 ─┐
                                       │否                         │
                                       ▼                           │
              ┌──────────► 確認模式開機：測候選 1 小時              │
              │ 算錯 −1級／當機 −2級    │ 通過：結果＝候選           │
              └─────────────────────────┤                          │
                                        ▼                          ▼
                       arm cal_finish 基準，熱重開 ──► 在 1000 MHz 寫 nvram，arm daily 結果，熱重開
```

- 取消：`/tmp/tw_oc/cancel` → calrun 停掉測試，`end=cancel`，cal_finish → 回到 `tw_oc_prev`（這次測到更低的出錯頻率時用比較低的）。
- 測試程式無法執行：`end=error`、`why=setup`，同取消。
- 中途斷電：保留頁沒了，nvram 還是 `cal`。有進度紀錄 → 見下面「斷電型當機」；沒有 → 當成被打斷，回到 `tw_oc_prev`。

### 斷電型當機（2026-12-18 CR6608 實測後加入）

CR6608 正式校準 1020～1100 每級都通過，熱重開要進 1120 之後整台停住：燈全暗、機身是涼的，像完全關機，**硬體看門狗沒有讓它重開**。推論是 PLL 沒鎖定或 CPU 停住，看門狗的時脈也跟著停，這種當機只能靠使用者拔電。原本的做法進度只在保留頁，拔電後就沒了：冷開機當成「被打斷」回到 `tw_oc_prev`，1020～1100 的結果全部遺失。

現在的做法：

1. **記錄**：nvram `tw_oc_cald` 存一份保留頁的校準資料（`ph` 階段、`cur` 接下來要試的頻率、`log` 已測過的各級等）。只在「剛通過測試的頻率」或基準頻率寫，校準模式下寫入那一刻 `echo unlock > /proc/tw_oc`、`nvram commit`、`echo lock`（恢復開機時的鎖）：
   - 按「開始」：記下第一級（現在的頻率剛通過 `--quick` 檢查）；
   - 某一級通過、要熱重開試下一級：在剛通過的頻率記下一級；
   - 確認通過：記 `ph=finish`（斷電的話開機後直接補寫結果）；
   - 算錯要進確認階段：算錯的頻率不寫 Flash，先熱重開回基準頻率（`cal_finish`＋`relay=1`），在基準頻率記錄後再熱重開進確認階段（多一次重開，約 1 分鐘）；
   - 看門狗救回來的當機（`cal_after_crash`，在基準頻率）：記下要確認的頻率。
2. **冷開機接著做**（`cal_resume_after_power`）：紀錄的 `cur` 就是斷電前正在試的頻率 F。log 記 `F:hang`（確認階段是 `c-hang`），最低出錯頻率記 F，照「當機降兩級」：
   - 往上找的階段 → 用 F−2 級進確認階段 1 小時；確認時算錯再降 1 級、當機再降 2 級，最後完成；
   - 確認階段又斷電 → 再降兩級；降到 1000 就結束，結果用 1000（不會無限循環）。
3. **例外**：紀錄裡還沒有任何一級的結果（按「開始」後第一次熱重開就變冷開機）→ 分不出是第一級就停住，還是這台的開機程式會清掉保留頁，照舊當成被打斷、回到 `tw_oc_prev`。
4. 斷電不一定是當機（也可能剛好停電或有人拔插頭），這時正在試的那一級一樣會被記成當機，結果會保守一點；要重新找可以再按「再次完整測試」。
5. 網頁：「上次測試每一級的結果」顯示「1120 MHz 當機（整台停住，拔電後才恢復）」；路由器超過 15 分鐘沒回應時，提示拔電 10 秒再插回去，開機後會自動接著做完，不用再按「開始」。
- 校準中的重開一律直接 `reboot(RB_AUTOBOOT)`（走核心的重開通知，不經過 rc 的關機流程，不存設定到 Flash）。

日常：

- `tw_oc_check()`（rc watchdog 每 10 秒）：在高於基準的頻率（或有待寫的降頻、冷開機旗標）才驗算；第一次在開機 60 秒（有待寫）或 10 分鐘，之後每 10 分鐘，背景跑 `tw-oc bgcheck`。
- 算錯：保留頁記下「從、到、時間」，arm daily 低一級，直接熱重開（不在算錯的頻率寫 Flash）。新頻率開機後第一次驗算通過才寫 nvram（`tw_cpu_mhz`、`tw_oc_down`、`tw_oc_newfreq=1`）。
- 通過且開機滿 10 分鐘：`good`（嘗試次數歸零）、清 `tw_oc_newfreq`；時間不明的降頻紀錄補上大約時間。

## 6. 保留頁格式（4096 位元組、小端）

| 位移 | 大小 | 欄位 | 說明 |
|---|---|---|---|
| 0 | 4 | magic | 0x434f5754（"TWOC"） |
| 4 | 2 | version | 1 |
| 6 | 2 | size | 4096 |
| 8 | 4 | seq | 每寫一次 +1 |
| 12 | 4 | boot_count | 頁面有效的開機次數 |
| 16 | 1 | state | 0 idle、1 armed、2 running、3 good、4 failed |
| 17 | 1 | purpose | 0 none、1 daily、2 cal_step、3 cal_confirm、4 cal_finish |
| 18 | 1 | tries | 核心套用目標頻率前 +1；正常重開、`good` 歸零 |
| 19 | 1 | max_tries | 1～5（日常 2、校準 1） |
| 20 | 2 | target_mhz | 下次開機要用的頻率 |
| 22 | 2 | applied_mhz | 這次開機實際套用的頻率 |
| 24 | 1 | fail | 0 none、1 tries、2 range |
| 25 | 1 | flags | 保留 |
| 26 | 2 | data_len | 0～4032 |
| 28 | 32 | rsv | 保留 |
| 60 | 4 | crc | CRC-32（IEEE），涵蓋 0～59 與 data 的前 data_len 位元組 |
| 64 | 4032 | data | rc 的資料，可列印 ASCII，「k=v;k=v」 |

rc 的 data 欄位：`m`（full／quick）、`ph`（up／confirm／finish）、`cur`、`pass`、`F`、`Ft`（calc／crash／hang）、`err`（最低出錯頻率）、`cand`、`res`、`end`（ok／cancel／error）、`why`、`t0`（開始的 Unix 秒）、`el`（累計秒數，沒對時用）、`bpm`（每 MHz 的雜湊位元組／秒）、`prev`、`log`（`1020:ok,1040:calc,1020:c-ok`；`hang`＝整台停住、拔電後才知道）、`inj`（故障注入）、`relay`（1＝先回基準頻率記錄進度再進確認）；日常降頻待寫：`dnfrom`、`dnto`、`dnt`、`dnwhy`。

`/proc/tw_oc` 讀出 key=value（`enabled usable reason addr xtal_mhz step_mhz base_mhz max_mhz applied_mhz cpu_mhz pll_boot pll_set boot flash_locked wdt_early state purpose tries max_tries target_mhz fail boot_count seq data`）；寫入指令：`arm <用途> <MHz> <次數>`、`good`、`idle`、`data <文字>`、`unlock`（解除這次開機的 Flash 寫入鎖；救援用，rc 記錄校準進度時也會短暫解除）、`lock`（恢復開機時決定的鎖）。只改記憶體，不寫 Flash。

## 7. nvram

| 變數 | 預設 | 說明 |
|---|---|---|
| `tw_cpu_mhz` | 1000 | 要用的頻率 |
| `tw_oc_state` | 空白 | 空白＝沒校準過、`cal`＝校準中、`done`＝校準過 |
| `tw_oc_errmin` | 空白 | 校準時最低出錯的頻率 |
| `tw_oc_stablemax` | 空白 | 校準出的穩定極限 |
| `tw_oc_hist` | 空白 | 上次校準每一級的結果 |
| `tw_oc_down` | 空白 | 自動降頻紀錄「時間:從:到:原因」以空白分隔，最多 8 筆（原因 calc／crash／power；時間 0＝不明） |
| `tw_oc_date` | 空白 | 上次校準結束的 Unix 秒 |
| `tw_oc_last` | 空白 | 上次校準的結果：ok／cancel／interrupted／error:原因／moved／range |
| `tw_oc_prev` | （不註冊） | 校準前的頻率，校準結束就刪掉 |
| `tw_oc_dev` | （不註冊） | 校準結果屬於哪台（LAN MAC） |
| `tw_oc_newfreq` | （不註冊） | 1＝剛換頻率、還沒滿 10 分鐘；2＝期間已經斷電一次 |
| `tw_oc_bounce` | （不註冊） | 1＝冷開機後熱重開去套用目標頻率，還沒確認保留頁有留下來 |
| `tw_oc_cald` | （不註冊） | 校準中的進度紀錄（保留頁資料的副本，`ph`／`cur`／`log`…），斷電型當機後靠它接著做；校準結束就刪掉 |

這些變數**刻意不在 `variables.c` 註冊**：後台表單與 `start_apply.htm` 的 POST 都改不到，只有 rc 會寫（使用者不能自己選頻率）。

## 8. 實機結果與待確認

### CR6608（2026-12-18）

1. **保留頁位址**：原本的 0x0FDFF000（記憶體頂端 2 MB 內）熱重開後被 PB-Boot 蓋掉，ramoops（0x0FE00000）也在這一區，所以 pstore 一直是空的。用 devmem 寫標記實測：0x04000010、0x0F000010、0x0C000000 的保留頁留得住，0x08000010 被蓋掉。現在保留頁 0x0C000000、ramoops 0x04000000（1 MB）；只為了實測而保留的 0x08000000、0x0F000000 已拿掉。
2. **快速校準** `tw-oc start --quick --inject calc@1060,crash@1080` 完整走完：1020 通過、1040 通過、1060 算錯（注入）、1040 確認通過，狀態 good。路由器 uptime 與電腦時鐘 7 分鐘誤差 0 秒，PLL 確實有換。
3. **正式校準**：1020、1040、1060、1080、1100 每級 13 分鐘都通過；熱重開要進 1120 之後整台停住，硬體看門狗沒有讓它重開（燈全暗、機身是涼的）。拔電重插後冷開機回到 `tw_oc_prev`、`tw_oc_last=interrupted`，1020～1100 的結果全部遺失 → 加了第 5 節「斷電型當機」的處理。

### 還要實測

1. ramoops 搬到 0x04000000 後：`echo c > /proc/sysrq-trigger` 重開後 `/sys/fs/pstore` 有東西。
2. 斷電型當機：正式校準跑到整台停住、拔電重插後，網頁看到「1120 MHz 當機（整台停住，拔電後才恢復）」、自動用 F−2 級確認 1 小時並完成；`nvram get tw_oc_cald` 在校準中有內容、結束後清掉。可以用快速校準加 `crash@`／`calc@` 注入走一遍 relay 與記錄（真的斷電型當機只能靠高頻）。
3. 校準模式下記錄進度：`unlock`→`nvram commit`→`lock` 成功（記錄寫不進去時系統紀錄有「進度寫不進 nvram」），之後 `/proc/tw_oc` 的 `flash_locked=1`。
4. D3：保留頁 0x0FDFF000、ramoops 0x0FE00000 在 Breed 下熱重開留不留得住（D3 是 512 MB，不是記憶體頂端），PLL 換頻、看門狗交接（含 4-byte 模式）。
5. 原本的待確認項目（看門狗交接、PLL 低 4 位元、Flash 寫入鎖下 UBI 的行為）CR6608 這輪沒有看到問題，但沒有逐項檢查。

## 9. 實機測試用指令

```
cat /proc/tw_oc                         # 核心狀態
tw-oc status-json                       # 網頁看到的狀態
tw-oc start --quick                     # 快速校準（每級 30＋90 秒、確認 240 秒），只為了走狀態機
tw-oc start --quick --inject calc@1060,crash@1080
tw-oc bgcheck inject                    # 背景驗算假裝算錯（會降一級並熱重開）
tw-oc cancel
tw-octest --quick                       # 直接跑測試（不改任何東西）
echo unlock > /proc/tw_oc               # 救援：解除這次開機的 Flash 寫入鎖
```
