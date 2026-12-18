# 自行編譯

用 GitHub Actions（建議）：按右上角 **Fork**，到你 Fork 的 **Actions** 頁面啟用 workflow，選 **Firmware 5.10** → **Run workflow**，大約一小時後在該次執行的 **Artifacts** 下載 `.trx`（保留 14 天）。

在自己的電腦（Ubuntu 24.04）：

```bash
sudo apt-get install -y make cmake 7zip  bison flex gperf help2man libtool-bin texinfo python3-docutils autopoint gettext ccache autoconf automake liblzma-dev libltdl-dev liblzo2-dev liblz4-dev
```

5.10 另外要這幾個套件：

```bash
sudo apt-get install -y bc libssl-dev libelf-dev kmod pkg-config libgcrypt20-dev
```

先組出 5.10 核心樹（下載 kernel.org 5.10.276 與 OpenWrt 的 MT7621 補丁，再放入 padavan 的驅動），再編韌體：

```bash
BOARD=NEWIFI3 MODE=prepare bash tools/kernel-510/build.sh
```

```bash
make NEWIFI3-K510
```

小米 CR660x 換成 `BOARD=CR660x MODE=prepare bash tools/kernel-510/build.sh` 與 `make CR660x-K510`（換機型要重新 prepare）。要超頻版就加 `OC=1000`。第一次會自動下載預編好的 musl 工具鏈。韌體會出現在 `trunk/images/`。其他 4.4 的機型（`make K2P` 等）請到 `legacy/4.4` 分支編譯。

設定檔的組合方式：

1. `trunk/configs/templates/<機型>.config`：上游的機型設定，**保持不改**，方便之後同步 TurBoTse
2. `trunk/configs/tw/common.config`：台灣版共用設定（所有機型都套用）
3. `trunk/configs/tw/<機型>.config`：機型專屬調整（有才套用）

後面的值會覆蓋前面的值。要調整功能，改第 2 或第 3 個檔案裡的 `CONFIG_FIRMWARE_INCLUDE_*`。

---
[← 回首頁](../README.md)
