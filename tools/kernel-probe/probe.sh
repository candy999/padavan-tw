#!/bin/bash
# probe.sh <版本>：在 vanilla <版本> 上套 padavan 的核心改動，再試編 Newifi3 用到的原廠驅動，結果寫到 out/<版本>/result.json
set -u
V=$1; R=$GITHUB_WORKSPACE; O=$R/out/$V; W=$RUNNER_TEMP/k; P=$R/tools/kernel-probe/probe.py
DRV="drivers/net/ethernet/raeth net/nat/foe_hook net/nat/hw_nat drivers/net/wireless/mediatek/mt76x2_ap drivers/net/wireless/mediatek/mt76x3_ap"
mkdir -p "$O" "$W"
CFG=$O/newifi3.config
cp "$R/trunk/configs/boards/NEWIFI3/kernel-4.4.x.config" "$CFG"
# 跟 trunk/configure 一樣疊上台灣版差異（configs/tw/kernel-NEWIFI3.config），例如硬體 NAT 表 4K
while read -r l; do
	case "$l" in
	"# CONFIG_"*" is not set") s=${l#\# }; s=${s% is not set} ;;
	CONFIG_*=*) s=${l%%=*} ;;
	*) continue ;;
	esac
	sed -i "/^$s=/d;/^# $s is not set/d" "$CFG"; echo "$l" >> "$CFG"
done < "$R/trunk/configs/tw/kernel-NEWIFI3.config"
mipsel-linux-musl-gcc --version | head -1 > "$O/gcc.txt"
m=${V%%.*}
echo "== 下載 linux-$V"
if ! curl -fsSL --retry 3 "https://cdn.kernel.org/pub/linux/kernel/v$m.x/linux-$V.tar.xz" | tar xJ -C "$W"; then
	echo download > "$O/stage-failed.txt"; python3 "$P" result "$W" "$O" "$V" "$DRV"; exit 0
fi
K=$W/linux-$V; cd "$K"
# vanilla 本身定義的 Kconfig 符號（之後判斷哪些是 padavan 才有的）
grep -rhoE '^[[:space:]]*(menu)?config[[:space:]]+[A-Za-z0-9_]+' --include='Kconfig*' . | awk '{print $NF}' | sort -u > "$O/vanilla-syms.txt"

# 官方核心本身對 MT7621 的支援（有就記下來）
for f in arch/mips/ralink/mt7621.c arch/mips/boot/dts/ralink/mt7621.dtsi drivers/staging/mt7621-dts drivers/staging/mt7621-pci \
	drivers/pci/controller/pcie-mt7621.c drivers/staging/mt7621-eth drivers/net/ethernet/mediatek/mtk_eth_soc.c drivers/net/dsa/mt7530.c \
	drivers/staging/mt7621-pinctrl drivers/pinctrl/ralink/pinctrl-mt7621.c drivers/gpio/gpio-mt7621.c drivers/spi/spi-mt7621.c \
	drivers/clk/ralink/clk-mt7621.c drivers/phy/ralink/phy-mt7621-pci.c drivers/staging/mt7621-pci-phy drivers/net/wireless/mediatek/mt76/mt7603 \
	drivers/net/wireless/mediatek/mt76/mt76x2 drivers/net/ethernet/mediatek/mtk_ppe.c; do
	[ -e "$f" ] && echo "$f"
done > "$O/platform.txt"
grep -q 'SOC_MT7621' arch/mips/ralink/Kconfig 2>/dev/null && echo "Kconfig:SOC_MT7621" >> "$O/platform.txt"

MODE=${PROBE_MODE:-full}; echo "$MODE" > "$O/mode.txt"
echo "== 套 padavan 的核心改動（$MODE）"
python3 "$P" apply "$R/out/prep/core.patch" "$K" "$O" "$MODE"

echo "== 設定（Newifi3 的 kernel-4.4.x.config → olddefconfig）"
# 原廠無線驅動靠 wireless extensions；新核心沒有驅動 select 就會關掉，這裡固定打開，免得錯誤被設定蓋過
cat >> init/Kconfig <<'EOF'

config PROBE_FORCE_WEXT
	bool
	default y
	select WIRELESS_EXT
	select WEXT_PRIV
	select WEXT_SPY
EOF
mk() { make ARCH=mips CROSS_COMPILE=mipsel-linux-musl- "HOSTCFLAGS=-O2 -fcommon -w" "$@"; }
cp "$CFG" .config
if ! mk olddefconfig > "$O/config.log" 2>&1; then
	# Kconfig 語法跟不上：先把舊寫法 ---help--- 換成 help，再不行就不讀 padavan 新增的 Kconfig
	echo "olddefconfig 失敗，改 ---help---" >> "$O/config-fallback.txt"
	grep -E '/Kconfig[^/]*$' "$O/created.txt" | while read -r f; do [ -f "$f" ] && sed -i 's/---help---/help/' "$f"; done
	cp "$CFG" .config
	if ! mk olddefconfig >> "$O/config.log" 2>&1; then
		echo "仍失敗，拿掉 padavan 新增 Kconfig 的 source" >> "$O/config-fallback.txt"
		grep -E '/Kconfig[^/]*$' "$O/created.txt" | while read -r f; do
			grep -rlF --include='Kconfig*' "$f" . | while read -r p; do sed -i "\\#source[[:space:]]*\"\\?$f\"\\?#d" "$p"; done
		done
		cp "$CFG" .config
		mk olddefconfig >> "$O/config.log" 2>&1 || echo config > "$O/stage-failed.txt"
	fi
fi
cp .config "$O/config-final.txt" 2>/dev/null

echo "== modules_prepare"
mk -j"$(nproc)" modules_prepare > "$O/prepare.log" 2>&1; echo $? > "$O/prepare.rc"

echo "== 試編原廠驅動"
python3 "$P" force "$CFG" "$K" "$O"
mapfile -t FV < "$O/force-vars.txt"
for d in $DRV; do
	n=${d//\//_}
	mf=$d/Makefile; [ -f "$d/Kbuild" ] && mf=$d/Kbuild
	if [ ! -f "$mf" ]; then echo "沒有 $d" > "$O/build-$n.log"; echo 99 > "$O/build-$n.rc"; continue; fi
	# 用外部模組方式（M=）編：padavan 的頂層 Makefile 把 build-dir 寫成 :=，「make 目錄/」在它的樹上會壞；
	# M= 只編 obj-m，所以把 obj-y（raeth、foe_hook 是內建）也改成模組來編，只為了看編不編得過
	printf '\nccflags-y += -include $(srctree)/probe_autoconf.h -Wno-error=date-time\nobj-m := $(obj-m) $(obj-y)\nobj-y :=\n' >> "$mf"
	mk -k -j"$(nproc)" "${FV[@]}" M="$K/$d" modules > "$O/build-$n.log" 2>&1; echo $? > "$O/build-$n.rc"
done
# 核心掛勾草稿（hooks-<系列>.patch，例如 5.10.276 → hooks-5.10.patch）：套上去，只編那幾個核心檔
HP=$R/tools/kernel-probe/hooks-${V%.*}.patch
if [ -f "$HP" ]; then
	echo "== 套核心掛勾 $(basename "$HP")"
	patch -p1 -N --no-backup-if-mismatch < "$HP" > "$O/hooks-apply.log" 2>&1; echo $? > "$O/hooks-apply.rc"
	objs=$(grep -E '^\+\+\+ b/' "$HP" | sed -E 's#^\+\+\+ b/([^[:space:]]+)\.c.*#\1.o#')
	mk -k KCFLAGS="-include $K/probe_autoconf.h" $objs > "$O/hooks-build.log" 2>&1; echo $? > "$O/hooks-build.rc"
	grep -E ': (fatal )?error:' "$O/hooks-build.log" | sort -u > "$O/hooks-errors.txt"
	echo "掛勾：套用 rc=$(cat "$O/hooks-apply.rc")、編譯 rc=$(cat "$O/hooks-build.rc")、錯誤 $(wc -l < "$O/hooks-errors.txt") 個"
fi
python3 "$P" result "$K" "$O" "$V" "$DRV"
tail -c 3000 "$O/result.json"
