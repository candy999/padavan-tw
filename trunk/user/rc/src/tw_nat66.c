/*
 * padavan-tw：沒有委派前綴時自動 NAT66（nvram ip6_nat66_auto，預設開）
 *
 * 二級路由器常見的情況：WAN 從上一層拿得到全球 IPv6（SLAAC），但上一層只有一段 /64、沒有前綴可以再分
 * （例如 HiNet 只給主路由 /64），DHCPv6-PD 要不到前綴，區網就沒有 IPv6。
 * 這時在 br0 加一段 ULA（fdXX:XXXX:XXXX::/64，由 br0 的 MAC 算出，每台固定），
 * dnsmasq（constructor:br0）會自動用 RA 廣播；再用 ip6tables MASQUERADE 經 WAN 的位址出去。
 *
 * 由 watchdog 每輪（約 10 秒）呼叫 tw_nat66_check()：
 * - 啟用條件：路由器模式、IPv6 是原生 DHCPv6、LAN 前綴設自動、WAN 有全球 IPv6 位址、
 *   br0 連續 6 輪（約 60 秒）沒有全球前綴
 * - 解除條件：開關關掉、拿到真正的前綴、WAN 沒有全球 IPv6、模式改變
 * - 啟用期間每 6 輪確認位址與規則還在；防火牆重啟時 firewall_ex.c 的 ip6t_nat_rules() 會照 ip6_nat66_state 直接寫回規則
 * 狀態寫在暫存 nvram ip6_nat66_state（空白＝沒用；有值＝區網用的 ULA 前綴），給後台顯示
 *
 * 限制：手機、電腦依 RFC 6724，ULA 位址連外網時通常優先用 IPv4，NAT66 主要讓「只有 IPv6」的服務連得到
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <net/ethernet.h>
#include <net/if.h>
#include <arpa/inet.h>

#include "rc.h"

#if defined (USE_IPV6)

#define NAT66_GRACE_TICKS	6
#define NAT66_REFRESH_TICKS	6

static int nat66_on = 0;
static int nat66_noprefix = 0;
static int nat66_refresh = 0;
static char nat66_ula[48];	/* "fdxx:xxxx:xxxx::" */
static char nat66_wan[IFNAMSIZ + 1];

/* 介面上有沒有全球位址：want_ula＝0 只算非 ULA 的全球位址；1 只算 ULA */
static int
if_has_global6(const char *ifname, int want_ula)
{
	FILE *fp = fopen("/proc/net/if_inet6", "r");
	char addr[40], dev[IFNAMSIZ + 1];
	unsigned int idx, plen, scope, flags;
	int found = 0;

	if (!fp)
		return 0;
	while (fscanf(fp, "%32s %x %x %x %x %16s", addr, &idx, &plen, &scope, &flags, dev) == 6) {
		int is_ula;

		if (strcmp(dev, ifname) != 0 || scope != 0)	/* 0＝global */
			continue;
		is_ula = (addr[0] == 'f' && (addr[1] == 'c' || addr[1] == 'd'));
		if (is_ula == want_ula) {
			found = 1;
			break;
		}
	}
	fclose(fp);
	return found;
}

static int
nat66_wanted(char *wan_if, size_t wan_len)
{
	char *ifn;

	if (nvram_match("ip6_nat66_auto", "0"))
		return 0;
	if (get_ap_mode())
		return 0;
	if (get_ipv6_type() != IPV6_NATIVE_DHCP6)
		return 0;
	if (!nvram_match("ip6_lan_auto", "1"))
		return 0;

	ifn = get_wan_unit_value(0, "ifname6");
	if (!ifn || !*ifn || !is_interface_exist(ifn))
		return 0;
	if (!if_has_global6(ifn, 0))
		return 0;
	snprintf(wan_if, wan_len, "%s", ifn);
	return 1;
}

static void
nat66_rule(const char *op)
{
	doSystem("ip6tables -t nat %s POSTROUTING -s %s/64 -o %s -j MASQUERADE 2>/dev/null",
		op, nat66_ula, nat66_wan);
}

static void
nat66_ensure(void)
{
	if (!if_has_global6(IFNAME_BR, 1))
		doSystem("ip -6 addr add %s1/64 dev %s 2>/dev/null", nat66_ula, IFNAME_BR);
	doSystem("ip6tables -t nat -C POSTROUTING -s %s/64 -o %s -j MASQUERADE 2>/dev/null || "
		 "ip6tables -t nat -A POSTROUTING -s %s/64 -o %s -j MASQUERADE",
		nat66_ula, nat66_wan, nat66_ula, nat66_wan);
}

/* 每台固定的區網 ULA 前綴 "fdXX:XXXX:XXXX::"：RFC 4193 的 fd＋40 位元全域 ID，這裡用 br0 MAC 的後 5 個位元組。
 * NAT66 與黑潮 DNS 積極劫持共用同一段（路由器自己是 ::1） */
void
tw_lan_ula(char *buf, size_t len)
{
	unsigned char ea[ETHER_ADDR_LEN];

	if (!ether_atoe(nvram_safe_get("lan_hwaddr"), ea))
		memset(ea, 0x5a, sizeof(ea));
	snprintf(buf, len, "fd%02x:%02x%02x:%02x%02x::", ea[1], ea[2], ea[3], ea[4], ea[5]);
}

static void
nat66_enable(const char *wan_if)
{
	char prefix[64];

	tw_lan_ula(nat66_ula, sizeof(nat66_ula));
	snprintf(nat66_wan, sizeof(nat66_wan), "%s", wan_if);

	module_smart_load("ip6table_nat", NULL);
	module_smart_load("ip6t_MASQUERADE", NULL);
	nat66_ensure();

	snprintf(prefix, sizeof(prefix), "%s/64", nat66_ula);
	nvram_set_temp("ip6_nat66_state", prefix);
	nat66_on = 1;
	nat66_refresh = 0;
	logmessage("IPv6", "上一層沒有給可分配的前綴，區網改用 NAT66（%s，經 %s 出去）", prefix, nat66_wan);
}

static void
nat66_disable(const char *why)
{
	/* 不只刪記下來的 WAN：WAN 換介面時（例如改成 PPPoE），防火牆重啟會照 ip6_nat66_state
	 * 用新的介面寫回規則，接著拿到前綴就停用，只刪舊介面會留下一條。這個 ULA 的規則全部刪掉 */
	nat66_rule("-D");
	doSystem("ip6tables -t nat -S POSTROUTING 2>/dev/null | grep -F -- '-s %s/64 ' | grep MASQUERADE"
		 " | sed 's/^-A /-D /' | while read r; do ip6tables -t nat $r; done", nat66_ula);
#if defined (APP_KUROSHIO)
	/* 黑潮積極劫持也用這個位址（IPv6 DNS 導向它）：留著 */
	if (!is_kuroshio_hijack6())
#endif
	doSystem("ip -6 addr del %s1/64 dev %s 2>/dev/null", nat66_ula, IFNAME_BR);
	nvram_set_temp("ip6_nat66_state", "");
	nat66_on = 0;
	logmessage("IPv6", "停止 NAT66（%s）", why);
}

#if defined (APP_KUROSHIO)
/*
 * 黑潮 DNS 積極劫持的 IPv6 部分（照黑潮 OpenWrt：IPv6 導向 ULA，沒有 ULA 就建立）：
 * 路由器在 br0 上的 ULA "fdXX:XXXX:XXXX::1/64"（tw_lan_ula），dnsmasq（constructor:br0）會一併用 RA 廣播這段前綴，
 * 裝置一定連得到；防火牆把 IPv6 的 53 埠 DNAT 到它，RA／DHCPv6 也發它當 DNS（services_ex.c、firewall_ex.c）。
 * 位址可能被 IPv6 重啟（flush scope global）拿掉：watchdog 每輪（約 10 秒）經 tw_nat66_check() 補回
 */
static int kuro_ula_added = 0;

int
is_kuroshio_hijack6(void)
{
	return (is_kuroshio_hijack() && get_ipv6_type() != IPV6_DISABLED) ? 1 : 0;
}

int
kuroshio_ula6(char *buf, size_t len)
{
	char pfx[48];

	tw_lan_ula(pfx, sizeof(pfx));
	snprintf(buf, len, "%s1", pfx);
	return 1;
}

/* br0 上有沒有這個位址（/proc/net/if_inet6 是 32 個十六進位字元） */
static int
br_has_addr6(const char *addr)
{
	struct in6_addr a;
	char want[33], hex[40], dev[IFNAMSIZ + 1];
	unsigned int idx, plen, scope, flags;
	int i, found = 0;
	FILE *fp;

	if (inet_pton(AF_INET6, addr, &a) != 1)
		return 0;
	for (i = 0; i < 16; i++)
		sprintf(want + i * 2, "%02x", a.s6_addr[i]);
	fp = fopen("/proc/net/if_inet6", "r");
	if (!fp)
		return 0;
	while (fscanf(fp, "%32s %x %x %x %x %16s", hex, &idx, &plen, &scope, &flags, dev) == 6) {
		if (strcmp(dev, IFNAME_BR) == 0 && strcmp(hex, want) == 0) {
			found = 1;
			break;
		}
	}
	fclose(fp);
	return found;
}

void
tw_kuro_ula_check(void)
{
	char ula[48];

	kuroshio_ula6(ula, sizeof(ula));
	if (is_kuroshio_hijack6()) {
		if (!br_has_addr6(ula)) {
			doSystem("ip -6 addr add %s/64 dev %s 2>/dev/null", ula, IFNAME_BR);
			if (!kuro_ula_added)
				logmessage("黑潮DNS", "積極劫持：區網加上 IPv6 ULA %s（IPv6 的 DNS 導向這個位址）", ula);
			kuro_ula_added = 1;
		}
		if (!nvram_match("kuroshio_ula", ula))
			nvram_set_temp("kuroshio_ula", ula);
	} else if (kuro_ula_added) {
		/* 關掉積極劫持：自己加的位址拿掉（NAT66 正在用同一段時留著） */
		if (!nat66_on)
			doSystem("ip -6 addr del %s/64 dev %s 2>/dev/null", ula, IFNAME_BR);
		kuro_ula_added = 0;
		nvram_set_temp("kuroshio_ula", "");
	}
}
#endif

void
tw_nat66_check(void)
{
	char wan_if[IFNAMSIZ + 1];
	int want;

#if defined (APP_KUROSHIO)
	tw_kuro_ula_check();
#endif
	want = nat66_wanted(wan_if, sizeof(wan_if));

	if (nat66_on) {
		if (!want) {
			nat66_disable(nvram_match("ip6_nat66_auto", "0") ? "已關閉自動 NAT66" : "WAN 沒有 IPv6 或設定已變更");
			nat66_noprefix = 0;
			return;
		}
		if (if_has_global6(IFNAME_BR, 0)) {
			nat66_disable("已經拿到可分配的前綴");
			nat66_noprefix = 0;
			return;
		}
		if (strcmp(wan_if, nat66_wan) != 0) {
			/* WAN 介面換了（例如 PPPoE 重撥）：規則改到新介面 */
			nat66_rule("-D");
			snprintf(nat66_wan, sizeof(nat66_wan), "%s", wan_if);
			nat66_ensure();
			return;
		}
		if (++nat66_refresh >= NAT66_REFRESH_TICKS) {
			nat66_refresh = 0;
			nat66_ensure();
		}
		return;
	}

	if (!want || if_has_global6(IFNAME_BR, 0)) {
		nat66_noprefix = 0;
		return;
	}
	if (++nat66_noprefix < NAT66_GRACE_TICKS)
		return;
	nat66_enable(wan_if);
}

#else

void
tw_nat66_check(void)
{
}

#endif
