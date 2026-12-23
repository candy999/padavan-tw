#!/bin/sh
# padavan-tw：斷線自動處理的排程測試（tw_wanbk_core.h，純邏輯，不到 1 秒）。用法：sh trunk/user/rc/tests/tw-wanbk-host-test.sh
set -eu
SRC=$(cd "$(dirname "$0")/../src" && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
${CC:-gcc} -O1 -Wall -Werror -I"$SRC" -o "$W/t.exe" "$(dirname "$0")/tw_wanbk_test.c"
"$W/t.exe"
