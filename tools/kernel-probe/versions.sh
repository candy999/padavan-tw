#!/bin/bash
# versions.sh：輸出 versions=[...]（GitHub Actions 的 matrix），每個系列取 kernel.org 上的最後一版
set -eu
declare -A IDX
for m in 4 5 6; do IDX[$m]=$(curl -fsSL --retry 3 "https://cdn.kernel.org/pub/linux/kernel/v$m.x/"); done
list="4.4.198 4.4.302"
# 移植驗證：只編 4.4 基準、4.4 CIP 尾版、目標 5.10 與備案 6.1
series="5.10 6.1"
for s in $series; do
	m=${s%%.*}; esc=${s//./\\.}
	v=$(grep -oE "linux-$esc(\.[0-9]+)?\.tar\.xz" <<<"${IDX[$m]}" | sed -E 's/^linux-//; s/\.tar\.xz$//' | sort -uV | tail -1)
	[ -n "$v" ] && list="$list $v"
done
printf 'versions=%s\n' "$(python3 -c 'import json,sys; print(json.dumps(sys.argv[1:]))' $list)"
