#!/usr/bin/env python3
# tw-gro.py <核心樹>：轉送的封包成批處理（串列合併，fraglist GRO）
#
# 一條連線連續到的封包，收進來時先掛成一串，防火牆、路由、NAT、橋接、SFE 整串只走一次，送出前再拆回原本的封包。
# 封包本身不改、不複製資料，也不用網卡支援分段，所以送到 Wi-Fi、PPPoE、VLAN 都適用。
# 合併只發生在同一次收包（NAPI poll）裡已經到的封包，不會為了等下一包而延遲；流量小的時候等於沒有合併。
#
# 1. TCP 的串列合併：回移上游 6.10 的 8d95dc474f85、bee88cd5bd83、c9d1d23e5239（Felix Fietkau）。5.10 只有 UDP 版。
#    收件人是路由器自己（查得到本機連線）的，走一般合併，後台、檔案分享也受惠。
# 2. PPPoE 的合併：上游較新核心的作法，拆掉 PPPoE 標頭比對同一個 session 後，交給 IPv4／IPv6。
# 3. 拆開時把第一包改過的 TTL、TOS（IPv6 是 hop limit、traffic class）抄到其餘的封包（上游沒有做）。
# 3b. 不檢查 IP 編號（ID）是否連續：每包的標頭都原樣留著，拆開時也不重編。原本的檢查會讓 Windows 送的封包幾乎併不起來
#    （它對同一個目的地共用一組編號，不同連線交錯就跳號；2026-12-24 CR6608 實測每批只有 1.3 包）。
# 4. br0 與 VLAN 介面可以整串往下傳，到實體網卡才拆。
# 5. shortcut-fe 的 UDP：合併封包比 MTU 長是正常的，不能因此把連線踢出加速（TCP 本來就有這個判斷）。
#
# 6. Wi-Fi 收進來的封包（手機上傳）：舊款 Wi-Fi 驅動用 netif_rx 送上來，不經過 NAPI，所以在 process_backlog 裡合併。
#    無線介面都打開串列合併（MT7915 的驅動本來就走 NAPI，只差這個旗標）。網卡沒驗過的檢查碼，合併前照樣會用軟體驗。
#
# 開關（執行中可改）：/sys/module/raeth/parameters/gro（0＝照原本一包一包送）、
#                     /sys/module/tcp_offload/parameters/flist_max（一串最多幾包）
#                     /sys/module/tcp_offload/parameters/wifi（0＝Wi-Fi 收進來的不合併）
import sys, os
K = sys.argv[1]
n = 0
def edit(path, *pairs):
    global n
    p = os.path.join(K, path); s = open(p).read()
    for old, new in pairs:
        if s.count(old) != 1:
            sys.exit(f'tw-gro: {path} 錨點出現 {s.count(old)} 次：{old[:70]!r}')
        s = s.replace(old, new, 1)
    open(p, 'w').write(s); n += 1

# ---- TCP 共用部分 ----
edit('net/ipv4/tcp_offload.c',
 ('#include <linux/indirect_call_wrapper.h>\n', '#include <linux/indirect_call_wrapper.h>\n#include <linux/moduleparam.h>\n'),
 ('#include <net/protocol.h>\n', '''#include <net/protocol.h>
#include <net/inet_hashtables.h>

/* padavan-tw：tw-gro.py。一串最多幾包：16 包約 24 KB，在 100 Mbps 的網路孔上是 2 毫秒，再大省不了多少 */
static int tcp_flist_max __read_mostly = 16;
module_param_named(flist_max, tcp_flist_max, int, 0644);
int tw_wifi_gro __read_mostly = 1;
module_param_named(wifi, tw_wifi_gro, int, 0644);
'''),
 ('static struct sk_buff *tcp4_gso_segment(struct sk_buff *skb,\n', '''static void __tcpv4_gso_segment_csum(struct sk_buff *seg,
				     __be32 *oldip, __be32 newip,
				     __be16 *oldport, __be16 newport)
{
	struct tcphdr *th;
	struct iphdr *iph;

	if (*oldip == newip && *oldport == newport)
		return;

	th = tcp_hdr(seg);
	iph = ip_hdr(seg);

	inet_proto_csum_replace4(&th->check, seg, *oldip, newip, true);
	inet_proto_csum_replace2(&th->check, seg, *oldport, newport, false);
	*oldport = newport;

	csum_replace4(&iph->check, *oldip, newip);
	*oldip = newip;
}

static struct sk_buff *__tcp4_gso_segment_list(struct sk_buff *skb,
					       netdev_features_t features)
{
	const struct tcphdr *th;
	const struct iphdr *iph;
	struct sk_buff *seg;

	skb = skb_segment_list(skb, features, skb_mac_header_len(skb));
	if (IS_ERR(skb))
		return skb;

	th = tcp_hdr(skb);
	iph = ip_hdr(skb);
	for (seg = skb->next; seg; seg = seg->next) {
		struct tcphdr *th2 = tcp_hdr(seg);
		struct iphdr *iph2 = ip_hdr(seg);

		__tcpv4_gso_segment_csum(seg, &iph2->saddr, iph->saddr,
					 &th2->source, th->source);
		__tcpv4_gso_segment_csum(seg, &iph2->daddr, iph->daddr,
					 &th2->dest, th->dest);
	}

	return skb;
}

static struct sk_buff *tcp4_gso_segment(struct sk_buff *skb,
'''),
 ('''		return ERR_PTR(-EINVAL);

	if (unlikely(skb->ip_summed != CHECKSUM_PARTIAL)) {
		const struct iphdr *iph = ip_hdr(skb);
''', '''		return ERR_PTR(-EINVAL);

	if (skb_shinfo(skb)->gso_type & SKB_GSO_FRAGLIST) {
		struct tcphdr *th = tcp_hdr(skb);

		if (skb_pagelen(skb) - th->doff * 4 == skb_shinfo(skb)->gso_size)
			return __tcp4_gso_segment_list(skb, features);

		skb->ip_summed = CHECKSUM_NONE;
	}

	if (unlikely(skb->ip_summed != CHECKSUM_PARTIAL)) {
		const struct iphdr *iph = ip_hdr(skb);
'''),
 ('''	if (NAPI_GRO_CB(p)->flush_id != 1 ||
	    NAPI_GRO_CB(p)->count != 1 ||
	    !NAPI_GRO_CB(p)->is_atomic)
		flush |= NAPI_GRO_CB(p)->flush_id;
''', '''	if (NAPI_GRO_CB(p)->is_flist)
		;	/* padavan-tw：串列合併不看 IP 編號 */
	else if (NAPI_GRO_CB(p)->flush_id != 1 ||
	    NAPI_GRO_CB(p)->count != 1 ||
	    !NAPI_GRO_CB(p)->is_atomic)
		flush |= NAPI_GRO_CB(p)->flush_id;
'''),
 ('''	flush |= p->decrypted ^ skb->decrypted;
#endif

''', '''	flush |= p->decrypted ^ skb->decrypted;
#endif

	if (NAPI_GRO_CB(p)->is_flist) {
		flush |= (__force int)(flags ^ tcp_flag_word(th2));
		flush |= skb->ip_summed != p->ip_summed;
		flush |= skb->csum_level != p->csum_level;
		flush |= !pskb_may_pull(skb, skb_gro_offset(skb));
		flush |= NAPI_GRO_CB(p)->count >= READ_ONCE(tcp_flist_max);

		if (flush || skb_gro_receive_list(p, skb))
			mss = 1;

		goto out_check_final;
	}

'''),
 ('INDIRECT_CALLABLE_SCOPE\nstruct sk_buff *tcp4_gro_receive(', '''/* 這個封包走串列合併還是一般合併：已經在合併的照前一包；新的一串，查得到本機連線的走一般合併 */
struct tcphdr *tcp_gro_flist_lookup(struct list_head *head, struct sk_buff *skb)
{
	unsigned int off = skb_gro_offset(skb);
	struct tcphdr *th;
	struct sk_buff *p;

	th = skb_gro_header_fast(skb, off);
	if (skb_gro_header_hard(skb, off + sizeof(*th))) {
		th = skb_gro_header_slow(skb, off + sizeof(*th), off);
		if (unlikely(!th))
			return NULL;
	}

	list_for_each_entry(p, head, list) {
		if (!NAPI_GRO_CB(p)->same_flow)
			continue;
		if (*(u32 *)&th->source ^ *(u32 *)&tcp_hdr(p)->source)
			continue;
		NAPI_GRO_CB(skb)->is_flist = NAPI_GRO_CB(p)->is_flist;
		return NULL;
	}
	return th;
}

static void tcp4_check_fraglist_gro(struct list_head *head, struct sk_buff *skb)
{
	const struct iphdr *iph = skb_gro_network_header(skb);
	struct net *net = dev_net(skb->dev);
	struct tcphdr *th;
	struct sock *sk;

	NAPI_GRO_CB(skb)->is_flist = 0;
	if (!tcp_flist_dev(skb->dev) || NAPI_GRO_CB(skb)->flush)
		return;
	th = tcp_gro_flist_lookup(head, skb);
	if (!th)
		return;
	iph = skb_gro_network_header(skb);
	sk = __inet_lookup_established(net, net->ipv4.tcp_death_row.hashinfo,
				       iph->saddr, th->source, iph->daddr,
				       ntohs(th->dest), skb->dev->ifindex, 0);
	NAPI_GRO_CB(skb)->is_flist = !sk;
	if (sk)
		sock_gen_put(sk);
}

INDIRECT_CALLABLE_SCOPE
struct sk_buff *tcp4_gro_receive('''),
 ('		NAPI_GRO_CB(skb)->flush = 1;\n		return NULL;\n	}\n\n	return tcp_gro_receive(head, skb);',
  '		NAPI_GRO_CB(skb)->flush = 1;\n		return NULL;\n	}\n\n	tcp4_check_fraglist_gro(head, skb);\n\n	return tcp_gro_receive(head, skb);'),
 ('''	struct tcphdr *th = tcp_hdr(skb);

	th->check = ~tcp_v4_check(''', '''	struct tcphdr *th = tcp_hdr(skb);

	if (NAPI_GRO_CB(skb)->is_flist) {
		skb_shinfo(skb)->gso_type |= SKB_GSO_FRAGLIST | SKB_GSO_TCPV4;
		skb_shinfo(skb)->gso_segs = NAPI_GRO_CB(skb)->count;

		__skb_incr_checksum_unnecessary(skb);

		return 0;
	}

	th->check = ~tcp_v4_check('''))

edit('include/net/tcp.h',
 ('struct sk_buff *tcp_gro_receive(struct list_head *head, struct sk_buff *skb);\n',
  'struct sk_buff *tcp_gro_receive(struct list_head *head, struct sk_buff *skb);\n'
  'struct tcphdr *tcp_gro_flist_lookup(struct list_head *head, struct sk_buff *skb);\n'
  '''/* padavan-tw：tw-gro.py。這個介面收的 TCP 可不可以串列合併 */
extern int tw_wifi_gro;
static inline bool tcp_flist_dev(const struct net_device *dev)
{
	return (dev->features & NETIF_F_GRO_FRAGLIST) &&
	       (!tw_wifi_dev(dev) || READ_ONCE(tw_wifi_gro));
}
'''))

# ---- Wi-Fi 收進來的封包 ----
# 用介面名稱認（ra0、rai0、rax0、apcli…）：MT7612 的驅動在 AP 模式沒有設 wireless_handlers，不能拿來判斷
edit('include/linux/netdevice.h',
 ('static inline bool netif_elide_gro(const struct net_device *dev)\n', '''/* padavan-tw：tw-gro.py。是不是 Wi-Fi 介面 */
static inline bool tw_wifi_dev(const struct net_device *dev)
{
	return (dev->name[0] == 'r' && dev->name[1] == 'a') ||
	       (dev->name[0] == 'a' && dev->name[1] == 'p' && dev->name[2] == 'c');
}

static inline bool netif_elide_gro(const struct net_device *dev)
'''))
edit('net/core/dev.c',
 # process_backlog 合併完的要直接往上送。照原本會再做一次 RPS，又排回 backlog，一直繞圈（2026-12-24 CR6608 實測 Wi-Fi 完全不通）
 ('''	netif_receive_skb_list_internal(&napi->rx_list);
	INIT_LIST_HEAD(&napi->rx_list);
''', '''	if (!napi->dev) {	/* padavan-tw：tw-gro.py。只有 backlog 沒有 dev；這裡已經分散過了 */
		rcu_read_lock();
		__netif_receive_skb_list(&napi->rx_list);
		rcu_read_unlock();
	} else {
		netif_receive_skb_list_internal(&napi->rx_list);
	}
	INIT_LIST_HEAD(&napi->rx_list);
'''),
 ('static int process_backlog(struct napi_struct *napi, int quota)\n{\n', '''/* padavan-tw：tw-gro.py。Wi-Fi 驅動用 netif_rx 送上來的封包也成批處理；只合併佇列裡已經到的，不等 */
extern int tw_wifi_gro;

static inline bool backlog_gro_ok(const struct sk_buff *skb)
{
	return READ_ONCE(tw_wifi_gro) && tw_wifi_dev(skb->dev) &&
	       !is_multicast_ether_addr(eth_hdr(skb)->h_dest) &&
#ifdef CONFIG_NET_RX_BUSY_POLL
	       skb->napi_id < MIN_NAPI_ID &&	/* 驅動已經在自己的 NAPI 裡合併過，分散（RPS）過來的不再做一次 */
#endif
	       !skb_is_gso(skb) && !skb_has_frag_list(skb);
}

static inline void backlog_gro_flush(struct napi_struct *napi)
{
	napi_gro_flush(napi, false);
	gro_normal_list(napi);
}

static int process_backlog(struct napi_struct *napi, int quota)
{
	bool held = false;
'''),
 ('''			rcu_read_lock();
			__netif_receive_skb(skb);
			rcu_read_unlock();
			input_queue_head_incr(sd);
			if (++work >= quota)
				return work;

		}
''', '''			rcu_read_lock();
			if (backlog_gro_ok(skb)) {
				napi_gro_receive(napi, skb);
				held = true;
			} else {
				if (held) {
					backlog_gro_flush(napi);
					held = false;
				}
				__netif_receive_skb(skb);
			}
			rcu_read_unlock();
			input_queue_head_incr(sd);
			if (++work >= quota) {
				if (held)
					backlog_gro_flush(napi);
				return work;
			}
		}
		if (held) {
			backlog_gro_flush(napi);
			held = false;
		}
'''),
 ('		init_gro_hash(&sd->backlog);\n', '		init_gro_hash(&sd->backlog);\n		INIT_LIST_HEAD(&sd->backlog.rx_list);\n		sd->backlog.rx_count = 0;\n'),
 ('	dev->features |= NETIF_F_SOFT_FEATURES;\n', '	dev->features |= NETIF_F_SOFT_FEATURES;\n	if (tw_wifi_dev(dev))	/* padavan-tw：tw-gro.py */\n		dev->features |= NETIF_F_GRO_FRAGLIST;\n'))

# ---- IPv6 ----
edit('net/ipv6/tcpv6_offload.c',
 ('#include <net/ip6_checksum.h>\n', '#include <net/ip6_checksum.h>\n#include <net/inet6_hashtables.h>\n'),
 ('INDIRECT_CALLABLE_SCOPE\nstruct sk_buff *tcp6_gro_receive(', '''/* padavan-tw：tw-gro.py */
static void tcp6_check_fraglist_gro(struct list_head *head, struct sk_buff *skb)
{
	const struct ipv6hdr *hdr;
	struct net *net = dev_net(skb->dev);
	struct tcphdr *th;
	struct sock *sk;

	NAPI_GRO_CB(skb)->is_flist = 0;
	if (!tcp_flist_dev(skb->dev) || NAPI_GRO_CB(skb)->flush)
		return;
	th = tcp_gro_flist_lookup(head, skb);
	if (!th)
		return;
	hdr = skb_gro_network_header(skb);
	sk = __inet6_lookup_established(net, net->ipv4.tcp_death_row.hashinfo,
					&hdr->saddr, th->source, &hdr->daddr,
					ntohs(th->dest), skb->dev->ifindex, 0);
	NAPI_GRO_CB(skb)->is_flist = !sk;
	if (sk)
		sock_gen_put(sk);
}

INDIRECT_CALLABLE_SCOPE
struct sk_buff *tcp6_gro_receive('''),
 ('	return tcp_gro_receive(head, skb);', '	tcp6_check_fraglist_gro(head, skb);\n\n	return tcp_gro_receive(head, skb);'),
 ('''	struct tcphdr *th = tcp_hdr(skb);

	th->check = ~tcp_v6_check(''', '''	struct tcphdr *th = tcp_hdr(skb);

	if (NAPI_GRO_CB(skb)->is_flist) {
		skb_shinfo(skb)->gso_type |= SKB_GSO_FRAGLIST | SKB_GSO_TCPV6;
		skb_shinfo(skb)->gso_segs = NAPI_GRO_CB(skb)->count;

		__skb_incr_checksum_unnecessary(skb);

		return 0;
	}

	th->check = ~tcp_v6_check('''),
 ('static struct sk_buff *tcp6_gso_segment(', '''static void __tcpv6_gso_segment_csum(struct sk_buff *seg,
				     struct in6_addr *oldip,
				     const struct in6_addr *newip,
				     __be16 *oldport, __be16 newport)
{
	struct tcphdr *th = tcp_hdr(seg);

	if (!ipv6_addr_equal(oldip, newip)) {
		inet_proto_csum_replace16(&th->check, seg, oldip->s6_addr32,
					  newip->s6_addr32, true);
		*oldip = *newip;
	}
	if (*oldport != newport) {
		inet_proto_csum_replace2(&th->check, seg, *oldport, newport, false);
		*oldport = newport;
	}
}

static struct sk_buff *__tcp6_gso_segment_list(struct sk_buff *skb,
					       netdev_features_t features)
{
	const struct ipv6hdr *iph;
	const struct tcphdr *th;
	struct sk_buff *seg;

	skb = skb_segment_list(skb, features, skb_mac_header_len(skb));
	if (IS_ERR(skb))
		return skb;

	th = tcp_hdr(skb);
	iph = ipv6_hdr(skb);
	for (seg = skb->next; seg; seg = seg->next) {
		struct tcphdr *th2 = tcp_hdr(seg);
		struct ipv6hdr *iph2 = ipv6_hdr(seg);

		__tcpv6_gso_segment_csum(seg, &iph2->saddr, &iph->saddr,
					 &th2->source, th->source);
		__tcpv6_gso_segment_csum(seg, &iph2->daddr, &iph->daddr,
					 &th2->dest, th->dest);
	}

	return skb;
}

static struct sk_buff *tcp6_gso_segment('''),
 ('	if (!pskb_may_pull(skb, sizeof(*th)))\n		return ERR_PTR(-EINVAL);\n', '''	if (!pskb_may_pull(skb, sizeof(*th)))
		return ERR_PTR(-EINVAL);

	if (skb_shinfo(skb)->gso_type & SKB_GSO_FRAGLIST) {
		th = tcp_hdr(skb);

		if (skb_pagelen(skb) - th->doff * 4 == skb_shinfo(skb)->gso_size)
			return __tcp6_gso_segment_list(skb, features);

		skb->ip_summed = CHECKSUM_NONE;
	}
'''))

# ---- 拆開時抄 TTL／TOS ----
edit('net/ipv4/af_inet.c',
 ('	bool udpfrag = false, fixedid = false, gso_partial, encap;\n', '	bool udpfrag = false, fixedid = false, gso_partial, encap;\n	bool flist;	/* padavan-tw：tw-gro.py */\n	u8 ttl, tos;\n'),
 ('	id = ntohs(iph->id);\n	proto = iph->protocol;\n\n	/* Warning', '	id = ntohs(iph->id);\n	proto = iph->protocol;\n	flist = !!(skb_shinfo(skb)->gso_type & SKB_GSO_FRAGLIST);\n	ttl = iph->ttl;\n	tos = iph->tos;\n\n	/* Warning'),
 ('		if (fixedid && !(ip_hdr(skb)->frag_off & htons(IP_DF)))\n			goto out;\n	}\n', '		if (fixedid && !(ip_hdr(skb)->frag_off & htons(IP_DF)))\n			goto out;\n	}\n	if (flist)\n		fixedid = true;	/* 每包留著自己的編號，不重編 */\n'),
 ('		iph->tot_len = htons(tot_len);\n		ip_send_check(iph);\n		if (encap)', '		iph->tot_len = htons(tot_len);\n		if (flist) {\n			iph->ttl = ttl;\n			iph->tos = tos;\n		}\n		ip_send_check(iph);\n		if (encap)'))
edit('net/ipv6/ip6_offload.c',
 ('	int nhoff;\n	bool gso_partial;\n\n	skb_reset_network_header(skb);\n', '	int nhoff;\n	bool gso_partial;\n	bool flist;	/* padavan-tw：tw-gro.py */\n	__be32 flow;\n	u8 hop;\n\n	skb_reset_network_header(skb);\n'),
 ('	ipv6h = ipv6_hdr(skb);\n	__skb_pull(skb, sizeof(*ipv6h));\n	segs = ERR_PTR(-EPROTONOSUPPORT);\n', '	ipv6h = ipv6_hdr(skb);\n	flist = !!(skb_shinfo(skb)->gso_type & SKB_GSO_FRAGLIST);\n	flow = *(__be32 *)ipv6h;\n	hop = ipv6h->hop_limit;\n	__skb_pull(skb, sizeof(*ipv6h));\n	segs = ERR_PTR(-EPROTONOSUPPORT);\n'),
 ('		ipv6h->payload_len = htons(payload_len);\n		skb->network_header', '		ipv6h->payload_len = htons(payload_len);\n		if (flist) {\n			*(__be32 *)ipv6h = flow;\n			ipv6h->hop_limit = hop;\n		}\n		skb->network_header'))

# ---- UDP：不能合併的封包（太短被補零、檢查碼狀態不同）不可以越過同一條連線還沒送出的 ----
# 上游直接送走這一包、留著前面的，順序就反了（2026-12-24 實測大小混合的 UDP 有 1.7% 亂序）。改成先讓前面的送出去。
edit('net/ipv4/udp_offload.c',
 ('static struct sk_buff *udp_gro_receive_segment(struct list_head *head,\n', '''/* padavan-tw：tw-gro.py。同一條連線還留著沒送出的那一串 */
static struct sk_buff *udp_gro_held(struct list_head *head, struct udphdr *uh)
{
	struct sk_buff *p;

	list_for_each_entry(p, head, list) {
		if (NAPI_GRO_CB(p)->same_flow &&
		    *(u32 *)&uh->source == *(u32 *)&udp_hdr(p)->source)
			return p;
	}
	return NULL;
}

static struct sk_buff *udp_gro_receive_segment(struct list_head *head,
'''),
 ('''	if (!uh->check) {
		NAPI_GRO_CB(skb)->flush = 1;
		return NULL;
''', '''	if (!uh->check) {
		NAPI_GRO_CB(skb)->flush = 1;
		return udp_gro_held(head, uh);
'''),
 ('''	if (ulen <= sizeof(*uh) || ulen != skb_gro_len(skb)) {
		NAPI_GRO_CB(skb)->flush = 1;
		return NULL;
''', '''	if (ulen <= sizeof(*uh) || ulen != skb_gro_len(skb)) {
		NAPI_GRO_CB(skb)->flush = 1;
		return udp_gro_held(head, uh);
'''),
 ('''		if (NAPI_GRO_CB(p)->flush_id != 1 ||
		    NAPI_GRO_CB(p)->count != 1 ||
		    !NAPI_GRO_CB(p)->is_atomic)
			flush |= NAPI_GRO_CB(p)->flush_id;
''', '''		if (NAPI_GRO_CB(p)->is_flist)
			;	/* 串列合併不看 IP 編號 */
		else if (NAPI_GRO_CB(p)->flush_id != 1 ||
		    NAPI_GRO_CB(p)->count != 1 ||
		    !NAPI_GRO_CB(p)->is_atomic)
			flush |= NAPI_GRO_CB(p)->flush_id;
'''),
 ('''				if (!pskb_may_pull(skb, skb_gro_offset(skb))) {
					NAPI_GRO_CB(skb)->flush = 1;
					return NULL;
''', '''				if (!pskb_may_pull(skb, skb_gro_offset(skb))) {
					NAPI_GRO_CB(skb)->flush = 1;
					return p;
'''),
 ('''				    (skb->csum_level != p->csum_level)) {
					NAPI_GRO_CB(skb)->flush = 1;
					return NULL;
''', '''				    (skb->csum_level != p->csum_level)) {
					NAPI_GRO_CB(skb)->flush = 1;
					return p;
'''))

# ---- br0、VLAN 整串往下傳 ----
edit('net/bridge/br_if.c',
 ('	features = netdev_add_tso_features(features, mask);\n', '	features = netdev_add_tso_features(features, mask);\n	/* padavan-tw：tw-gro.py，串列合併的封包整串交給下面的埠，到實體網卡才拆 */\n	features |= mask & (NETIF_F_FRAGLIST | NETIF_F_GSO_FRAGLIST);\n'))
edit('net/8021q/vlan_dev.c',
 ('			   NETIF_F_FRAGLIST | NETIF_F_GSO_SOFTWARE |\n', '			   NETIF_F_FRAGLIST | NETIF_F_GSO_SOFTWARE | NETIF_F_GSO_FRAGLIST |\n'),
 ('	features |= old_features & (NETIF_F_SOFT_FEATURES | NETIF_F_GSO_SOFTWARE);\n', '	features |= old_features & (NETIF_F_SOFT_FEATURES | NETIF_F_GSO_SOFTWARE);\n	/* padavan-tw：tw-gro.py */\n	features |= old_features & (NETIF_F_FRAGLIST | NETIF_F_GSO_FRAGLIST);\n'))

# ---- shortcut-fe 的 UDP ----
for f in ('sfe_ipv4.c', 'sfe_ipv6.c'):
    edit('net/shortcut-fe/' + f, ('	if (unlikely(len > cm->xmit_dev_mtu)) {\n', '	if (unlikely(len > cm->xmit_dev_mtu && !skb_is_gso(skb))) {	/* tw-gro.py */\n'))

# ---- PPPoE ----
edit('drivers/net/ppp/pppoe.c',
 ('static struct packet_type pppoes_ptype __read_mostly = {', '''/* padavan-tw：tw-gro.py，PPPoE session 封包的合併（上游較新核心的作法） */
#define PPPOE_GRO_HLEN	(sizeof(struct pppoe_hdr) + 2)

static __be16 pppoe_gro_proto(const struct pppoe_hdr *ph)
{
	switch (*(const __be16 *)(ph + 1)) {
	case cpu_to_be16(PPP_IP):
		return cpu_to_be16(ETH_P_IP);
#if IS_ENABLED(CONFIG_IPV6)
	case cpu_to_be16(PPP_IPV6):
		return cpu_to_be16(ETH_P_IPV6);
#endif
	}
	return 0;
}

static struct sk_buff *pppoe_gro_receive(struct list_head *head,
					 struct sk_buff *skb)
{
	unsigned int off = skb_gro_offset(skb), hlen = off + PPPOE_GRO_HLEN;
	const struct packet_offload *ptype;
	struct sk_buff *pp = NULL, *p;
	struct pppoe_hdr *ph, *ph2;
	int flush = 1;

	ph = skb_gro_header_fast(skb, off);
	if (skb_gro_header_hard(skb, hlen)) {
		ph = skb_gro_header_slow(skb, hlen, off);
		if (unlikely(!ph))
			goto out;
	}

	/* 只收 session 資料（ver 1、type 1、code 0），長度要剛好（沒有補零） */
	if (*(const __be16 *)ph != cpu_to_be16(0x1100) ||
	    skb_gro_len(skb) != ntohs(ph->length) + sizeof(*ph))
		goto out;

	ptype = gro_find_receive_by_type(pppoe_gro_proto(ph));
	if (!ptype)
		goto out;

	flush = 0;

	list_for_each_entry(p, head, list) {
		if (!NAPI_GRO_CB(p)->same_flow)
			continue;
		ph2 = (struct pppoe_hdr *)(p->data + off);
		if (ph->sid != ph2->sid || pppoe_gro_proto(ph) != pppoe_gro_proto(ph2))
			NAPI_GRO_CB(p)->same_flow = 0;
	}

	skb_gro_pull(skb, PPPOE_GRO_HLEN);
	skb_gro_postpull_rcsum(skb, ph, PPPOE_GRO_HLEN);
	pp = call_gro_receive(ptype->callbacks.gro_receive, head, skb);
out:
	skb_gro_flush_final(skb, pp, flush);
	return pp;
}

static int pppoe_gro_complete(struct sk_buff *skb, int nhoff)
{
	struct pppoe_hdr *ph = (struct pppoe_hdr *)(skb->data + nhoff);
	struct packet_offload *ptype;

	ptype = gro_find_complete_by_type(pppoe_gro_proto(ph));
	if (!ptype)
		return -ENOENT;

	ph->length = htons(skb->len - nhoff - sizeof(*ph));
	return ptype->callbacks.gro_complete(skb, nhoff + PPPOE_GRO_HLEN);
}

static struct packet_offload pppoe_packet_offload __read_mostly = {
	.type = cpu_to_be16(ETH_P_PPP_SES),
	.priority = 20,
	.callbacks = {
		.gro_receive = pppoe_gro_receive,
		.gro_complete = pppoe_gro_complete,
	},
};

static struct packet_type pppoes_ptype __read_mostly = {'''),
 ('	dev_add_pack(&pppoes_ptype);\n', '	dev_add_pack(&pppoes_ptype);\n	dev_add_offload(&pppoe_packet_offload);\n'),
 ('	dev_remove_pack(&pppoes_ptype);\n', '	dev_remove_offload(&pppoe_packet_offload);\n	dev_remove_pack(&pppoes_ptype);\n'))

print(f'tw-gro: 改了 {n} 個檔案')
