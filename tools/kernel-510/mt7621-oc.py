#!/usr/bin/env python3
# mt7621-oc.py <核心樹>：MT7621 自動超頻（tw-oc，CONFIG_MT7621_OC）接進 5.10 核心樹。設計見 docs/AUTO-OC.md。
#
# 以前（4.4 與 5.10 第一版）：ralink_clk_init 讀到 CPU PLL（MPLL18，0x648）後，把低 11 位元換成寫死的
# CONFIG_MT7621_CPU_FREQ（0x312 = 40 MHz 晶振時的 1000 MHz）再寫回去。25 MHz 晶振的板子同一個值會變 1250 MHz。
# 現在：同一個錨點改成呼叫 tw_oc_clk_init()（arch/mips/ralink/tw-oc.c），由它依「目標 MHz ＋ 偵測到的晶振」
# 計算 PLL 值、加遮罩與範圍檢查、讀寫保留記憶體頁、套用高頻前先開硬體看門狗，並提供 /proc/tw_oc。
#
# 這個腳本做的事（錨點找不到就失敗退出）：
#   1. 放檔案：tools/kernel-510/files/arch/mips/ralink/tw-oc.c、files/include/linux/tw_oc.h
#   2. arch/mips/ralink/Makefile：obj-$(CONFIG_MT7621_OC) += tw-oc.o
#   3. arch/mips/ralink/mt7621.c：讀 CPU PLL 那一行後面呼叫 tw_oc_clk_init()
#   4. drivers/mtd/mtdcore.c：mtd_erase、mtd_write_oob 外面包一層，tw_oc_flash_locked() 時回 -EROFS
#      （校準中跑在還沒證明算得對的頻率時，保證完全不寫 Flash；沒開 CONFIG_MT7621_OC 時是恆為假的 inline）
# 沒開 CONFIG_MT7621_OC 時 mt7621.c 的程式碼不變、tw-oc.o 不編。
import os, re, shutil, sys

root = sys.argv[1]
here = os.path.dirname(os.path.abspath(__file__))

def rd(rel):
    return open(os.path.join(root, rel), encoding='utf-8', newline='').read()

def wr(rel, s):
    open(os.path.join(root, rel), 'w', encoding='utf-8', newline='').write(s)

# --- 1. 檔案 ---
for rel in ('arch/mips/ralink/tw-oc.c', 'include/linux/tw_oc.h'):
    src = os.path.join(here, 'files', rel)
    if not os.path.isfile(src):
        sys.exit('mt7621-oc: 找不到 ' + src)
    shutil.copyfile(src, os.path.join(root, rel))

# --- 2. Makefile ---
rel = 'arch/mips/ralink/Makefile'
s = rd(rel)
if 'tw-oc.o' not in s:
    if not re.search(r'^obj-\$\(CONFIG_SOC_MT7621\)\s*\+=\s*mt7621\.o', s, re.M):
        sys.exit('mt7621-oc: arch/mips/ralink/Makefile 找不到 mt7621.o')
    s = s.rstrip('\n') + '\n\n# padavan-tw：自動超頻（tools/kernel-510/mt7621-oc.py）\nobj-$(CONFIG_MT7621_OC) += tw-oc.o\n'
    wr(rel, s)

# --- 3. mt7621.c ---
rel = 'arch/mips/ralink/mt7621.c'
s = rd(rel)
if 'tw_oc_clk_init' not in s:
    add = (r'\1'
           '#ifdef CONFIG_MT7621_OC\n'
           '\t\t/* padavan-tw：自動超頻（tw-oc.c）：依晶振與保留頁決定頻率並寫入 PLL（見 tools/kernel-510/mt7621-oc.py） */\n'
           '\t\tpll = tw_oc_clk_init(pll, xtal_clk);\n'
           '#endif\n')
    s, n = re.subn(r'(\n\t*pll = rt_memc_r32\(MEMC_REG_CPU_PLL\);\n)', add, s, count=1)
    if n != 1:
        sys.exit('mt7621-oc: 找不到 ralink_clk_init 讀 CPU PLL 的那一行')
    # xtal_clk 要在讀 PLL 之前算好（OpenWrt 322 補丁的結構）
    i_x = s.find('xtal_clk = 25 * 1000 * 1000;')
    i_p = s.find('tw_oc_clk_init(pll, xtal_clk)')
    if i_x < 0 or i_x > i_p:
        sys.exit('mt7621-oc: ralink_clk_init 的晶振判斷不在讀 PLL 之前，結構跟預期不同')
    s, n = re.subn(r'(\n#include <asm/mach-ralink/mt7621\.h>\n)', r'\1#include <linux/tw_oc.h>\n', s, count=1)
    if n != 1:
        sys.exit('mt7621-oc: mt7621.c 找不到 #include <asm/mach-ralink/mt7621.h>')
    wr(rel, s)

# --- 4. mtdcore.c：校準中鎖住 Flash 寫入 ---
rel = 'drivers/mtd/mtdcore.c'
s = rd(rel)
if 'tw_oc_flash_locked' not in s:
    s, n = re.subn(r'(\n#include <linux/mtd/mtd\.h>\n)', r'\1#include <linux/tw_oc.h>\n', s, count=1)
    if n != 1:
        sys.exit('mt7621-oc: mtdcore.c 找不到 #include <linux/mtd/mtd.h>')
    wraps = [
        (r'\nint mtd_erase\(struct mtd_info \*mtd, struct erase_info \*instr\)\n\{\n',
         'static int tw_mtd_erase(struct mtd_info *mtd, struct erase_info *instr);\n\n'
         '/* padavan-tw：自動超頻校準中、跑在還沒證明算得對的頻率時不抹除 Flash（tools/kernel-510/mt7621-oc.py） */\n'
         'int mtd_erase(struct mtd_info *mtd, struct erase_info *instr)\n{\n'
         '\tif (tw_oc_flash_locked())\n\t\treturn -EROFS;\n'
         '\treturn tw_mtd_erase(mtd, instr);\n}\n\n'
         'static int tw_mtd_erase(struct mtd_info *mtd, struct erase_info *instr)\n{\n'),
        (r'\nint mtd_write_oob\(struct mtd_info \*mtd, loff_t to,\s*\n\s*struct mtd_oob_ops \*ops\)\n\{\n',
         'static int tw_mtd_write_oob(struct mtd_info *mtd, loff_t to, struct mtd_oob_ops *ops);\n\n'
         '/* padavan-tw：同上，不寫入 Flash（mtd_write 也經過這裡） */\n'
         'int mtd_write_oob(struct mtd_info *mtd, loff_t to, struct mtd_oob_ops *ops)\n{\n'
         '\tif (tw_oc_flash_locked())\n\t\treturn -EROFS;\n'
         '\treturn tw_mtd_write_oob(mtd, to, ops);\n}\n\n'
         'static int tw_mtd_write_oob(struct mtd_info *mtd, loff_t to, struct mtd_oob_ops *ops)\n{\n'),
    ]
    for pat, rep in wraps:
        s, n = re.subn(pat, lambda m, rep=rep: '\n' + rep, s, count=1)
        if n != 1:
            sys.exit('mt7621-oc: mtdcore.c 找不到 ' + pat.split('(')[0].strip())
    # mtd_write 要經過 mtd_write_oob（5.10 的結構），才會被上面擋到
    m = re.search(r'\nint mtd_write\(struct mtd_info \*mtd.*?\n\}\n', s, re.S)
    if not m or 'mtd_write_oob(' not in m.group(0):
        sys.exit('mt7621-oc: mtdcore.c 的 mtd_write 沒有呼叫 mtd_write_oob，鎖不住')
    wr(rel, s)

print('mt7621-oc: tw-oc.c 放進 arch/mips/ralink；mt7621.c 呼叫 tw_oc_clk_init；mtdcore.c 加上校準中的 Flash 寫入鎖')
