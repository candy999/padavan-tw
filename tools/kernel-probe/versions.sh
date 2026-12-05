#!/bin/bash
# versions.sh：輸出 versions=[...]（GitHub Actions 的 matrix），每個系列取 kernel.org 上的最後一版
set -eu
declare -A IDX
for m in 4 5 6; do IDX[$m]=$(curl -fsSL --retry 3 "https://cdn.kernel.org/pub/linux/kernel/v$m.x/"); done
list="4.4.198 4.4.302"
series="4.5 4.6 4.7 4.8 4.9 4.10 4.11 4.12 4.13 4.14 4.15 4.16 4.17 4.18 4.19 4.20
5.0 5.1 5.2 5.3 5.4 5.5 5.6 5.7 5.8 5.9 5.10 5.11 5.12 5.13 5.14 5.15 6.1 6.6 6.12"
for s in $series; do
	m=${s%%.*}; esc=${s//./\\.}
	v=$(grep -oE "linux-$esc(\.[0-9]+)?\.tar\.xz" <<<"${IDX[$m]}" | sed -E 's/^linux-//; s/\.tar\.xz$//' | sort -uV | tail -1)
	[ -n "$v" ] && list="$list $v"
done
printf 'versions=%s\n' "$(python3 -c 'import json,sys; print(json.dumps(sys.argv[1:]))' $list)"
