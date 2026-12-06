#!/usr/bin/env python3
# mt7621-er35.py <核心樹>：把 4.4 ER35（MT7621 L2 快取勘誤）的「L2 全面 write-through」搬到 5.10
#
# 4.4（CONFIG_MIPS_L2_CACHE_ER35）在 arch/mips/kernel/head.S 開機最早期：
#   1. 跳到 KSEG1（不經快取）執行，用 Index Writeback Invalidate 清空整個 L2（256 KB、每行 32 位元組）；
#   2. CM GCR_BASE（0x1fbf8008）寫 0x1fbf8010：開「預設 CCA override」、值 0＝write-through，
#      之後所有經過 CM 的存取在 L2 都是 write-through，L2 裡不會有還沒寫回記憶體的資料；
#   3. CM region 2 設 0～16 MB、CCA override＝uncached，配合 DMA 全部配在低端 16 MB、核心搬到 16 MB 以上。
# 這裡只搬 1、2（CONFIG_MT7621_L2_WT）。第 3 項不搬：5.10 的 mips_cm_probe 會清掉 CM regions，
# 而且核心在 0x80001000，低端 16 MB 不進 L2 會連核心一起變慢。
# 5.10 的 mips_cm_probe 只用 change_gcr_base 改 GCR_BASE 的預設目標（位元 1:0），位元 4 的 override 會留下來。
#
# 另外不論開不開，都在開機訊息印出 GCR_BASE 與 region 2，確認實際狀態（也看得出 bootloader 有沒有自己設）。
# 錨點找不到就失敗退出。
import re, sys, os

root = sys.argv[1]

# --- head.S ---
p = os.path.join(root, 'arch/mips/kernel/head.S')
s = open(p).read()
asm = r'''\1
#ifdef CONFIG_MT7621_L2_WT
	/*
	 * padavan-tw：ER35，L2 全面 write-through（照搬 4.4 head.S，見 tools/kernel-510/mt7621-er35.py）。
	 * 先跳到 KSEG1 執行，才能安全地清快取。
	 */
	PTR_LA	t0, 0f
	li	t1, 5
	ins	t0, t1, 29, 3
	jr	t0
	nop
0:
	/* 清空 L2（256 KB，每行 32 位元組）；0x03＝Index_Writeback_Inv_SD */
	li	t0, (256 << 10)
	move	t1, zero
1:
	cache	0x03, 0(t1)
	addiu	t1, t1, 32
	bne	t1, t0, 1b
	nop

	sync

	/* GCR_BASE（0xbfbf8008）：預設 CCA override 開、值 0（write-through） */
	PTR_LI	t0, 0xbfbf8000
	PTR_LI	t1, 0x1fbf8010
	sw	t1, 0x08(t0)
	sync
#endif
'''
s, n = re.subn(r'(\n\tkernel_entry_setup[^\n]*\n\s*\n\tsetup_c0_status_pri\n)', asm, s, count=1)
if n != 1:
    sys.exit('mt7621-er35: head.S 找不到 kernel_entry 的 setup_c0_status_pri')
open(p, 'w').write(s)

# --- mt7621.c：開機時回報實際狀態 ---
p = os.path.join(root, 'arch/mips/ralink/mt7621.c')
s = open(p).read()
s = s.rstrip('\n') + r'''

/* padavan-tw：回報 L2 的 CCA override 狀態（ER35，見 tools/kernel-510/mt7621-er35.py） */
#include <asm/mips-cm.h>

static int __init mt7621_l2_wt_report(void)
{
	unsigned long long base, r2b, r2m;

	if (!mips_cm_present())
		return 0;
	base = read_gcr_base();
	r2b = read_gcr_reg2_base();
	r2m = read_gcr_reg2_mask();
	pr_info("MT7621 L2: default CCA override %s (CCA %llu), GCR_BASE=%#llx, REG2 base=%#llx mask=%#llx, CONFIG_MT7621_L2_WT=%s\n",
		(base & 0x10) ? "on" : "off", (base >> 5) & 7, base, r2b, r2m,
		IS_ENABLED(CONFIG_MT7621_L2_WT) ? "y" : "n");
	return 0;
}
late_initcall(mt7621_l2_wt_report);
'''
open(p, 'w').write(s)
print('mt7621-er35: head.S 加上 CONFIG_MT7621_L2_WT；mt7621.c 加上開機回報')
