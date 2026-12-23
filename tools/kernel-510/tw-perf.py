#!/usr/bin/env python3
# tw-perf.py <核心樹>：5.10 轉送路徑比 4.4 多出來的每包成本（2026-12-24，分支 feature/510-perf）
#
# 依據：CR6608 同一條件（1000 MHz、SFE、區網繞回約 800 Mbps、多線程收包與 SQM 都關）兩版各取一次核心熱點
# （CONFIG_PROFILING），換算成每 100 Mbps 的取樣數：4.4 是 150、5.10 是 188（多 25%）。差距最大的幾項：
#   __siphash_aligned            0 → 11.7   流量雜湊（RPS、fq_codel 每包算一次）；4.4 用 jhash，__skb_get_hash 才 2.5
#   memcg_slab_*_hook、__ksize   0 →  3.9   記憶體 cgroup 的核心記憶體記帳，每次 slab 配置／釋放都要查
# （另外兩項不在這支腳本：dnsmasq 讓每包多取一次時間，見 trunk/user/dnsmasq/patches/310；
#   TCP 視窗檢查見 sfe-hooks.py）
#
# 1. 記憶體 cgroup 的核心記憶體記帳預設關（等同開機參數 cgroup.memory=nokmem）
#    4.4 的 cgroup v1 只有另外設 kmem 上限才記帳，所以實際上從來沒記過。5.10 只要有一個非根的記憶體 cgroup
#    （黑潮的記憶體上限）就全系統打開，skb、連線追蹤項目每次配置／釋放都多走一段。
#    黑潮的上限（memory.limit_in_bytes）照常管使用者記憶體，跟 4.4 一樣；要恢復記帳，開機參數加 cgroup.memory=kmem。
# 2. 流量雜湊改用 HalfSipHash（CONFIG_TW_FLOW_HASH_HSIPHASH＝y 時）
#    5.10 為了不讓外人從流量標籤反推雜湊金鑰（CVE-2019-18282）把 jhash 換成 SipHash-2-4，64 位元運算在 32 位元 MIPS 很貴。
#    HalfSipHash-1-3 同樣是帶金鑰的雜湊、全部 32 位元運算，強度介於 jhash 與 SipHash 之間（金鑰 64 位元）。
#    這顆雜湊在路由器上只拿來分 RPS 的 CPU 與 fq_codel 的佇列。選項關掉時編出來的程式跟原本一樣。
import sys, os

K = sys.argv[1]

def edit(path, old, new, what):
    p = os.path.join(K, path)
    s = open(p).read()
    if 'padavan-tw：tw-perf' in s and new in s:
        print(f'tw-perf: {path} 已經改過（{what}）')
        return
    if s.count(old) != 1:
        sys.exit(f'tw-perf: {path} 找不到錨點：{what}')
    open(p, 'w').write(s.replace(old, new, 1))
    print(f'tw-perf: {path}：{what}')

# ---- 1. 核心記憶體記帳預設關 ----
edit('mm/memcontrol.c',
     'static bool cgroup_memory_nokmem;\n',
     '/* padavan-tw：tw-perf.py，預設不記（同 4.4）；開機參數 cgroup.memory=kmem 可打開 */\n'
     'static bool cgroup_memory_nokmem = true;\n',
     'cgroup_memory_nokmem 預設 true')
edit('mm/memcontrol.c',
     '\t\tif (!strcmp(token, "nokmem"))\n\t\t\tcgroup_memory_nokmem = true;\n',
     '\t\tif (!strcmp(token, "nokmem"))\n\t\t\tcgroup_memory_nokmem = true;\n'
     '\t\tif (!strcmp(token, "kmem"))\t/* padavan-tw：tw-perf.py */\n\t\t\tcgroup_memory_nokmem = false;\n',
     '開機參數 cgroup.memory=kmem')

# ---- 2. 流量雜湊 ----
edit('net/core/flow_dissector.c',
     '\thash = siphash(flow_keys_hash_start(keys),\n\t\t       flow_keys_hash_length(keys), keyval);\n',
     '#ifdef CONFIG_TW_FLOW_HASH_HSIPHASH\n'
     '\t/* padavan-tw：tw-perf.py，32 位元的 HalfSipHash；金鑰取 siphash 金鑰的前半 */\n'
     '\thash = hsiphash(flow_keys_hash_start(keys),\n'
     '\t\t\tflow_keys_hash_length(keys), (const hsiphash_key_t *)keyval);\n'
     '#else\n'
     '\thash = siphash(flow_keys_hash_start(keys),\n\t\t       flow_keys_hash_length(keys), keyval);\n'
     '#endif\n',
     'CONFIG_TW_FLOW_HASH_HSIPHASH 時用 hsiphash')
