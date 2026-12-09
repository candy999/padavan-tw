#!/usr/bin/env python3
# mt7621-oc.py <核心樹>：把 4.4 的 MT7621 超頻（CONFIG_MT7621_OC）搬到 5.10
#
# 4.4 在 arch/mips/ralink/mt7621.c 的 ralink_clk_init 裡，讀 DRAMC 的 CPU PLL（MPLL18，0x648）之後
# 把低 11 位元換成 CONFIG_MT7621_CPU_FREQ（0x312 = 1000 MHz）再寫回去，接著用新值算 CPU 時脈與計時器頻率。
# 5.10（OpenWrt 322-mt7621-fix-cpu-clk-add-clkdev.patch）的 ralink_clk_init 結構相同，
# 讀 PLL 的那一行是 `pll = rt_memc_r32(MEMC_REG_CPU_PLL);`，在它後面做一樣的事。
# 沒開 CONFIG_MT7621_OC 時程式碼不變。錨點找不到就失敗退出。
import re, sys, os

p = os.path.join(sys.argv[1], 'arch/mips/ralink/mt7621.c')
s = open(p).read()

add = (r'\1'
       '#ifdef CONFIG_MT7621_OC\n'
       '\t\t{\n'
       '\t\t\tunsigned int oc;\n'
       '\n'
       '\t\t\t/* padavan-tw：超頻，同 4.4（見 tools/kernel-510/mt7621-oc.py） */\n'
       '\t\t\tif (sscanf(CONFIG_MT7621_CPU_FREQ, "%x", &oc) == 1) {\n'
       '\t\t\t\tpll = (pll & ~0x7ffU) | (oc & 0x7ffU);\n'
       '\t\t\t\trt_memc_w32(pll, MEMC_REG_CPU_PLL);\n'
       '\t\t\t}\n'
       '\t\t}\n'
       '#endif\n')
s, n = re.subn(r'(\n\t*pll = rt_memc_r32\(MEMC_REG_CPU_PLL\);\n)', add, s, count=1)
if n != 1:
    sys.exit('mt7621-oc: 找不到 ralink_clk_init 讀 CPU PLL 的那一行')

open(p, 'w').write(s)
print('mt7621-oc: mt7621.c 加上 CONFIG_MT7621_OC')
