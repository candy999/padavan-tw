#!/bin/bash
# prep.sh：下載 vanilla 4.4.198，跟 trunk/linux-4.4.x 比，產生 out/prep/core.patch（padavan 自己的改動，含新增檔案）
set -eu
W=$RUNNER_TEMP/prep; O=$GITHUB_WORKSPACE/out/prep
mkdir -p "$W" "$O"
curl -fsSL --retry 3 https://cdn.kernel.org/pub/linux/kernel/v4.x/linux-4.4.198.tar.xz | tar xJ -C "$W"
cp -a "$GITHUB_WORKSPACE/trunk/linux-4.4.x" "$W/pad"
cd "$W"
# --no-dereference：arch/*/boot/dts/include 是符號連結，不跟進去免得同一批檔案算好幾次
# --unidirectional-new-file：padavan 新增的檔案當成從空檔新增；padavan 拿掉的檔案只列在 Only in，不產生刪除補丁
LC_ALL=C diff -ur --no-dereference --unidirectional-new-file linux-4.4.198 pad > "$O/core.patch" || true
grep -c '^diff -ur' "$O/core.patch" > "$O/files.txt" || true
grep '^Only in linux-4.4.198' "$O/core.patch" > "$O/removed.txt" || true
grep '^Binary files' "$O/core.patch" > "$O/binary.txt" || true
echo "改動檔案 $(cat "$O/files.txt")；padavan 拿掉的 $(wc -l < "$O/removed.txt")；二進位 $(wc -l < "$O/binary.txt")；補丁 $(du -h "$O/core.patch" | cut -f1)"
