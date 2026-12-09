#!/bin/bash
# deps.sh：照 Newifi3 的設定把 padavan 的 4.4 核心整個編一次（-k，少數檔案編不過也繼續），
# 從 .*.cmd 取出實際編到的原始檔與標頭，寫 out/deps/deps.txt（相對路徑，一行一個）
set -u
R=$GITHUB_WORKSPACE; O=$R/out/deps; export K=$RUNNER_TEMP/pad
mkdir -p "$O"
cp -a "$R/trunk/linux-4.4.x" "$K"; cd "$K"
cp "$R/trunk/configs/boards/NEWIFI3/kernel-4.4.x.config" .config
mk() { make ARCH=mips CROSS_COMPILE=mipsel-linux-musl- "HOSTCFLAGS=-O2 -fcommon -w" "$@"; }
mk olddefconfig > "$O/config.log" 2>&1
mk -k -j"$(nproc)" vmlinux modules > "$O/build.log" 2>&1; echo $? > "$O/build.rc"
find . -name '.*.cmd' -print0 | xargs -0 cat | python3 -c '
import sys, re, os
out = set()
for ln in sys.stdin:
    ln = ln.strip().rstrip("\\").strip()
    for tok in ln.split():
        if tok.startswith("$(wildcard") or tok.endswith(":=") or tok in (":=", "\\"): continue
        tok = tok.rstrip(")")
        if re.search(r"\.(c|h|S|lds|dts|dtsi)$", tok):
            p = os.path.normpath(tok)
            if p.startswith("/"):
                k = os.environ["K"] + "/"
                if not p.startswith(k): continue
                p = p[len(k):]
            out.add(p)
print("\n".join(sorted(out)))
' > "$O/deps.txt"
echo "用到的檔案 $(wc -l < "$O/deps.txt")；編譯結束碼 $(cat "$O/build.rc")；錯誤 $(grep -c ' error: ' "$O/build.log")"
grep -E '\*\*\* \[' "$O/build.log" | head -20
