#!/usr/bin/env python3
# uimage-ksz.py <核心樹>：讓 5.10 的 mtdsplit 認得 padavan 韌體標頭裡的「核心大小」
#
# padavan 的韌體是一個 uImage：資料區 = lzma 核心 + 對齊填充 + squashfs 根檔案系統，ih_size 是整包的大小。
# 核心有多大放在名稱欄位最後 4 個位元組（ih_ksz，含 64 位元組標頭；見 trunk/tools/mkimage 的 -k 與
# vendors/Ralink/Makefile 的 KRN_SIZE）。4.4 的 mtdsplit_uimage.c 用 ih_ksz 切 kernel／rootfs；
# OpenWrt 5.10 的版本用 ih_size，會把整包當核心，找不到 rootfs，開機掛不上根目錄。
# 這裡改成：ih_ksz 不是 0 就用它，否則照原本的 ih_size（一般 uImage 名稱短，最後 4 位元組是 0）。
import re, sys, os

p = os.path.join(sys.argv[1], 'drivers/mtd/mtdsplit/mtdsplit_uimage.c')
s = open(p).read()

s, n = re.subn(r'\n(\s*)uint8_t(\s+)ih_name\[IH_NMLEN\];([^\n]*)\n',
               r'\n\1uint8_t\2ih_name[IH_NMLEN - 4];\3\n\1uint32_t\2ih_ksz;\t\t/* padavan：核心部分大小（含標頭） */\n', s, count=1)
if n != 1:
    sys.exit('uimage-ksz: 找不到 struct uimage_header 的 ih_name')

# OpenWrt 22.03 是 `sizeof(*header) + be32_to_cpu(header->ih_size) + header_offset + extralen;`（較舊的是 `+ ret`）。
# 後面加的項目照抄，只把「標頭＋ih_size」換成 ih_ksz（ih_ksz 已含標頭）。
# 12/6 之前寫死 `+ ret`，在 22.03 上一直沒套到（build.sh 只記 rc、沒擋），現在工作流程會擋。
s, n = re.subn(r'uimage_size = sizeof\(\*header\)\s*\+\s*be32_to_cpu\(header->ih_size\)((?:\s*\+\s*\w+)+);',
               r'uimage_size = header->ih_ksz ? be32_to_cpu(header->ih_ksz)\1 :' '\n'
               r'\t\t\t\tsizeof(*header) + be32_to_cpu(header->ih_size)\1;', s, count=1)
if n != 1:
    sys.exit('uimage-ksz: 找不到 uimage_size 的計算')

open(p, 'w').write(s)
print('uimage-ksz: mtdsplit_uimage.c 改用 ih_ksz')
