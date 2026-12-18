#!/bin/bash
# build.sh：建 MT7621 機型的 5.10 核心樹並編譯（試驗用：只編核心與模組，不做韌體、不發布）
# 機型用 BOARD 指定：NEWIFI3（預設）、CR660x。機型之間只差 dts、原廠 Wi-Fi 驅動、機型的 fragment 與 4.4 機型設定
#
# 核心樹 = vanilla 5.10.$KV
#        + OpenWrt 22.03 的 generic／ramips 補丁與檔案（MT7621 在 5.10 的平台支援，OpenWrt 上 Newifi D2 是開得了機的組合）
#        + padavan 的原廠驅動（raeth、硬體 NAT、Wi-Fi：Newifi3 是 mt76x2／mt76x3，CR660x 是 mt7915）、nvram、按鍵、netfilter 模組
#        + 硬體 NAT 核心掛勾（tools/kernel-probe/hooks-5.10.patch）
#        + 機型的 dts（tools/kernel-510/dts/<newifi3|cr660x>.dts）
# 設定 = 4.4 的機型設定＋台灣版差異 → OpenWrt mt7621 平台設定（去掉 openwrt-drop.txt）→ mt7621.fragment → <機型>.fragment → olddefconfig
#
# 結果放在 out/k510/：patches.txt（每個補丁套用結果）、config-final、build.log、errors.txt、summary.md
set -u
R=${GITHUB_WORKSPACE:-$(pwd)}
T=$R/tools/kernel-510
O=$R/out/k510
if [ -n "${RUNNER_TEMP:-}" ]; then
	W=$RUNNER_TEMP/k510
else
	W=$O
fi
KV=${KV:-5.10.276}
OWRT=$(grep -v '^#' "$T/openwrt.ref" | head -1)
PAD=$R/trunk/linux-4.4.x
BOARD=${BOARD:-NEWIFI3}
case "$BOARD" in
NEWIFI3)
	DTS=newifi3
	WIFI_DRV="mt76x2 mt76x2_ap mt76x3 mt76x3_ap"   # 要複製進核心樹的原廠 Wi-Fi 目錄
	WIFI_AP="mt76x2_ap mt76x3_ap"                  # 其中真正編譯的（有 Makefile 的那層）
	WIFI_GLUE=wireless-mediatek.Kconfig
	;;
CR660x)
	DTS=cr660x
	WIFI_DRV="mt7915 mt7915_ap"
	WIFI_AP="mt7915_ap"
	WIFI_GLUE=wireless-mediatek-mt7915.Kconfig
	;;
*) echo "Unsupported model: $BOARD (available: NEWIFI3, CR660x)"; exit 1 ;;
esac
DTB_SYM=DTB_TW_$(echo "$BOARD" | tr a-z A-Z)
echo "Model: $BOARD (dts: $DTS.dts, Wi-Fi: $WIFI_DRV)"
mkdir -p "$O/fail" "$W"
: > "$O/patches.txt"
# ── Toolchain: download if missing (make handles this, prepare must too) ──
TOOLCHAIN_NAME="${TOOLCHAIN:-mipsel-linux-musl}"
TOOLCHAIN_PATH="$R/toolchain/$TOOLCHAIN_NAME"
TOOLCHAIN_URL="${TOOLCHAIN_URL:-https://github.com/TurBoTse/padavan/releases/download/toolchain/$TOOLCHAIN_NAME.tar.xz}"

if [ ! -x "$TOOLCHAIN_PATH/bin/$TOOLCHAIN_NAME-gcc" ]; then
	echo "== Downloading toolchain $TOOLCHAIN_NAME ..."
	mkdir -p "$TOOLCHAIN_PATH"
	curl -fL --retry 3 --progress-bar "$TOOLCHAIN_URL" | tar -xJ -C "$TOOLCHAIN_PATH" || { echo "Toolchain download failed"; exit 1; }
fi
[ -x "$TOOLCHAIN_PATH/bin/$TOOLCHAIN_NAME-gcc" ] || { echo "ERROR: toolchain incomplete"; exit 1; }
export PATH="$TOOLCHAIN_PATH/bin:$PATH"
step() { echo "== $*"; echo "$*" > "$O/stage.txt"; }
mk() { make ARCH=mips CROSS_COMPILE=mipsel-linux-musl- "HOSTCFLAGS=-O2 -fcommon -w" "$@"; }

step "Downloading linux-$KV"
curl -fsSL --retry 3 "https://cdn.kernel.org/pub/linux/kernel/v5.x/linux-$KV.tar.xz" | tar xJ -C "$W" || { echo "Download failed"; exit 1; }
K=$W/linux-$KV

step "Fetching OpenWrt $OWRT (generic, ramips)"
git init -q "$W/owrt" && cd "$W/owrt" && git remote add origin https://github.com/openwrt/openwrt.git
git fetch -q --depth 1 --filter=blob:none origin "$OWRT" || { echo "Failed to fetch OpenWrt"; exit 1; }
git sparse-checkout set --no-cone /target/linux/generic/ /target/linux/ramips/ && git checkout -q FETCH_HEAD
OW=$W/owrt/target/linux

cd "$K" || exit 1
git init -q . && git add -A && git -c user.name=k -c user.email=k@k commit -qm vanilla && git tag vanilla   # 之後用 git diff 看改了什麼（12/6 補 tag：只 commit 沒有叫 vanilla 的 ref，diffstat 一直是空的）

step "Placing OpenWrt files"
cp -a "$OW/generic/files/." .
cp -a "$OW/ramips/files/." .

# 套補丁：先不帶 fuzz，不行再 fuzz 2；反向套得上表示 5.10.$KV 已經有了，跳過
# tools/kernel-510/refresh/<組>/<檔名> 存在就用它取代 OpenWrt 的同名補丁；skip.txt 列的直接跳過
apply_one() {
	local tag=$1 f=$2 p; p=$(basename "$f")
	[ -f "$T/refresh/$tag/$p" ] && f=$T/refresh/$tag/$p
	if grep -qxF "$tag/$p" "$T/skip.txt" 2>/dev/null; then echo "skip $tag/$p" >> "$O/patches.txt"; return; fi
	if patch -p1 -N -s -F0 --dry-run < "$f" > /dev/null 2>&1; then
		patch -p1 -N -s -F0 --no-backup-if-mismatch < "$f" > /dev/null && echo "ok $tag/$p" >> "$O/patches.txt"
	elif patch -p1 -N -s -F2 --dry-run < "$f" > /dev/null 2>&1; then
		patch -p1 -N -s -F2 --no-backup-if-mismatch < "$f" > /dev/null && echo "fuzz $tag/$p" >> "$O/patches.txt"
	elif patch -p1 -R -s -F0 --dry-run < "$f" > /dev/null 2>&1; then
		echo "already $tag/$p" >> "$O/patches.txt"
	else
		echo "FAIL $tag/$p" >> "$O/patches.txt"
		patch -p1 -N -F2 --dry-run < "$f" > "$O/fail/$tag--$p.log" 2>&1
	fi
}
for g in backport-5.10 pending-5.10 hack-5.10; do
	step "Applying patch OpenWrt generic/$g"
	for f in $(ls "$OW/generic/$g"/*.patch | sort); do apply_one "$g" "$f"; done
done
step "Applying OpenWrt ramips/patches-5.10"
for f in $(ls "$OW/ramips/patches-5.10"/*.patch | sort); do apply_one ramips "$f"; done
git add -A && git -c user.name=k -c user.email=k@k commit -qm openwrt && git tag openwrt

step "Processing padavan drivers and files"
cp -a "$PAD/drivers/net/ethernet/raeth" drivers/net/ethernet/
mkdir -p net/nat && cp -a "$PAD/net/nat/foe_hook" "$PAD/net/nat/hw_nat" net/nat/
for d in $WIFI_DRV; do cp -a "$PAD/drivers/net/wireless/mediatek/$d" drivers/net/wireless/mediatek/; done
cp "$PAD/include/net/ra_nat.h" include/net/
cp "$PAD/include/linux/tw_kcompat.h" include/linux/
mkdir -p arch/mips/include/asm/rt2880 && cp -a "$PAD/arch/mips/include/asm/rt2880/." arch/mips/include/asm/rt2880/
cp -a "$PAD/drivers/nvram" drivers/
# nvram 與原廠 Wi-Fi 共用的 flash 讀寫（mt_mtd_read_nm_wifi／mt_mtd_write_nm_wifi），4.4 也是內建
cp -a "$PAD/drivers/net/wireless/wifi_utility" drivers/net/wireless/
mkdir -p include/nvram && cp "$PAD/include/nvram/bcmnvram.h" include/nvram/
cp "$PAD/drivers/gpio/gpio-button-hotplug.c" drivers/gpio/
cp "$PAD/net/netfilter/xt_webstr.c" "$PAD/net/netfilter/xt_quota2.c" "$PAD/net/netfilter/xt_FULLCONENAT.c" net/netfilter/
cp "$PAD/include/uapi/linux/netfilter/xt_webstr.h" include/uapi/linux/netfilter/
cp "$PAD/include/linux/netfilter/xt_quota2.h" include/linux/netfilter/
cp -a "$PAD/net/shortcut-fe" net/
# 原廠 Wi-Fi 驅動用了 __DATE__／__TIME__，5.10 預設把 -Wdate-time 當錯誤（4.4 試編時也是這樣處理）
for d in $WIFI_AP; do echo 'ccflags-y += -Wno-error=date-time' >> drivers/net/wireless/mediatek/$d/Makefile; done
# 5.10 的 Kconfig 不認 ---help---
grep -rl --include='Kconfig*' -- '---help---' drivers/net/ethernet/raeth net/nat $(for d in $WIFI_DRV; do echo drivers/net/wireless/mediatek/$d; done) \
	| xargs -r sed -i 's/---help---/help/'

step "Wiring up Kconfig/Makefile"
# 插在檔案最後一個符合 pattern 的行之前
ins_before_last() { python3 - "$1" "$2" "$3" <<'PY'
import sys, re
path, pat, add = sys.argv[1], sys.argv[2], open(sys.argv[3]).read()
lines = open(path).read().split('\n')
idx = max(i for i, l in enumerate(lines) if re.match(pat, l))
lines[idx:idx] = add.rstrip('\n').split('\n')
open(path, 'w').write('\n'.join(lines))
PY
}
printf 'source "drivers/net/ethernet/raeth/Kconfig"\n' > "$W/eth.k"
ins_before_last drivers/net/ethernet/Kconfig '^endif # ETHERNET' "$W/eth.k"
echo 'obj-$(CONFIG_RAETH) += raeth/' >> drivers/net/ethernet/Makefile
cat "$T/glue/$WIFI_GLUE" >> drivers/net/wireless/mediatek/Kconfig
case "$BOARD" in
NEWIFI3) printf 'obj-$(CONFIG_MT76X3_AP) += mt76x3_ap/\nobj-$(CONFIG_MT76X2_AP) += mt76x2_ap/\n' >> drivers/net/wireless/mediatek/Makefile ;;
CR660x) printf 'obj-$(CONFIG_MT7915_AP) += mt7915_ap/\n' >> drivers/net/wireless/mediatek/Makefile ;;
esac
ins_before_last net/Kconfig '^endif' "$T/glue/net-nat.Kconfig"
ins_before_last net/Kconfig '^endif' "$T/glue/net-sfe.Kconfig"
echo 'obj-$(CONFIG_SHORTCUT_FE) += shortcut-fe/' >> net/Makefile
printf 'ifeq ($(CONFIG_RA_NAT_HW),y)\nobj-y += nat/foe_hook/\nendif\nobj-$(CONFIG_RA_HW_NAT) += nat/hw_nat/\n' >> net/Makefile
cat "$T/glue/netfilter.Kconfig" >> net/netfilter/Kconfig
printf 'obj-$(CONFIG_NETFILTER_XT_TARGET_FULLCONENAT) += xt_FULLCONENAT.o\nobj-$(CONFIG_NETFILTER_XT_MATCH_QUOTA2) += xt_quota2.o\nobj-$(CONFIG_NETFILTER_XT_MATCH_WEBSTR) += xt_webstr.o\n' >> net/netfilter/Makefile
echo 'obj-y += nvram/' >> drivers/Makefile
echo 'obj-y += wifi_utility/' >> drivers/net/wireless/Makefile
echo 'obj-y += gpio-button-hotplug.o' >> drivers/gpio/Makefile
cat "$T/glue/ralink.Kconfig" >> arch/mips/ralink/Kconfig
cp "$OW/ramips/dts/mt7621.dtsi" "$T/dts/$DTS.dts" "$T/dts/mt7621-spi-32m-layout.dtsi" arch/mips/boot/dts/ralink/
sed -i "1a dtb-\$(CONFIG_$DTB_SYM)\t+= $DTS.dtb" arch/mips/boot/dts/ralink/Makefile

step "Applying hardware NAT kernel hooks and usbnet driver patch"
patch -p1 -N -F2 --no-backup-if-mismatch < "$R/tools/kernel-probe/hooks-5.10.patch" > "$O/hooks-apply.log" 2>&1
echo $? > "$O/hooks-apply.rc"
step "Applying shortcut-fe kernel hooks"
python3 "$T/sfe-hooks.py" . > "$O/sfe-hooks.log" 2>&1
echo $? > "$O/sfe-hooks.rc"
cat "$O/sfe-hooks.log"
python3 "$T/uimage-ksz.py" . >> "$O/sfe-hooks.log" 2>&1 || echo 1 > "$O/sfe-hooks.rc"
python3 "$T/mt7621-oc.py" . >> "$O/sfe-hooks.log" 2>&1 || echo 1 > "$O/sfe-hooks.rc"
python3 "$T/mt7621-er35.py" . >> "$O/sfe-hooks.log" 2>&1 || echo 1 > "$O/sfe-hooks.rc"
python3 "$T/wext-olddrv.py" . >> "$O/sfe-hooks.log" 2>&1 || echo 1 > "$O/sfe-hooks.rc"
python3 "$T/mt7621-sched-clock.py" . >> "$O/sfe-hooks.log" 2>&1 || echo 1 > "$O/sfe-hooks.rc"
# 讀寫鎖換成 6.1 版：5.10 缺上游的交棒／漏喚醒修正，12/16 長測鎖沒人拿、等的程序卻永遠醒不來
cp "$T/files/kernel/locking/rwsem.c" kernel/locking/rwsem.c
git add -A && git -c user.name=k -c user.email=k@k commit -qm padavan && git tag padavan
git diff --stat vanilla openwrt | tail -1 > "$O/diffstat-openwrt.txt"
git diff --stat openwrt padavan | tail -1 > "$O/diffstat-padavan.txt"

step "Configuring"
CFG=$O/config-input
cp "$R/trunk/configs/boards/$BOARD/kernel-4.4.x.config" "$CFG"
overlay() {   # overlay <檔案> [排除規則檔]：後蓋前
	while read -r l; do
		case "$l" in
		"# CONFIG_"*" is not set") s=${l#\# }; s=${s% is not set} ;;
		CONFIG_*=*) s=${l%%=*} ;;
		*) continue ;;
		esac
		if [ -n "${2:-}" ] && echo "${s#CONFIG_}" | grep -qEf <(grep -v '^#' "$2"); then continue; fi
		sed -i "/^$s=/d;/^# $s is not set/d" "$CFG"; echo "$l" >> "$CFG"
	done < "$1"
}
overlay "$R/trunk/configs/tw/kernel-$BOARD.config"
overlay "$OW/ramips/mt7621/config-5.10" "$T/openwrt-drop.txt"
overlay "$T/mt7621.fragment"
overlay "$T/$DTS.fragment"
cp "$CFG" .config
mk olddefconfig > "$O/config.log" 2>&1 || { echo 設定失敗; tail -20 "$O/config.log"; }
cp .config "$O/config-final"
# fragment 裡的設定有沒有留下來（被依賴關係關掉的要列出來）。平台與機型 fragment 都查；
# 同一個符號兩份都有時以機型的為準（overlay 後蓋前），平台那行跳過
board_syms=$(sed -nE 's/^(# )?(CONFIG_[A-Za-z0-9_]+)( is not set|=).*/\2/p' "$T/$DTS.fragment")
for frag in "$T/mt7621.fragment" "$T/$DTS.fragment"; do
	while read -r l; do
		case "$l" in
		"# CONFIG_"*" is not set") s=${l#\# }; s=${s% is not set} ;;
		CONFIG_*=*) s=${l%%=*} ;;
		*) continue ;;
		esac
		[ "$frag" = "$T/mt7621.fragment" ] && echo "$board_syms" | grep -qxF "$s" && continue
		case "$l" in
		"# CONFIG_"*) grep -q "^$s=[ym]" .config && echo "should be off but is on: $s (in $(basename "$frag"))" ;;
		*) grep -qxF "$l" .config || echo "not applied: $l (in $(basename "$frag"); actual: $(grep -E "^$s=|^# $s is not set" .config))" ;;
		esac
	done < "$frag"
done > "$O/config-check.txt"
cat "$O/config-check.txt"

# MODE=prepare：只組核心樹和設定，交給韌體建置（.github/workflows/firmware-510.yml）
#   核心樹接到 trunk/linux-5.10.x，設定放成 configs/boards/<機型>/kernel-5.10.x.config，之後由 trunk/configure 套範本開關
if [ "${MODE:-}" = prepare ]; then
	# trunk/configure 用「在某行後面插入」的方式開超頻、cake；檔案裡若已有同一個符號的「is not set」排在後面，
	# 會蓋掉插入的值（Kconfig 後面的設定優先）。這幾個交給 configure 決定，跟 4.4 的板子設定一樣不放。
	sed -e '/^CONFIG_MT7621_OC=/d;/^# CONFIG_MT7621_OC is not set/d;/^CONFIG_MT7621_CPU_FREQ=/d' \
	    -e '/^CONFIG_NET_SCH_CAKE=/d;/^# CONFIG_NET_SCH_CAKE is not set/d' \
	    .config > "$R/trunk/configs/boards/$BOARD/kernel-5.10.x.config"
	mk mrproper > /dev/null 2>&1
	# 核心樹是 git（看 diff 用），setlocalversion 會在版本後面加「+」（5.10.276+）。放空的 .scmversion 就不加
	touch .scmversion
	rm -rf "$R/trunk/linux-5.10.x" && ln -s "$K" "$R/trunk/linux-5.10.x"
	echo "Kernel tree moved into trunk/linux-5.10.x"
	exit 0
fi

step "Building vmlinux and modules"
touch .scmversion
mk -k -j"$(nproc)" vmlinux modules > "$O/build.log" 2>&1
echo $? > "$O/build.rc"
grep -nE ': (fatal )?error:|undefined reference|Error [0-9]+|ERROR: modpost' "$O/build.log" | sort -u > "$O/errors.txt"
grep -nE ': warning:' "$O/build.log" | sed -E 's/^[0-9]+://' | sort -u > "$O/warnings.txt"
ls -l vmlinux 2>/dev/null > "$O/vmlinux.txt"
[ -f vmlinux ] && mipsel-linux-musl-size vmlinux >> "$O/vmlinux.txt"
find . -name '*.ko' | sort > "$O/modules.txt"
# 每個模組去掉除錯資訊後的大小（韌體裡放的是這個）
mkdir -p "$W/strip"
for k in $(cat "$O/modules.txt"); do
	cp "$k" "$W/strip/m.ko" && mipsel-linux-musl-strip --strip-unneeded "$W/strip/m.ko" 2>/dev/null
	printf '%s	%s
' "$(stat -c %s "$W/strip/m.ko")" "${k#./}"
done | sort -rn > "$O/modules-size.txt"
cp arch/mips/boot/dts/ralink/$DTS.dtb "$O/" 2>/dev/null
# 重點目標有沒有編出來
for f in drivers/net/ethernet/raeth net/nat/foe_hook net/nat/hw_nat $(for d in $WIFI_AP; do echo drivers/net/wireless/mediatek/$d; done) drivers/mtd/nand/raw/mt7621_nand drivers/mtd/ubi fs/ubifs 	drivers/nvram drivers/net/wireless/wifi_utility drivers/gpio/gpio-button-hotplug net/netfilter/xt_webstr net/netfilter/xt_quota2 net/netfilter/xt_FULLCONENAT net/shortcut-fe 	drivers/staging/mt7621-pci drivers/spi/spi-mt7621 drivers/watchdog/mt7621_wdt drivers/gpio/gpio-mt7621 drivers/mtd/mtdsplit; do
	out=$(ls -d $f.o $f.ko $f/built-in.a $f/*.ko 2>/dev/null | tr '
' ' ')
	printf '%s\t%s\n' "$f" "${out:-（none）}"
done > "$O/targets.txt"
git diff padavan > "$O/after-build.diff" 2>/dev/null

step "Report"
{
	echo "# 5.10 kernel build results ($BOARD, linux-$KV + OpenWrt $OWRT)"
	echo
	echo "## Patches"
	awk '{print $1}' "$O/patches.txt" | sort | uniq -c
	echo
	grep '^FAIL' "$O/patches.txt" || true
	echo
	echo "hooks applied rc=$(cat "$O/hooks-apply.rc"), shortcut-fe hooks rc=$(cat "$O/sfe-hooks.rc")"
	echo
	echo "## Config check"
	cat "$O/config-check.txt"
	echo
	echo "## Build"
	echo "rc=$(cat "$O/build.rc"), $(wc -l < "$O/errors.txt") error lines, $(wc -l < "$O/warnings.txt") warning kinds"
	cat "$O/vmlinux.txt"
	echo "modules: $(wc -l < "$O/modules.txt")"
	echo
	echo "## Key targets"
	cat "$O/targets.txt"
	echo
	head -60 "$O/errors.txt"
} > "$O/summary.md"
cat "$O/summary.md"
