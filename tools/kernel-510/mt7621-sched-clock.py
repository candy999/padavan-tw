#!/usr/bin/env python3
# mt7621-sched-clock.py <核心樹>：CONFIG_MT7621_R4K_SCHED_CLOCK＝y 時，sched_clock 改用 CP0 count（跟 4.4 一樣）
#
# 2026-12-17 CR6608 比對開機訊息：
#   4.4： sched_clock: 32 bits at 440MHz（CP0 count，CPU 內部暫存器，讀一次幾個時脈週期）
#   5.10：sched_clock: 64 bits at 880MHz（GIC 計數器，要經不走快取的 MMIO 讀，kbench 量到 vDSO 讀一次 550～600 ns）
# 5.10 的 csrc-r4k.c 其實也有註冊 CP0 count（沒開 CPU_FREQ 時），但 mips-gic-timer.c 之後再註冊頻率較高的 GIC，
# sched_clock_register 只留頻率高的那個，於是排程器每次切換工作、每次記帳都要讀 GIC。
# 這裡讓 GIC 在選項打開時不註冊 sched_clock，CP0 count 就留下來。兩版都開了 SYNC_R4K（開機時同步各核心的 count），
# 4.4 一直是這樣用的。選項預設關：不開時編出來的程式跟原本一樣（多一個恆為真的條件）。
import re, sys, os

p = os.path.join(sys.argv[1], 'drivers/clocksource/mips-gic-timer.c')
s = open(p).read()

if 'MT7621_R4K_SCHED_CLOCK' in s:
    print('mt7621-sched-clock: 已經改過')
    sys.exit(0)

old = 'if (mips_cm_revision() >= CM_REV_CM3 || !IS_ENABLED(CONFIG_CPU_FREQ)) {\n\t\tsched_clock_register('
if s.count(old) != 1:
    sys.exit('mt7621-sched-clock: 找不到 gic_clocksource_of_init 的 sched_clock_register')
s = s.replace(old,
    '/* padavan-tw：CONFIG_MT7621_R4K_SCHED_CLOCK 時不註冊，讓 csrc-r4k 的 CP0 count 當 sched_clock（同 4.4） */\n'
    '\tif (!IS_ENABLED(CONFIG_MT7621_R4K_SCHED_CLOCK) &&\n'
    '\t    (mips_cm_revision() >= CM_REV_CM3 || !IS_ENABLED(CONFIG_CPU_FREQ))) {\n'
    '\t\tsched_clock_register(', 1)

# csrc-r4k 在沒開 CPU_FREQ 時才註冊 sched_clock；選項要求 CPU_FREQ 關（Kconfig 的 depends），這裡只確認那段還在
q = os.path.join(sys.argv[1], 'arch/mips/kernel/csrc-r4k.c')
if 'sched_clock_register(r4k_read_sched_clock, 32, mips_hpt_frequency);' not in open(q).read():
    sys.exit('mt7621-sched-clock: csrc-r4k.c 沒有註冊 CP0 count 的 sched_clock，改了會沒有 sched_clock')

open(p, 'w').write(s)
print('mt7621-sched-clock: mips-gic-timer.c 加上 CONFIG_MT7621_R4K_SCHED_CLOCK 條件')
