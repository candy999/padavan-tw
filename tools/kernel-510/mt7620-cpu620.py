#!/usr/bin/env python3
# mt7620-cpu620.py <核心樹>：MT7620 開機時把 CPU 時脈設到晶片上限 620 MHz（CONFIG_MT7620_CPU_620MHZ，小米 Mini）
#
# CPU PLL = 40 MHz × 倍數（24～31）÷ 除數（2、3、4、8），最高 40×31÷2 = 620；bootloader 給 580（29÷2）。
# 匯流排與記憶體時脈是 CPU 的三分之一，會跟著從 193 變 207 MHz。做法跟 padavan 3.4 的 CONFIG_RALINK_MT7620_PLL600 一樣：
# 在算時脈之前改 CPLL_CFG0，順便關掉展頻（SSC），不然實際頻率不準、系統時間會慢慢跑掉。
# 沒開這個選項時程式碼不變。4.4 的同一段直接寫在 trunk/linux-4.4.x/arch/mips/ralink/mt7620.c。
import os, sys

p = os.path.join(sys.argv[1], 'arch/mips/ralink/mt7620.c')
s = open(p, encoding='utf-8', newline='').read()
nl = '\r\n' if '\r\n' in s else '\n'
s = s.replace('\r\n', '\n')
if 'CONFIG_MT7620_CPU_620MHZ' in s:
    print('mt7620-cpu620: 已經補過')
    sys.exit(0)
a = '\txtal_rate = mt7620_get_xtal_rate();\n'
if s.count(a) != 1:
    sys.exit('mt7620-cpu620: 找不到 ralink_clk_init 的錨點')
code = '''#ifdef CONFIG_MT7620_CPU_620MHZ
	/* padavan-tw：CPU PLL 倍數拉到最高（31÷2 = 620 MHz），關掉展頻 */
	{
		u32 r = rt_sysc_r32(SYSC_REG_CPLL_CONFIG0);
		int i;

		if ((r & CPLL_CFG0_SW_CFG) && !(r & CPLL_CFG0_BYPASS_REF_CLK)) {
			r &= ~((CPLL_CFG0_PLL_MULT_RATIO_MASK << CPLL_CFG0_PLL_MULT_RATIO_SHIFT) |
			       (CPLL_CFG0_PLL_DIV_RATIO_MASK << CPLL_CFG0_PLL_DIV_RATIO_SHIFT) | BIT(7));
			r |= 7 << CPLL_CFG0_PLL_MULT_RATIO_SHIFT;
			rt_sysc_w32(r, SYSC_REG_CPLL_CONFIG0);
			for (i = 0; i < 1000; i++)	/* 等 PLL 穩定；這時 udelay 還沒校準，用讀暫存器來等 */
				rt_sysc_r32(SYSC_REG_CPLL_CONFIG0);
		}
	}
#endif

'''
s = s.replace(a, code + a)
open(p, 'w', encoding='utf-8', newline='').write(s.replace('\n', nl))
print('mt7620-cpu620: mt7620.c 加上 620 MHz')
