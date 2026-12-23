#!/usr/bin/env python3
# sfe-hooks.py <核心樹>：把 shortcut-fe 需要的核心改動加進 5.10 樹（4.4 是直接改在原始碼裡）
#
# 1. 連線追蹤事件多接收者（NF_CONNTRACK_CHAIN_EVENTS）
#    5.10 原本只允許一個接收者（nf_conntrack_register_notifier 第二個會回 -EBUSY），
#    shortcut-fe、FULLCONENAT、ctnetlink 會搶。這裡另外加一條 atomic notifier chain：
#    原本的單一接收者（ctnetlink 用）不變，shortcut-fe 和 FULLCONENAT 改掛在 chain 上。
#    4.4 的做法是把單一接收者整個換成 chain；5.10 這樣改動較小，ctnetlink 不用動。
# 2. shortcut-fe 的收包掛勾 athrs_fast_nat_recv、skb->fast_forwarded、
#    快速轉送的封包不送給抓包程式、匯出 nf_ct_tcp_no_window_check。
# 3. TCP 視窗檢查預設寬鬆（nf_ct_tcp_be_liberal=1），對齊 4.4 沒有視窗檢查的行為。
#
# 每個錨點都要找得到，找不到就失敗退出（不要默默略過）。
import re, sys, os

K = sys.argv[1]
log = []

def edit(path, fn):
    p = os.path.join(K, path)
    s = open(p).read()
    t = fn(s)
    if t == s:
        sys.exit(f"sfe-hooks: {path} 沒有改到")
    open(p, 'w').write(t)
    log.append(path)

def sub1(pat, rep, s, what, flags=0, count=1):
    t, n = re.subn(pat, rep, s, count=count, flags=flags)
    if n == 0:
        sys.exit(f"sfe-hooks: 找不到錨點：{what}")
    return t

# ---- 1. 連線追蹤事件多接收者 ----

edit('net/netfilter/Kconfig', lambda s: sub1(
    r'(\nconfig NF_CONNTRACK_TIMEOUT\n)',
    '\nconfig NF_CONNTRACK_CHAIN_EVENTS\n'
    '\tbool "Register multiple callbacks to ct events"\n'
    '\tdepends on NF_CONNTRACK_EVENTS\n'
    '\thelp\n'
    '\t  padavan-tw: shortcut-fe and FULLCONENAT listen on an extra\n'
    '\t  notifier chain, ctnetlink keeps the single callback.\n'
    r'\1', s, 'Kconfig NF_CONNTRACK_TIMEOUT'))

def netns(s):
    s = sub1(r'(#include <linux/list\.h>\n)',
             r'\1#ifdef CONFIG_NF_CONNTRACK_CHAIN_EVENTS\n#include <linux/notifier.h>\n#endif\n',
             s, 'netns/conntrack.h include')
    return sub1(r'(\n(\s*)struct nf_ct_event_notifier __rcu \*nf_conntrack_event_cb;\n)',
                r'\1#ifdef CONFIG_NF_CONNTRACK_CHAIN_EVENTS\n\2struct atomic_notifier_head nf_conntrack_chain;\n#endif\n',
                s, 'netns nf_conntrack_event_cb')
edit('include/net/netns/conntrack.h', netns)

def ecache_h(s):
    # 有沒有人在聽：單一接收者或 chain 上有東西
    s = s.replace('rcu_access_pointer(net->ct.nf_conntrack_event_cb)', 'nf_ct_ecache_listening(net)')
    if 'nf_ct_ecache_listening(net)' not in s:
        sys.exit('sfe-hooks: nf_conntrack_ecache.h 找不到 rcu_access_pointer(net->ct.nf_conntrack_event_cb)')
    decl = ('\n#ifdef CONFIG_NF_CONNTRACK_CHAIN_EVENTS\n'
            '#define nf_ct_ecache_listening(net) \\\n'
            '\t(rcu_access_pointer((net)->ct.nf_conntrack_event_cb) || \\\n'
            '\t rcu_access_pointer((net)->ct.nf_conntrack_chain.head))\n'
            'int nf_conntrack_register_chain_notifier(struct net *net, struct notifier_block *nb);\n'
            'int nf_conntrack_unregister_chain_notifier(struct net *net, struct notifier_block *nb);\n'
            '#else\n'
            '#define nf_ct_ecache_listening(net) rcu_access_pointer((net)->ct.nf_conntrack_event_cb)\n'
            '#endif\n')
    return sub1(r'(struct nf_ct_event_notifier \{\n[^}]*\};\n)', r'\1' + decl.replace('\\', '\\\\'),
                s, 'struct nf_ct_event_notifier')
edit('include/net/netfilter/nf_conntrack_ecache.h', ecache_h)

def ecache_c(s):
    s = sub1(r'(#include <linux/netdevice\.h>\n)', r'\1#include <linux/notifier.h>\n', s, 'ecache.c include')
    # 兩處「沒有接收者就結束」：單一接收者和 chain 都空才結束
    s, n = re.subn(r'notify = rcu_dereference\(net->ct\.nf_conntrack_event_cb\);\n(\s*)if \((!notify|notify == NULL)\)',
                   r'notify = rcu_dereference(net->ct.nf_conntrack_event_cb);\n\1if (!notify && !nf_ct_chain_active(net))', s)
    if n != 2:
        sys.exit(f'sfe-hooks: ecache.c 的 notify 檢查應有 2 處，找到 {n}')
    # 兩處呼叫單一接收者：先叫 chain，再叫單一接收者（回傳值只看單一接收者，跟 4.4 一樣）
    s, n = re.subn(r'\n(\s*)ret = notify->fcn\(([^;]*), &item\);',
                   r'\n\1nf_ct_chain_call(net, \2, &item);\n\1ret = notify ? notify->fcn(\2, &item) : 0;', s)
    if n != 2:
        sys.exit(f'sfe-hooks: ecache.c 的 notify->fcn 應有 2 處，找到 {n}')
    helpers = ('\n#ifdef CONFIG_NF_CONNTRACK_CHAIN_EVENTS\n'
               '#define nf_ct_chain_active(net) rcu_access_pointer((net)->ct.nf_conntrack_chain.head)\n'
               '#define nf_ct_chain_call(net, ev, item) \\\n'
               '\tatomic_notifier_call_chain(&(net)->ct.nf_conntrack_chain, (ev), (item))\n'
               '#else\n'
               '#define nf_ct_chain_active(net) 0\n'
               '#define nf_ct_chain_call(net, ev, item) do { } while (0)\n'
               '#endif\n')
    s = sub1(r'(\nstatic DEFINE_MUTEX\(nf_ct_ecache_mutex\);\n)', r'\1' + helpers.replace('\\', '\\\\'), s,
             'nf_ct_ecache_mutex')
    reg = ('\n#ifdef CONFIG_NF_CONNTRACK_CHAIN_EVENTS\n'
           'int nf_conntrack_register_chain_notifier(struct net *net, struct notifier_block *nb)\n'
           '{\n\treturn atomic_notifier_chain_register(&net->ct.nf_conntrack_chain, nb);\n}\n'
           'EXPORT_SYMBOL_GPL(nf_conntrack_register_chain_notifier);\n\n'
           'int nf_conntrack_unregister_chain_notifier(struct net *net, struct notifier_block *nb)\n'
           '{\n\treturn atomic_notifier_chain_unregister(&net->ct.nf_conntrack_chain, nb);\n}\n'
           'EXPORT_SYMBOL_GPL(nf_conntrack_unregister_chain_notifier);\n'
           '#endif\n')
    s = sub1(r'(\nEXPORT_SYMBOL_GPL\(nf_conntrack_unregister_notifier\);\n)', r'\1' + reg, s,
             'EXPORT nf_conntrack_unregister_notifier')
    # 每個 netns 初始化 chain
    return sub1(r'(\nvoid nf_conntrack_ecache_pernet_init\(struct net \*net\)\n\{\n)',
                r'\1#ifdef CONFIG_NF_CONNTRACK_CHAIN_EVENTS\n\tATOMIC_INIT_NOTIFIER_HEAD(&net->ct.nf_conntrack_chain);\n#endif\n',
                s, 'nf_conntrack_ecache_pernet_init')
edit('net/netfilter/nf_conntrack_ecache.c', ecache_c)

# ---- 2. shortcut-fe 掛勾 ----

edit('include/linux/skbuff.h', lambda s: sub1(
    r'(\n(\t)__u8\t+inner_protocol_type:1;\n)',
    r'\1#ifdef CONFIG_SHORTCUT_FE\n\2__u8\t\t\tfast_forwarded:1;\n#endif\n', s, 'skbuff inner_protocol_type'))

def dev_c(s):
    # 快速轉送的封包不送給抓包程式（4.4 同樣做法）
    i = s.index('static int xmit_one(')
    head, tail = s[:i], s[i:]
    tail = sub1(r'\n\tif \(dev_nit_active\(dev\)\)\n',
                '\n#ifdef CONFIG_SHORTCUT_FE\n\tif (!skb->fast_forwarded && dev_nit_active(dev))\n'
                '#else\n\tif (dev_nit_active(dev))\n#endif\n',
                tail, 'xmit_one dev_nit_active')
    s = head + tail
    s = sub1(r'(\nstatic bool skb_pfmemalloc_protocol\(struct sk_buff \*skb\)\n)',
             '\n#ifdef CONFIG_SHORTCUT_FE\n'
             'int (*athrs_fast_nat_recv)(struct sk_buff *skb) __rcu __read_mostly;\n'
             'EXPORT_SYMBOL_GPL(athrs_fast_nat_recv);\n'
             r'#endif\n\1', s, 'skb_pfmemalloc_protocol')
    # 收包：VLAN 拆完之後、tc 分類之前（4.4 也是這個位置）
    return sub1(r'(\n(\t)if \(skb_skip_tc_classify\(skb\)\)\n)',
                '\n#ifdef CONFIG_SHORTCUT_FE\n'
                '\t{\n'
                '\t\tint (*fast_recv)(struct sk_buff *skb) = rcu_dereference(athrs_fast_nat_recv);\n'
                '\n'
                '\t\tif (fast_recv && fast_recv(skb)) {\n'
                '\t\t\tret = NET_RX_SUCCESS;\n'
                '\t\t\tgoto out;\n'
                '\t\t}\n'
                '\t}\n'
                r'#endif\n\1', s, '__netif_receive_skb_core skb_skip_tc_classify')
edit('net/core/dev.c', dev_c)

def tcp_c(s):
    m = re.search(r'\n(static )?int nf_ct_tcp_no_window_check __read_mostly = (\d);\n', s)
    if m:
        log.append(f'  nf_ct_tcp_no_window_check 已存在（OpenWrt 613），預設 {m.group(2)}')
        return s.replace(m.group(0),
                         '\nint nf_ct_tcp_no_window_check __read_mostly = ' + m.group(2) + ';\n'
                         '#ifdef CONFIG_SHORTCUT_FE\nEXPORT_SYMBOL_GPL(nf_ct_tcp_no_window_check);\n#endif\n', 1)
    # 2026-12-24：加一個可以在執行中切換的開關，預設 0＝照原本的樣子檢查。4.4 的 MTK SDK 是寫死不檢查；
    # 不檢查時純軟體轉送每包少跑一段（tcp_in_window），代價是視窗外偽造的 RST 不會被標成 INVALID 擋下來，
    # shortcut-fe 也會跟著不查。切換：echo 1 > /sys/module/nf_conntrack/parameters/tcp_no_window_check
    log.append('  nf_ct_tcp_no_window_check 不存在，新增（預設 0：照常檢查；可用模組參數切換）')
    s = sub1(r'(\n/\* "Be conservative in what you do,)',
             '\nint nf_ct_tcp_no_window_check __read_mostly = 0;\n'
             'module_param_named(tcp_no_window_check, nf_ct_tcp_no_window_check, int, 0644);\n'
             '#ifdef CONFIG_SHORTCUT_FE\nEXPORT_SYMBOL_GPL(nf_ct_tcp_no_window_check);\n#endif\n' r'\1', s, 'proto_tcp be conservative')
    return sub1(r'(\n\tbool res, in_recv_win;\n)',
                r'\1\n\tif (nf_ct_tcp_no_window_check)\t/* padavan-tw：見 sfe-hooks.py */\n\t\treturn true;\n',
                s, 'tcp_in_window 區域變數宣告')
edit('net/netfilter/nf_conntrack_proto_tcp.c', tcp_c)

# ---- 3. TCP 視窗檢查預設寬鬆（對齊 4.4） ----
# 4.4（MTK SDK）的 conntrack 把 TCP 視窗檢查整個關掉（nf_ct_tcp_no_window_check 寫死 1）。
# 原因是硬體 NAT（hw_nat／PPE）接手的連線，封包不經過 conntrack；PPE 項目老化、連線回到軟體路徑時，
# 序號早已超出 conntrack 記得的視窗，5.10 會判成 INVALID，被防火牆的 INVALID 規則丟掉，長時間下載會卡住。
# 這裡把 nf_conntrack_tcp_be_liberal 的開機預設改成 1：只有視窗外的 RST 才算 INVALID，其餘照收。
# 執行中仍可用 /proc/sys/net/netfilter/nf_conntrack_tcp_be_liberal 改回 0。
def tcp_liberal(s):
    return sub1(r'\n(static int nf_ct_tcp_be_liberal __read_mostly = )0;\n',
                r'\n\g<1>1;\t/* padavan-tw：對齊 4.4，見 sfe-hooks.py 第 3 節 */\n', s, 'nf_ct_tcp_be_liberal 預設值')
log.append('  nf_ct_tcp_be_liberal 預設改成 1')
edit('net/netfilter/nf_conntrack_proto_tcp.c', tcp_liberal)

print('sfe-hooks: 改了\n  ' + '\n  '.join(log))
