/*
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston,
 * MA 02111-1307 USA
 */

#include <ralink_boards.h>
#include "nvram_linux.h"
#include "netutils.h"
#include "defaults.h"

#define STR1(x) #x
#define STR(x) STR1(x)

struct nvram_pair router_defaults[] = {
	/* Restore defaults */
	{ "restore_defaults", "0" },	/* Set to 0 to not restore defaults on boot */
	{ "nvram_manual", "0" },		/* Manual commit mode: 1: manual, 0: auto */

#if defined (USE_NAND_FLASH)
	{ "mtd_rwfs_mount", "0" },		/* Allow mount MTD RWFS partition on boot */
#endif

	/* Miscellaneous parameters */
	{ "time_zone", DEF_TIMEZONE },
	{ "preferred_lang", "TW" },
	{ "log_float_ui", "0" },		/* WebUI syslog float panel mode */
	{ "log_ipaddr", "" },			/* syslog recipient IP */
	{ "log_port", "514" },			/* syslog recipient Port */
	{ "log_level", "0" },			/* Bitmask 0:off 1:denied 2:accepted */
	{ "console_loglevel", "7" },	/* Kernel panics only */
	{ "stats_server", "" },			/* URL for posting stats */

	/* Big switches */
	{ "fw_enable_x", "1" },

	/* LAN H/W parameters */
	{ "lan_hwaddr", "" },			/* LAN interface MAC address */

	/* LAN TCP/IP parameters */
	{ "lan_proto_x", "1" },			/* DHCP client [static|dhcp] in AP mode */
	{ "lan_dhcpd_x", "0" },			/* DHCP server in AP mode */
	{ "lan_ipaddr", DEF_LAN_ADDR },	/* LAN IP address */
	{ "lan_netmask", DEF_LAN_MASK },/* LAN netmask */
	{ "lan_gateway", DEF_LAN_ADDR },/* LAN gateway */
	{ "lan_dns_x", "1" },			/* LAN DNS [static|dhcp] */
	{ "lan_dns1", "" },				/* LAN DNS1 */
	{ "lan_dns2", "" },				/* LAN DNS2 */
	{ "lan_domain", "lan" },		/* LAN domain name */
	{ "lan_stp", "1" },				/* LAN spanning tree protocol */
	{ "tw_wifi_bpdu", "2" },			/* padavan-tw：Wi-Fi BPDU 擋法 0＝不擋 1＝只擋收進來的 2＝收送都擋（收進來的都記錄） */
	{ "tw_uplink", "" },				/* padavan-tw：AP 模式怎麼接回主路由器 both／wire／wifi（tw_aplink.c） */
	{ "tw_ap_lean", "1" },				/* padavan-tw：AP 模式只留有線、Wi-Fi 與後台（0＝照舊啟動其他服務） */
	{ "tw_wire_proto", "" },			/* padavan-tw：改用 Wi-Fi 上網前的 WAN 連線方式，改回網路線時用 */
	{ "tw_sync", "" },				/* padavan-tw：多台 AP 同步 Wi-Fi：src＝以這台為準、follow＝跟著別台（tw_sync.c） */
	{ "tw_ap_name", "" },				/* padavan-tw：這台在「多台 AP」的名字（空白＝用 computer_name） */
	{ "wl_sta_bssid", "" },				/* padavan-tw：同名 AP 有好幾台時指定接哪一台（空白＝自動） */
	{ "rt_sta_bssid", "" },
	{ "tw_apcli_guard", "1" },			/* padavan-tw：AP 模式的無線中繼防迴圈 0＝關閉（tw_aplink.c） */
	{ "tw_mod_auto", "1" },				/* padavan-tw：自動偵測中華電信 MOD 機上盒接的 LAN 孔，設成 MOD 專用孔（tw_mod.c） */
	{ "tw_zram", "2" },				/* padavan-tw：壓縮記憶體（zram）0＝關 1＝一直開 2＝自動（tw_zram.c） */
	{ "tw_wifi_fast", "1" },			/* padavan-tw：急速連線（Wi-Fi 介面一啟用就轉送；Wi-Fi 收到 BPDU 時自動退回 8 秒） */

	/* WAN H/W parameters */
	{ "wan_ifname", IFNAME_WAN },	/* WAN interface name */
	{ "wan_hwaddr", "" },			/* WAN interface MAC address */

	/* WAN TCP/IP parameters */
	{ "wan_proto", "dhcp" },		/* [static|dhcp|pppoe|pptp|l2tp|disabled] */
	{ "wan_ipaddr", "0.0.0.0" },	/* WAN IP address */
	{ "wan_netmask", "0.0.0.0" },	/* WAN netmask */
	{ "wan_gateway", "0.0.0.0" },	/* WAN gateway */
	{ "wan_dnsenable_x", "1" },
	{ "wan_dns1_x", "" },
	{ "wan_dns2_x", "" },
	{ "wan_dns3_x", "" },
	{ "wan_hostname", "" },			/* WAN hostname */
	{ "wan_vci", "" },				/* WAN vendor class identifier (OPT-60) */
	{ "wan_ttl_fix", "0" },
	{ "wan_ttl_value", "0" },
	{ "wan_hwaddr_x", "" },
	{ "wan_nat_x", "1" },
	{ "wan_mtu", "1500" },
	{ "wan_auth_mode", "0" },
	{ "wan_auth_user", "" },
	{ "wan_auth_pass", "" },
	{ "wan_auth_host", "10.0.0.1" },
	{ "wan_route_x", "IP_Routed" },
	{ "wan_src_phy", "0" },
	{ "wan_stb_x", "0" },
	{ "wan_stb_iso", "1" },
	{ "vlan_filter", "0" },
	{ "vlan_vid_cpu", "" },
	{ "vlan_pri_cpu", "0" },
	{ "vlan_vid_iptv", "" },
	{ "vlan_pri_iptv", "0" },
	{ "vlan_vid_lan1", "" },
	{ "vlan_pri_lan1", "0" },
	{ "vlan_tag_lan1", "0" },
	{ "vlan_vid_lan2", "" },
	{ "vlan_pri_lan2", "0" },
	{ "vlan_tag_lan2", "0" },
	{ "vlan_vid_lan3", "" },
	{ "vlan_pri_lan3", "0" },
	{ "vlan_tag_lan3", "0" },
	{ "vlan_vid_lan4", "" },
	{ "vlan_pri_lan4", "0" },
	{ "vlan_tag_lan4", "0" },
	{ "x_DHCPClient", "1" },

	/* VLAN IPTV path */
	{ "viptv_mode", "0" },
	{ "viptv_ipaddr", "0.0.0.0" },
	{ "viptv_netmask", "0.0.0.0" },
	{ "viptv_gateway", "0.0.0.0" },

	/* PPP VPN parameters */
	{ "wan_pppoe_mwanenable", "0" },/* MWAN support */
	{ "wan_pppoe_sync", "1" },		/* PPP sync support */
	{ "wan_pppoe_num", "1" },		/* PPP username */
	{ "wan_pppoe_username", "" },	/* PPP username */
	{ "wan_pppoe_passwd", "" },	    /* PPP password */
	{ "wan_pppoe_idletime", "0" },	/* PPP idle time */
	{ "wan_pppoe_demand", "0" },	/* Dial on demand */
	{ "wan_pppoe_txonly_x", "0" },
	{ "wan_pppoe_service", "" },	/* PPPoE service name */
	{ "wan_pppoe_ac", "" },			/* PPPoE access concentrator name */
	{ "wan_pppoe_man", "1" },		/* PPPoE & MAN */
	{ "pppoemwan_staticnum_x", "0" },
	{ "pppoemwan_443", "0" },
	/* padavan-tw：中華電信 PPPoE 實務上用 1480 較穩（PPPoE 理論值 1492），只少 0.8% 的封包容量 */
	{ "wan_pppoe_mtu", "1480" },	/* Negotiate MTU to the smaller of this value or the peer MRU */
	{ "wan_pppoe_mru", "1480" },	/* Negotiate MRU to this value */
	{ "wan_pptp_mtu", "1400" },		/* Negotiate MTU to the smaller of this value or the peer MRU */
	{ "wan_pptp_mru", "1400" },		/* Negotiate MRU to this value */
	{ "wan_l2tp_mtu", "1460" },		/* Negotiate MTU to the smaller of this value or the peer MRU */
	{ "wan_l2tp_mru", "1460" },		/* Negotiate MRU to this value */
#if defined (APP_RPL2TP)
	{ "wan_l2tpd", "0" },			/* L2TP control daemon (xL2TPD/RP-L2TP) */
#endif
	{ "wan_ppp_peer", "" },			/* VPN server address */
	{ "wan_ppp_auth", "0" },		/* PPP authentication */
	{ "wan_ppp_mppe", "0" },		/* MPPE encryption */
	{ "wan_ppp_lcp", "1" },			/* Automatically send LCP requests */
	{ "wan_ppp_alcp", "0" },		/* Adaptive LCP Echo */
	{ "wan_ppp_pppd", "" },			/* Custom PPPD options */

	/* Exposed station */
	{ "dmz_ip", "" },

	/* Web server parameters */
	{ "http_username", SYS_USER_ROOT },		/* Username */
	{ "http_passwd", DEF_ROOT_PASSWORD },	/* Password */
	{ "http_access", "2" },			/* HTTP access (0: ALL, 1: LAN only, 2: LAN + Wireless MainAP) */
	{ "http_proto", "0" },			/* HTTP proto (0: HTTP, 1: HTTPS, 2: Both) */
	{ "http_lanport", "80" },		/* HTTP LAN port to listen on */
	{ "https_lport", "443" },		/* HTTPS LAN port to listen on */
	{ "https_clist", DEF_HTTPS_CIPH_LIST },	/* HTTPS SSL cipher list */
	{ "fw_dos_x", "0" },			/* DoS Attacks Protection */
	{ "dr_enable_x", "1" },			/* Use DHCP Routes */
	{ "mr_enable_x", "1" },			/* Multicast Routing to LAN */
	{ "mr_qleave_x", "1" },

#if BOARD_HAS_5G_RADIO
	/* 5GHz Wireless parameters */
	{ "wl_country_code", DEF_WLAN_5G_CC },	/* Country Code (default obtained from driver) */
	{ "wl_ssid", DEF_WLAN_5G_SSID },		/* Service set ID (network name) */
#if defined(BOARD_HAS_5G_11AX) && BOARD_HAS_5G_11AX
	{ "wl_gmode", "5" },			/* A/N/AC/AX Mixed */
#elif BOARD_HAS_5G_11AC
	{ "wl_gmode", "3" },			/* N/AC Mixed */
#else
	{ "wl_gmode", "2" },			/* A/N Mixed */
#endif
	{ "wl_mcs_mode", "0" },
	{ "wl_channel", "0" },			/* Channel number */
	{ "wl_bcn", "100" },			/* Beacon interval */
	{ "wl_dtim", "1" },			    /* DTIM period */
	{ "wl_rts", "2347" },			/* RTS threshold */
	{ "wl_frag", "2346" },			/* Fragmentation threshold */
	{ "wl_ap_isolate", "0" },		/* AP isolate mode */
	{ "wl_closed", "0" },			/* Closed (hidden) network */
	{ "wl_macmode", "disabled" },	/* "allow" only, "deny" only, or "disabled"(allow all) */
	{ "wl_maclist", "" },			/* xx:xx:xx:xx:xx:xx ... */
	{ "wl_wme", "1" },			    /* WME mode (off|on) */
	{ "wl_wme_no_ack", "off" },		/* WME No-Acknowledgment mode */
	{ "wl_auth_mode", "psk" },		/* Network authentication mode: WPAx Personal */
	{ "wl_key", "1" },				/* Current WEP key */
	{ "wl_key1", "" },				/* 5/13 char ASCII or 10/26 char hex */
	{ "wl_key2", "" },				/* 5/13 char ASCII or 10/26 char hex */
	{ "wl_key3", "" },				/* 5/13 char ASCII or 10/26 char hex */
	{ "wl_key4", "" },				/* 5/13 char ASCII or 10/26 char hex */
	{ "wl_key_type", "0" } ,		/* WEP key format (HEX/ASCII)*/
	{ "wl_mrate", "2" },			/* Mcast Rate */
	{ "wl_crypto", "aes" },			/* WPA data encryption */
	{ "wl_wpa_psk", DEF_WLAN_5G_PSK },	/* WPA pre-shared key */
	{ "wl_wpa_gtk_rekey", "3600" },		/* GTK rotation interval */
	{ "wl_radius_ipaddr", ""},			/* RADIUS server IP address */
	{ "wl_radius_port", "1812" },		/* RADIUS server UDP port */
	{ "wl_radius_key", "" },			/* RADIUS shared secret */
	{ "wl_radio_x", "1" },				/* Enable (1) or disable (0) radio */
	{ "wl_IgmpSnEnable", "1" },
	{ "wl_TxPower", "100" },
	{ "wl_TxBurst", "1" },
	{ "wl_PktAggregate", "1" },
	{ "wl_APSDCapable", "0" },
	{ "wl_HT_OpMode", "0" },	/* padavan-tw：5G 預設混合模式（不用 Greenfield）；D3 實測 5 輪 0 斷線，Greenfield 5 輪 1 次斷線 */
	{ "wl_pmf", "0" },
	{ "wl_pmfsha256", "0" },
#if BOARD_HAS_5G_11AC
	{ "wl_HT_BW", "2" },
#else
	{ "wl_HT_BW", "1" },
#endif
	{ "wl_txbf", "1" },
	{ "wl_ssid2",  DEF_WLAN_5G_SSID },
	{ "wl_mode_x", "0" },				/* 5GHz Wireless Bridge Mode */
	{ "wl_wdsapply_x", "0" },
	{ "wl_wdsnum_x", "0" },
	{ "wl_wep_x", "0" },
	{ "wl_phrase_x", "" },
	{ "wl_radio_date_x", "1111111" },
	{ "wl_radio_time_x", "00002359" },
	{ "wl_radio_time2_x", "00002359" },
	{ "wl_macnum_x", "0" },
	{ "wl_wdslist_x", "" },
	{ "wl_maclist_x", "" },
	{ "wl_wpa_mode", "2" },
	{ "wl_stream_tx", STR(BOARD_NUM_ANT_5G_TX) },
	{ "wl_stream_rx", STR(BOARD_NUM_ANT_5G_RX) },
	{ "wl_preamble", "1" },
	{ "wl_greenap", "0" },				/* 5GHz GreenAP */
	{ "wl_ldpc", "3" },
#if defined (USE_WID_5G) && (USE_WID_5G==7615 || USE_WID_5G==7915)
	{ "wl_stbc", "3" },
#else
	{ "wl_stbc", "0" },
#endif
	{ "wl_HT_RDG", "0" },
#if defined (USE_WID_5G) && (USE_WID_5G==7615 || USE_WID_5G==7915)
	{ "wl_HT_AMSDU", "1" },
	{ "wl_HT_BAWinSize", "256" },
	{ "wl_mumimo", "1" },
	{ "wl_band_steering", "0" },		/* band steering AP 5Ghz */
#else
	{ "wl_HT_AMSDU", "0" },
	{ "wl_HT_BAWinSize", "64" },
#endif
	{ "wl_HT_80211KV", "1" },	/* padavan-tw：802.11k/v/r 預設開啟（2026-11-20 起 r 也開）；看到 r 就連不上的舊裝置改連 IoT 網路（第二個 SSID 不宣告 k/v/r） */
	{ "wl_HT_80211R", "1" },
	{ "wl_HT_MpduDensity", "5" },
	{ "wl_HT_AutoBA", "1" },
	{ "wl_VgaClamp", "0" },
	{ "wl_KickStaRssiLow", "0" },
	{ "wl_AssocReqRssiThres", "0" },

	// guest AP 5GHz
	{ "wl_guest_enable", "0" },
	{ "wl_guest_date_x", "1111111" },
	{ "wl_guest_time_x", "00002359" },
	{ "wl_guest_time2_x", "00002359" },
	{ "wl_guest_ssid", DEF_WLAN_5G_GSSID },
	{ "wl_guest_closed", "0" },
	{ "wl_guest_ap_isolate", "1" },
	{ "wl_guest_lan_isolate", "1" },
	{ "wl_guest_auth_mode", "open" },
	{ "wl_guest_wpa_mode", "2" },
	{ "wl_guest_crypto", "aes" },
	{ "wl_guest_wpa_psk", "" },
	{ "wl_guest_macrule", "0" },
	{ "wl_guest_mcs_mode", "0" },

	// ApCli 5GHz
	{ "wl_sta_ssid", "" },
	{ "wl_sta_auth_mode", "psk" },
	{ "wl_sta_wpa_mode", "2" },
	{ "wl_sta_crypto", "aes" },
	{ "wl_sta_wpa_psk", "" },
	{ "wl_sta_wisp", "1" },
	{ "wl_sta_auto", "1" },
#endif

#if BOARD_HAS_2G_RADIO
	/* 2.4GHz Wireless parameters */
	{ "rt_country_code", DEF_WLAN_2G_CC },
	{ "rt_ssid", DEF_WLAN_2G_SSID },
#if defined(BOARD_HAS_2G_11AX) && BOARD_HAS_2G_11AX
	{ "rt_gmode", "6" },			/* b/g/n/ax mixed */
#else
	{ "rt_gmode", "5" },			/* g/n mixed */
#endif
	{ "rt_mcs_mode", "0" },
	{ "rt_channel", "0" },			/* Channel number */
	{ "rt_bcn", "100" },
	{ "rt_dtim", "1" },
	{ "rt_gmode_protection", "auto" },
	{ "rt_rts", "2347" },
	{ "rt_frag", "2346" },
	{ "rt_ap_isolate", "0" },
	{ "rt_closed", "0" },			/* Closed (hidden) network */
	{ "rt_macmode", "disabled" },
	{ "rt_mrate", "2" },
	{ "rt_mode", "ap" },
	{ "rt_HT_BW", "1" },		/* padavan-tw：2.4G 預設 40 MHz（使用者決定 2026-12-01：都很壅擠，硬擠還是比較快；共存偵測關閉，不會自動退回 20 MHz） */
	{ "rt_HT_EXTCHA", "1" },
	{ "rt_HT_OpMode", "0" },	/* padavan-tw：Greenfield 關（跟 5G 的實測結論一致；預設 g/n 模式下驅動本來就寫 0，只有改成純 N 才有差） */
	{ "rt_wme", "1" },
	{ "rt_wme_no_ack", "off" },
	{ "rt_IgmpSnEnable", "1" },
	{ "rt_TxPower", "100" },
	{ "rt_TxBurst", "1" },
	{ "rt_PktAggregate", "1" },
	{ "rt_APSDCapable", "0" },
	{ "rt_auth_mode", "psk" },
	{ "rt_crypto", "aes" },
	{ "rt_wpa_psk", DEF_WLAN_2G_PSK },
	{ "rt_wpa_gtk_rekey", "3600" },
	{ "rt_key", "1" },
	{ "rt_key_type", "0" } ,
	{ "rt_key1", "" },
	{ "rt_key2", "" },
	{ "rt_key3", "" },
	{ "rt_key4", "" },
	{ "rt_radius_ipaddr", "" },
	{ "rt_radius_port", "1812" },
	{ "rt_radius_key", "" },
	{ "rt_radio_x", "1" },
	{ "rt_ssid2", DEF_WLAN_2G_SSID },
	{ "rt_mode_x", "0" },			/* 2.4GHz Wireless Bridge Mode */
	{ "rt_wdsapply_x", "0" },
	{ "rt_wdsnum_x", "0" },
	{ "rt_wep_x", "0" },
	{ "rt_phrase_x", "" },
	{ "rt_radio_date_x", "1111111" },
	{ "rt_radio_time_x", "00002359" },
	{ "rt_radio_time2_x", "00002359" },
	{ "rt_macnum_x", "0" },
	{ "rt_wdslist_x", "" },
	{ "rt_maclist_x", "" },
	{ "rt_wpa_mode", "2" },
	{ "rt_stream_tx", STR(BOARD_NUM_ANT_2G_TX) },
	{ "rt_stream_rx", STR(BOARD_NUM_ANT_2G_RX) },
	{ "rt_preamble", "1" },
	{ "rt_greenap", "0" },			/* 2.4GHz GreenAP */
	{ "rt_pmf", "0" },
	{ "rt_pmfsha256", "0" },
	{ "rt_HT_RDG", "0" },
	{ "rt_HT_AMSDU", "1" },
	{ "rt_HT_80211KV", "1" },
	{ "rt_HT_80211R", "1" },
	{ "rt_HT_MpduDensity", "5" },
	{ "rt_band_steering", "0" },	/* band steering AP 2.4Ghz */
#if defined (USE_WID_2G) && (USE_WID_2G==7615 || USE_WID_2G==7915)
	{ "rt_HT_BAWinSize", "256" },
	{ "rt_ldpc", "1" },
	{ "rt_turbo_qam", "1" },
	{ "rt_airtimefairness", "1" },
#else
	{ "rt_HT_BAWinSize", "64" },
	{ "rt_ldpc", "0" },
#endif
	{ "rt_stbc", "1" },
	{ "rt_HT_AutoBA", "1" },
	{ "rt_VgaClamp", "0" },
	{ "rt_KickStaRssiLow", "0" },
	{ "rt_AssocReqRssiThres", "0" },

	// guest AP 2.4GHz
	{ "rt_guest_enable", "0" },
	{ "rt_guest_date_x", "1111111" },
	{ "rt_guest_time_x", "00002359" },
	{ "rt_guest_time2_x", "00002359" },
	{ "rt_guest_ssid", DEF_WLAN_2G_GSSID },
	{ "rt_guest_closed", "0" },
	{ "rt_guest_ap_isolate", "1" },
	{ "rt_guest_lan_isolate", "1" },
	{ "rt_guest_auth_mode", "open" },
	{ "rt_guest_wpa_mode", "2" },
	{ "rt_guest_crypto", "aes" },
	{ "rt_guest_wpa_psk", "" },
	{ "rt_guest_macrule", "0" },
	{ "rt_guest_mcs_mode", "0" },

	// ApCli 2.4GHz
	{ "rt_sta_ssid", "" },
	{ "rt_sta_auth_mode", "psk" },
	{ "rt_sta_wpa_mode", "2" },
	{ "rt_sta_crypto", "aes" },
	{ "rt_sta_wpa_psk", "" },
	{ "rt_sta_wisp", "1" },
	{ "rt_sta_auto", "1" },
#endif

	// USB related
	{ "acc_num", "0" },
	{ "enable_ftp", "0" },
	{ "enable_samba", "0" },
	{ "st_samba_fp", "0" },
	{ "st_samba_mode", "1" },
	{ "st_samba_lmb", "1" },
	{ "st_samba_workgroup", DEF_SMB_WORKGROUP },
	{ "st_ftp_mode", "1" },
	{ "st_ftp_log", "0" },
	{ "st_ftp_pmin", "50000" },
	{ "st_ftp_pmax", "50100" },
	{ "st_ftp_anmr", "0" },
	{ "st_max_user", "10" },
	{ "apps_dms", "0" },
	{ "apps_itunes", "0"},
	{ "sh_num", "0" },
	{ "computer_name", BOARD_NAME },
	{ "pcache_reclaim", "2" },
	{ "usb3_disable", "0" },
	{ "u2ec_enable", "1" },
	{ "lprd_enable", "1" },
	{ "rawd_enable", "0" },
	{ "achk_enable", "1" },
	{ "nfsd_enable", "0" },
	{ "optw_enable", "0" },
	{ "dlna_disc", "895" },
	{ "dlna_root", "0" },
	{ "dlna_sort", "0" },
	{ "dlna_src1", "/media/AiDisk_a1" },
	{ "dlna_src2", "" },
	{ "dlna_src3", "" },
	{ "dlna_rescan", "0"},
	{ "trmd_enable", "0" },
	{ "trmd_pport", "51413" },
	{ "trmd_rport", "9091" },
	{ "trmd_ropen", "0" },
	{ "aria_enable", "0" },
	{ "aria_pport", "16888" },
	{ "aria_rport", "6800" },
	{ "aria_ropen", "0" },
	{ "hdd_spindt", "0" },
	{ "hdd_apmoff", "0" },

	{ "ip6_service", "dhcp6" },			/* IPV6 */
	{ "ip6_wan_if", "0" },

	{ "ip6_6in4_remote", "" },
	{ "ip6_6to4_relay", "192.88.99.1" },
	{ "ip6_6rd_relay", "" },
	{ "ip6_6rd_size", "0" },
	{ "ip6_6rd_dhcp", "1" },
	{ "ip6_sit_mtu", "1280" },
	{ "ip6_sit_ttl", "64" },

	{ "ip6_wan_dhcp", "0" },
	{ "ip6_wan_priv", "0" },
	{ "ip6_wan_addr", "" },
	{ "ip6_wan_size", "64" },
	{ "ip6_wan_gate", "" },

	{ "ip6_dns_auto", "1" },
	{ "ip6_dns1", "" },
	{ "ip6_dns2", "" },
	{ "ip6_dns3", "" },

	{ "ip6_lan_auto", "1" },
	{ "ip6_nat66_auto", "1" },	/* padavan-tw：WAN 有 IPv6 但拿不到可分配的前綴時，區網自動改用 NAT66（ULA） */
	{ "ip6_lan_addr", "fc00:101:101::1" },
	{ "ip6_lan_size", "64" },
	{ "ip6_lan_radv", "1" },
	{ "ip6_lan_dhcp", "1" },
	{ "ip6_lan_sflt", "1800" },
	{ "ip6_lan_sfps", "4096" }, // 0x1000
	{ "ip6_lan_sfpe", "4352" }, // 0x1100

	{ "upnp_enable_x", "1" },
	{ "upnp_proto", "0" },
	{ "upnp_secure", "1" },
	{ "upnp_clean_min", "10" },
	{ "upnp_clean_int", "600" },
	{ "upnp_iport_min", "21" },
	{ "upnp_iport_max", "65535" },
	{ "upnp_eport_min", "80" },
	{ "upnp_eport_max", "65535" },
	{ "vts_enable_x", "0" },
	{ "vts_num_x", "0" },
	{ "sp_battle_ips", "0" },
	{ "fw_log_x", "none" },
	{ "misc_http_x", "0" },
	{ "misc_httpport_x", "8080" },
	{ "https_wopen", "0" },
	{ "https_wport", "8443" },
	{ "udpxy_wopen", "0" },
	{ "udpxy_wport", "34040" },
	{ "ftpd_wopen", "0" },
	{ "ftpd_wport", "21" },
	{ "sshd_wopen", "0" },
	{ "sshd_wport", "10022" },
	{ "sshd_wbfp", "2" },
	{ "misc_lpr_x", "0" },
	{ "misc_ping_x", "0" },
	{ "fw_lw_enable_x", "0" },
	{ "filter_lw_date_x", "1111111" },
	{ "filter_lw_time_x", "00002359" },
	{ "filter_lw_default_x", "ACCEPT" },
	{ "filter_lw_icmp_x", "" },
	{ "filter_lw_num_x", "0" },
	{ "url_enable_x", "0" },
	{ "url_date_x", "1111111" },
	{ "url_time_x", "00002359" },
	{ "url_mac_x", "" },
	{ "url_inv_x", "0" },
	{ "url_num_x", "0" },
	{ "macfilter_enable_x", "0" },
	{ "macfilter_num_x", "0" },
	{ "sr_enable_x", "0" },
	{ "sr_rip_x", "0" },
	{ "sr_num_x", "0" },
	{ "dr_static_rip_x", "0" },
	{ "dr_static_matric_x", "1" },
	{ "dr_default_x", "1" },
	{ "dr_staticnum_x", "0" },
	{ "dr_staticipaddr_x", "" },
	{ "dr_staticnetmask_x", "0" },
	{ "dr_staticgateway_x", "" },

#if defined(APP_SCUT)
	/* scutclient related */
	{ "scutclient_enable", "0" },
	{ "scutclient_debug", "0" },
	{ "scutclient_hostname", "Lenovo-PC" },
	{ "scutclient_server_auth_ip", "202.38.210.131" },
	{ "scutclient_skip_udp_hb", "0" },
	{ "scutclient_version", "4472434f4d0096022a" },
	{ "scutclient_hash", "2ec15ad258aee9604b18f2f8114da38db16efd00" },
	{ "scutclient_username", "" },
	{ "scutclient_password", "" },
	{ "scutclient_watchcat", "1" },
	{ "scutclient_wdg_force", "1" },
#endif

#if defined(APP_MENTOHUST)
	/* mentohust related */
	{ "mentohust_enable", "0" },
	{ "mentohust_username", "" },
	{ "mentohust_password", "" },
	{ "mentohust_nic", "" },
	{ "mentohust_ip", "" },
	{ "mentohust_mask", "" },
	{ "mentohust_gw", "" },
	{ "mentohust_dns", "" },
	{ "mentohust_pinghost", "" },
	{ "mentohust_timeout", "8" },
	{ "mentohust_interval", "30" },
	{ "mentohust_restart_wait", "15" },
	{ "mentohust_maxfail", "0" },
	{ "mentohust_startmode", "1" },
	{ "mentohust_dhcp", "0" },
	{ "mentohust_daemon", "1" },
	{ "mentohust_service", "0" },
	{ "mentohust_ver", "0.00" },
	{ "mentohust_datafile", "/etc/storage/mentohust/" },
	{ "mentohust_dhcpscript", "" },
#endif

#if defined(APP_TTYD)
	/* ttyd related */
	{ "ttyd_enable", "0" },
	{ "ttyd_port", "7681" },
#endif

#if defined(APP_VLMCSD)
	/* vlmcsd */
	{ "vlmcsd_enable", "0" },
#endif

#if defined (APP_IPERF3)
	/* iperf3 */
	{ "iperf3_enable", "0" },
#endif

#if defined(APP_DNSFORWARDER)
	/* dns-forwarder */
	{ "dns_forwarder_enable", "0" },
	{ "dns_forwarder_port", "5353" },
	{ "dns_forwarder_bind", "0.0.0.0" },
	{ "dns_forwarder_server", "8.8.4.4:53" },
#endif

#if defined(APP_SHADOWSOCKS)
	/* shadowsocks */
	{ "ss_enable", "0" },
	{ "global_server", "nil" }, 	//nil 停用
	{ "udp_relay_server", "nil" }, 	//nil 停用 same 与主服务相同
	{ "ss_threads", "0" },
	{ "ss_run_mode", "gfw" }, 	 	//gfw router all oversea
	{ "s_dports", "0" },
	{ "lan_con", "0" },
	{ "pdnsd_enable", "0" },
	{ "ss_chdns", "0" },
	{ "china_dns", "223.5.5.5#53" },
	{ "tunnel_forward", "8.8.8.8#53" },
	{ "ss_cgroups", "0" },
	{ "ss_cgoups_cpu_s", "512" },
	{ "ss_cgoups_mem_s", "20M" },
	{ "ss_watchcat", "0" },
	{ "socks5_enable", "nil" }, 	//nil 停用 same 与主服务相同
	{ "socks5_port", "1088" },
	{ "ss_adblock", "0" },
	{ "ss_adblock_url", "https://anti-ad.net/anti-ad-for-dnsmasq.conf"},
	{ "ss_update_chnroute", "1" },
	{ "ss_chnroute_url", "https://ispip.clang.cn/all_cn.txt"},
	{ "ss_update_gfwlist", "1" },
	{ "ss_gfwlist_url", "https://cdn.jsdelivr.net/gh/YW5vbnltb3Vz/domain-list-community@release/gfwlist.txt"},
	{ "ss_type", "0" },
	{ "backup_server", "nil" },
	{ "ssp_local_port", "1080" },
	{ "ssp_dns_ip", "2" },
	{ "socks5_s_username", "" },
	{ "socks5_s_password", "" },
	{ "ss_schedule_enable", "0" },
	{ "ss_schedule", "00000000000" },

	{ "ss_mode", "1" },
	{ "ss_server", "127.0.0.1" },
	{ "ss_server_port", "8989" },
	{ "ss_key", "Secret" },
	{ "ss_method", "rc4-md5" },
	{ "ss_own", "1" },
	{ "ss_local_port", "1080" },
	{ "ss_mtu", "1492" },
	{ "ss_router_proxy", "1" },
	{ "ss_lower_port_only", "1" },
	{ "ss_timeout", "60"},
	{ "ss_protocol", "origin"},
	{ "ss_proto_param", ""},
	{ "ss_obfs", "plain"},
	{ "ss_obfs_param", ""},

	{ "ss-tunnel_enable", "0" },
	{ "ss-tunnel_local_port", "5353" },
	{ "ss-tunnel_remote", "8.8.4.4:53" },
	{ "ss-tunnel_mtu", "1492" },
	
	{ "ssp_staticnum_x", "0" },
	
	{ "v2_type_tcp", "none" },
	{ "v2_type_mkcp", "none" },
	{ "v2_mkcp_mtu", "1350" },
	{ "v2_mkcp_tti", "50" },
	{ "v2_mkcp_uplink", "50" },
	{ "v2_mkcp_downlink", "20" },
	{ "v2_mkcp_readbu", "2" },
	{ "v2_mkcp_writebu", "2" },
	{ "v2_mkcp_congestion", "0" },
	{ "v2_webs_host", "" },
	{ "v2_webs_path", "" },
	{ "v2_http2_host", "" },
	{ "v2_http2_path", "" },
	{ "v2_tls", "0" },
	{ "v2_mux", "0" },
	
	/*SS 订阅*/
	{ "ss_list", "0" },
	{ "d_server", "" },
	{ "d_port", "" },
	{ "d_type", "" },
	{ "ud_type", "" },
	{ "s5_type", "" },
	{ "d_v2_aid", "" },
	{ "d_v2_uid", "" },
	{ "d_v2_security", "" },
	{ "d_v2_net", "" },
	{ "d_v2_type", "" },
	{ "d_v2_host", "" },
	{ "d_v2_path", "" },
	{ "d_v2_tls", "" },
	{ "d_ss_password", "" },
	{ "d_ss_method", "" },
	{ "d_ss_protocol", "" },
	{ "d_ss_protoparam", "" },
	{ "d_ss_obfs", "" },
	{ "d_ss_obfsparam", "" },
	{ "d_keyword_n", "" },
	{ "d_keyword_y", "" },
	{ "d_update_link", "" },
	{ "ss_keyword", "过期时间/剩余流量" },
#endif

#if defined(APP_ADBYBY)
	/*Adbyby PlUS+*/
	{ "adbyby_enable", "0" },
	{ "adbyby_set", "0" },
	{ "adbyby_adb_update", "0" },
	{ "adbyby_update", "2" },
	{ "hosts_ad", "1" },
	{ "adbyby_update_hour", "03" },
	{ "adbyby_update_min", "30" },
	{ "adbyby_ip_x", "0" },
	{ "adbyby_rules_x", "0" },
	{ "adbybyip_staticnum_x", "0" },
	{ "adbybyrules_staticnum_x", "0" },
	{ "block_ios", "0" },
	{ "block_douyin", "0" },
	{ "anti_ad", "0" },
	{ "anti_ad_link", "https://anti-ad.net/anti-ad-for-dnsmasq.conf" },
	{ "anti_ad_count", "0" },
#endif

#if defined(Pdnsd)
	/* Pdnsd */
	{ "dns_enable", "0" },
	{ "dns_server", "168.95.1.1,101.101.101.101" },
	{ "dns_server_port", "5333" },
	{ "dns_server_bind", "0.0.0.0" },
#endif

#if defined(APP_ALIDDNS)
	/* Aliddns */
	{ "aliddns_enable", "0" },
	{ "aliddns_interval", "600" },
	{ "aliddns_ttl", "600" },
	{ "aliddns_ak", ""  },
	{ "aliddns_sk", "" },
	{ "aliddns_name", "" },
	{ "aliddns_name2", "" },
	{ "aliddns_name6", "" },
	{ "aliddns_domain", "" },
	{ "aliddns_domain2", "" },
	{ "aliddns_domain6", "" },
#endif
	
#if defined(APP_ADGUARDHOME)
	/* AdguargHome */
	{ "adg_enable", "0" },
	{ "adg_redirect", "0" },
#endif

#if defined(APP_CADDY)
	/*caddy*/
	{ "caddy_enable", "0" },
	{ "caddy_file", "0" },
	{ "caddy_wan", "0" },
	{ "caddy_storage", "-1" },
	{ "caddy_dir", "/tmp" },
	{ "caddyf_wan_port", "19998" },
	{ "caddyw_wan_port", "19999" },
	{ "caddy_wip6", "0" },
	{ "caddy_wname", "admin" },
	{ "caddy_wpassword", "admin" },
#endif

#if defined(APP_FRP)
	/*frp*/
	{ "frpc_enable", "0" },
	{ "frps_enable", "0" },
#endif

#if defined(APP_SMARTDNS)
	/*SmartDNS*/
	{ "sdns_enable", "0" },
	{ "sdns_name", "smartdns" },
	{ "sdns_port", "53" },
	{ "sdns_tcp_server", "1" },
	{ "sdns_ipv6_server", "1" },
	{ "sdns_redirect", "1" },
	{ "sdns_cache", "32768" },
	{ "sdns_cache_persist", "1" },
	{ "sdns_tcp_idle_time","120"},
	{ "sdns_rr_ttl", "300" },
	{ "sdns_rr_ttl_min", "60" },
	{ "sdns_rr_ttl_max", "3600" },
	{ "sdns_rr_ttl_reply_max", "60" },
	{ "sdns_max_reply_ip_num", "3" },

	{ "sdns_speed", "0" },
	{ "sdns_speed_mode", "ping,tcp:80,tcp:443" },
	{ "sdns_address", "0" },
	{ "sdns_ns", "0" },
	{ "sdns_ipset", "0" },
	{ "sdns_ipset_timeout", "1" },
	{ "sdns_as", "0" },
	{ "sdns_ip_change", "1" },
	{ "sdns_ip_change_time", "10" },
	{ "sdns_force_aaaa_soa", "1" },
	{ "sdns_force_qtype_soa", "28 65" },
	{ "sdns_prefetch_domain", "1" },
	{ "sdns_exp", "1" },
	{ "sdns_exp_ttl", "259200" },
	{ "sdns_exp_ttl_max", "3" },
	{ "sdns_exp_prefetch_time", "21600" },
	{ "sdns_dualstack_ip_allow_force_aaaa", "1" },

	{ "sdnse_enable", "0" },
	{ "sdnse_port", "7053" },
	{ "sdnse_tcp_server", "1" },
	{ "sdnse_name", "oversea" },
	{ "sdnse_speed", "1" },
	{ "sdnse_ipset", "0" },
	{ "sdnse_address", "1" },
	{ "sdnse_ns", "1" },
	{ "sdnse_as", "0" },
	{ "sdnse_ipv6_server", "1" },
	{ "sdnse_ipc", "1" },
	{ "sdnse_cache", "1" },

	{ "sdns_adblock", "0" },
	{ "sdns_adblock_url", "https://anti-ad.net/anti-ad-for-smartdns.conf" },
	{ "sdns_white", "0" },
	{ "sdns_black", "0" },
	{ "sdns_coredump", "0" },
	{ "sdns_staticnum_x", "0" },
#endif

#if defined(APP_WYY)
	/*UnblockNeteaseMusic*/
	{ "wyy_enable", "0" },
	{ "wyy_apptype", "cloud" },
	{ "wyy_cloudserver", "cdn-shanghai.service.project-openwrt.eu.org:30000:30001" },
	{ "wyy_musicapptype", "kuwo" },
	{ "wyy_coustom_server", "" },
	{ "wyy_coustom_music", "" },
	{ "wyy_flac", "0" },
	{ "wyy_staticnum_x", "0" },
#endif

#if defined(APP_ZEROTIER)
	/*Zerotier*/
	{ "zerotier_enable", "0" },
	{ "zerotier_id", "" },
	{ "zerotier_nat", "1" },
	{ "zerotier_secret", "" },
	{ "zero_staticnum_x", "0" },
#endif

#if defined(APP_DDNSTO)
	/*DDNSTO*/
	{ "ddnsto_enable", "0" },
	{ "ddnsto_id", "" },
#endif

#if defined(APP_ALDRIVER)
	/*阿里云盘*/
	{ "aliyundrive_enable", "0" },
	{ "ald_refresh_token", "" },
	{ "ald_auth_user", "" },
	{ "ald_auth_password", "" },
	{ "ald_read_buffer_size", "10485760" },
	{ "ald_cache_size", "1000" },
	{ "ald_cache_ttl", "600" },
	{ "ald_host", "0.0.0.0" },
	{ "ald_port", "8089" },
	{ "ald_root", "/" },
	{ "ald_domain_id", "0" },
	{ "ald_no_trash", "0" },
	{ "ald_read_only", "0" },
#endif
	/*autoreboot*/
	{ "reboot_schedule_enable", "0" },
	{ "reboot_schedule", "00000000000" },

#if defined(APP_KUROSHIO)
	/* padavan-tw：黑潮 DNS（設定檔 /etc/storage/kuroshio/kuroshio.uci；這些是後台表單的欄位，啟動時寫進設定檔） */
	{ "kuroshio_enable", "1" },
	{ "kuroshio_domain", "" },		/* 綁定網域（DDNS、憑證、加密 DNS、公開頁） */
	{ "kuroshio_cf_token", "" },		/* Cloudflare API Token（DDNS 與憑證共用） */
	/* 黑潮 3.6.0 起的 DNS 業者（DDNS 與憑證 DNS 驗證）：空白 = cloudflare；每家的 token 分開存，換業者不會蓋掉 */
	{ "kuroshio_dns_provider", "" },	/* cloudflare／duckdns／dynu／desec */
	{ "kuroshio_acme_provider", "" },	/* 憑證驗證用的業者；空白 = 跟 DDNS 同一家 */
	{ "kuroshio_duckdns_token", "" },
	{ "kuroshio_dynu_id", "" },		/* Dynu OAuth2 Client ID（不是密鑰） */
	{ "kuroshio_dynu_secret", "" },		/* Dynu OAuth2 Secret */
	{ "kuroshio_desec_token", "" },
	{ "kuroshio_acme_email", "" },
	{ "kuroshio_ddns", "0" },
	{ "kuroshio_dot", "0" },
	{ "kuroshio_doq", "0" },
	{ "kuroshio_doh", "0" },
	{ "kuroshio_doh_port", "8443" },	/* DoH 在路由器上的埠 */
	{ "kuroshio_doh_wan_port", "443" },	/* 外面連進來的埠（防火牆轉到 kuroshio_doh_port） */
	{ "kuroshio_wan", "0" },		/* 加密 DNS 開放外網（只有台灣 IP 能連，由黑潮 DNS 判斷） */
	{ "kuroshio_access", "taiwan" },	/* taiwan／open */
	{ "kuroshio_takeover", "" },		/* DNS 接管方式：空白 = dnsmasq 上游；hijack = 積極劫持（53 埠轉回路由器、DHCP／RA 只發路由器，IPv6 用 ULA） */
	{ "kuroshio_log", "warn" },
#endif

#if defined(APP_WIREGUARD)
	/*WIREGUARD*/
	{ "wireguard_enable", "0" },
	{ "wireguard_localip", "" },
	{ "wireguard_localkey", "" },
	{ "wireguard_peerip", "" },
	{ "wireguard_peerkey", "" },
	/* padavan-tw：WireGuard 伺服器（外出連回家）。金鑰在第一次啟用時由路由器產生 */
	{ "wgs_enable", "0" },
	{ "wgs_port", "51820" },
	{ "wgs_addr", "10.66.0.1" },		/* 伺服器在 VPN 網段的位址，網段固定 /24 */
	{ "wgs_host", "" },			/* 給裝置連線用的網域或 IP；空白＝DDNS 名稱或 WAN IP */
	{ "wgs_lan_nat", "1" },			/* 連到區網裝置時改用路由器位址，NAS／攝影機的「只允許區網」也能用 */
	{ "wgs_privkey", "" },
	{ "wgs_pubkey", "" },
	{ "wgs_num_x", "0" },
#endif

#if defined(APP_SQM)
	/*SQM QoS*/
	{ "sqm_enable", "0" },
	{ "sqm_flag"  , "3" },
	{ "sqm_active", "ra0" },
	{ "sqm_down_speed", "0" },
	{ "sqm_up_speed", "0" },
	{ "sqm_debug_log", "0" },
	{ "sqm_log_level", "5" },
	{ "sqm_qdisc", "fq_codel" },
	{ "sqm_script", "simple" },
#endif

	/* DHCP server parameters */
	{ "dhcp_start", DEF_LAN_DHCP_BEG },	/* First assignable DHCP address */
	{ "dhcp_end", DEF_LAN_DHCP_END },	/* Last assignable DHCP address */
	{ "dhcp_enable_x", "1" },
	{ "dhcp_lease", "86400" },
	{ "dhcp_gateway_x", "" },
	{ "dhcp_dns1_x", "" },
	{ "dhcp_dns2_x", "" },
	{ "dhcp_dns3_x", "" },
	{ "dhcp_dnsv6_x", "" },
	{ "dhcp_dnsv61_x", "" },
	{ "dhcp_wins_x", "" },
	{ "redirect_all_dns", "0" },		/* Redirect all clients DNS requests */
	{ "dhcp_filter_aaaa", "0" },
	{ "dhcp_all_servers", "1" },
	{ "dhcp_strict_order", "0" },
	{ "dhcp_stop_dns_rebind", "0" },
	{ "dhcp_proxy_dnssec", "0" },
	{ "dhcp_verbose", "0" },		/* 0 : quiet, 1: verbose DHCP, 2: verbose DHCPv6, 3: verbose all */
	{ "dhcp_static_x", "0" },
	{ "dhcp_static_arp", "0" },
	{ "dhcp_staticnum_x", "0" },

	/* NTP client parameters */
	{ "ntp_period", "24" },
	{ "ntp_server0", DEF_NTP_SERVER0 },
	{ "ntp_server1", DEF_NTP_SERVER1 },

	/* DDNS parameters */
	{ "ddns_enable_x", "0" },
	{ "ddns_server_x", "" },
	{ "ddns_username_x", "" },
	{ "ddns_passwd_x", "" },
	{ "ddns_hostname_x", "" },
	{ "ddns_hostname2_x", "" },
	{ "ddns_hostname3_x", "" },
	{ "ddns_wildcard_x", "0" },
	{ "ddns2_wildcard_x", "0" },
	{ "ddns_ipv6", "0" },
	{ "ddns_cst_svr", "" },
	{ "ddns_cst_url", "" },
	{ "ddns_period", "24" },
	{ "ddns_forced", "10" },
	{ "ddns_verbose", "1" },
	{ "ddns_source", "0" },
	{ "ddns_checkip", "0" },
	{ "ddns2_checkip", "0" },
	{ "ddns_ssl", "0" },
	{ "ddns2_server", "" },
	{ "ddns2_hname", "" },
	{ "ddns2_user", "" },
	{ "ddns2_pass", "" },
	{ "ddns2_ssl", "0" },
	{ "asusddns_tos_agreement", "0" },

	{ "modem_rule", "0" },
	{ "modem_prio", "1" },
	{ "modem_type", "0" },
	{ "modem_country", "" },
	{ "modem_isp", "" },
	{ "modem_apn", "" },
	{ "modem_dialnum", "" },
	{ "modem_user", "" },
	{ "modem_pass", "" },
	{ "modem_pin", "" },
	{ "modem_dnsa", "1" },
	{ "modem_node", "0" },
	{ "modem_nets", "0" },
	{ "modem_zcd", "0" },
	{ "modem_cmd", "" },
	{ "modem_mtu", "1500" },

	{ "force_igmp", "0" },
	{ "force_mld", "0" },
	{ "udpxy_enable_x", "0" },
	{ "udpxy_clients", "10" },
	{ "udpxy_renew_period", "120" },
#if defined(APP_XUPNPD)
	{ "xupnpd_enable_x", "0" },
	{ "xupnpd_udpxy", "0" },
#endif
	{ "rstats_enable", "1" },
	{ "rstats_stored", "1" },
	{ "stime_stored", "1" },

	{ "http_id", "TIDe855a6487043d70a" },
	{ "controlrate_unknown_unicast", "0" },
	{ "controlrate_unknown_multicast", "0" },
	{ "controlrate_multicast", "0" },
	{ "controlrate_broadcast", "10" },

	{ "di_poll_mode", "0" },
	{ "di_timeout", "2" },
	{ "di_time_done", "30" },
	{ "di_time_fail", "5" },
	{ "di_lost_delay", "1" },
	{ "di_lost_action", "0" },
	{ "di_recon_pause", "0" },
	{ "di_addr0", "1.1.1.1" },
	{ "di_addr1", "208.67.222.222" },
	{ "di_addr2", "101.101.101.101" },
	{ "di_addr3", "8.8.8.8" },
	{ "di_addr4", "8.8.4.4" },
	{ "di_addr5", "208.67.220.220" },
	{ "di_port0", "53" },
	{ "di_port1", "53" },
	{ "di_port2", "53" },
	{ "di_port3", "53" },
	{ "di_port4", "53" },
	{ "di_port5", "53" },
	{ "tw_wan_watch", "1" },			/* padavan-tw：連外中斷自動重新連線 WAN（tw_stats.c） */
	{ "tw_defaults_ver", "6" },			/* padavan-tw：出廠預設值的版本（新機器直接是最新；舊機器升級時由 tw_migrate.c 換掉舊預設值） */
	{ "tw_pause_until", "" },			/* padavan-tw：暫停上網的定時恢復「MAC=到期 Unix 秒」（tw_pause.c） */
	/* padavan-tw：斷線自動處理（tw_wanbk.c，docs/WAN-BACKUP.md） */
	{ "tw_bk_enable", "0" },
	{ "tw_bk_sw_wire", "1" },			/* 重新連線、重開網路孔 */
	{ "tw_bk_sw_phone", "0" },
	{ "tw_bk_sw_onu", "0" },
	{ "tw_bk_sw_boot", "0" },
	{ "tw_bk_phone_min", "1" },			/* 斷線幾分鐘後開始找手機 */
	{ "tw_bk_hold", "0" },				/* 恢復後：0＝立刻切回，正數＝至少用幾分鐘，-1＝自己按 */
	{ "tw_bk_onu_after", "5" },
	{ "tw_bk_onu_off", "30" },			/* 斷電幾秒 */
	{ "tw_bk_onu_wait", "10" },			/* 最多等開機幾分鐘 */
	{ "tw_bk_onu_max", "3" },
	{ "tw_wan_watch_sec", "30" },			/* padavan-tw：連外中斷幾秒後重新連線（30～600） */
	/* padavan-tw：自動超頻（rc 的 tw_oc.c，docs/AUTO-OC.md 第 6 節）。只由 rc 寫，不在 variables.c 註冊（表單與 POST 改不到） */
	{ "tw_cpu_mhz", "1000" },			/* padavan-tw：要用的 CPU 頻率（MHz）；1000 是基準也是下限 */
	{ "tw_oc_state", "" },			/* padavan-tw：空白＝沒校準過、cal＝校準中、done＝校準過 */
	{ "tw_oc_errmin", "" },			/* padavan-tw：校準時最低出錯的頻率（MHz） */
	{ "tw_oc_stablemax", "" },			/* padavan-tw：校準出的穩定極限（MHz） */
	{ "tw_oc_hist", "" },			/* padavan-tw：上次校準每一級的結果「1020:ok,1040:calc,1020:c-ok」 */
	{ "tw_oc_down", "" },			/* padavan-tw：自動降頻紀錄「時間:從:到:原因」以空白分隔，最多 8 筆 */
	{ "tw_oc_date", "" },			/* padavan-tw：上次校準結束的時間（Unix 秒） */
	{ "tw_oc_last", "" },			/* padavan-tw：上次校準的結果 ok／cancel／interrupted／error:原因 */

	{ "fw_pt_pppoe", "0" },

#if defined(BOARD_ROLE_REPEATER)
	{ "sw_mode", "3" },
#else
	{ "sw_mode", "1" },
#endif

	{ "telnetd", "0" },
	{ "sshd_enable", "1" },
	{ "wins_enable", "0" },
	{ "lltd_enable", "1" },
	{ "adsc_enable", "0" },
	{ "crond_enable", "1" },
	{ "crond_log", "0" },

#if defined(BOARD_N65U)
	{ "inic_disable", "0" },
#endif

	{ "wol_mac_last", "" },
	{ "gw_arp_ping", "0" },
	{ "ez_action_short", "0" },
#if defined(BOARD_K2P)
	{ "ez_action_long", "15" },		/* Reset */
#else
	{ "ez_action_long", "0" },
#endif
	{ "fn1_action_short", "0" },
	{ "fn1_action_long", "0" },
	{ "fn2_action_short", "0" },
	{ "fn2_action_long", "0" },
	{ "watchdog_cpu", "1" },
	{ "front_led_all", "1" },
	{ "front_led_wan", "2" },
	{ "front_led_lan", "2" },
	{ "front_led_wif", "1" },
	{ "front_led_usb", "1" },
	{ "front_led_pwr", "1" },

	{ "ether_igmp", "1" },
	{ "ether_uport", "0" },		/* WAN port in AP mode is static upstream by default */
	{ "ether_m2u", "2" },
	{ "ether_green", "1" },
	{ "ether_eee", "0" },
	{ "ether_jumbo", "1" },
#if (BOARD_NUM_ETH_LEDS > 1)
	{ "ether_led0", "3" },
#else
	{ "ether_led0", "7" },
#endif
	{ "ether_led1", "0" },

	{ "ether_link_wan",  "0" },
	{ "ether_flow_wan",  "0" },
	{ "ether_link_lan1", "0" },
	{ "ether_flow_lan1", "0" },
	{ "ether_link_lan2", "0" },
	{ "ether_flow_lan2", "0" },
	{ "ether_link_lan3", "0" },
	{ "ether_flow_lan3", "0" },
	{ "ether_link_lan4", "0" },
	{ "ether_flow_lan4", "0" },
#if BOARD_NUM_ETH_EPHY > 5
	{ "ether_link_lan5", "0" },
	{ "ether_flow_lan5", "0" },
#if BOARD_NUM_ETH_EPHY > 6
	{ "ether_link_lan6", "0" },
	{ "ether_flow_lan6", "0" },
	{ "ether_link_lan7", "0" },
	{ "ether_flow_lan7", "0" },
#endif
#endif
	{ "hw_nat_mode", "1" },	/* padavan-tw：有線與 Wi-Fi 都卸載（效能最佳）。Wi-Fi 下載卡住的根本原因（硬體 NAT 表 16K）已改成 4K 並鎖死（docs/WIFI-STABILITY.md） */
	{ "sw_nat_mode", "0" },
#if defined(USE_HW_NAT)
	/* padavan-tw：SQM（封包排序，tw-sqm）。預設取向：低延遲、小封包優先、盡量跑滿速（不是速度最大化）。
	 * 設計與每個值的意義：核心移植試編/SQM頁面選項說明.md。軟體只分類、硬體 QDMA 排序；平常不限速、不額外丟包 */
	{ "twq_mode", "2" },	/* 0 關閉、1 只排序、2 排序＋自動介入 */
	{ "twq_threaded", "1" },	/* 多線程收包：1 低延遲、0 最大速率 */
	{ "twq_wifi", "1" },	/* Wi-Fi 也排序（上傳、下載都進 QDMA；下載另在無線介面排序＋WMM） */
	{ "twq_classes", "4" },
	{ "twq_prio_rate", "30" },	/* Mbps */
	{ "twq_top_rate", "5" },	/* Mbps */
	{ "twq_bg_weight", "1" },
	{ "twq_small_len", "256" },	/* 位元組 */
	{ "twq_class_method", "avg" },
	{ "twq_udp_rt_len", "0" },
	{ "twq_trust_dscp", "0" },
	{ "twq_prio_ports", "" },
	{ "twq_prio_ips", "" },
	{ "twq_bulk_ports", "" },
	{ "twq_bulk_ips", "" },
	{ "twq_down_mode", "1" },
	{ "twq_up_mode", "0" },	/* 12/8 實測：限上傳時交換器叫正在上傳的電腦暫停，它自己的延遲變 309～621 ms，預設不介入 */
	{ "twq_cap_method", "B" },
	{ "twq_plan_down", "0" },
	{ "twq_plan_up", "0" },
	{ "twq_reflectors", "gw 1.1.1.1 8.8.8.8 101.101.101.101" },	/* 業者閘道（自動找）、Cloudflare、Google、TWNIC；不綁特定業者 */
	{ "twq_idle_interval", "5" },
	{ "twq_rtt_samples", "5" },
	{ "twq_base_window", "600" },
	{ "twq_rtt_high", "20" },
	{ "twq_rtt_low", "8" },
	{ "twq_load_pct", "70" },
	{ "twq_min_load", "20" },
	{ "twq_confirm_n", "6" },
	{ "twq_confirm_k", "4" },
	{ "twq_ctl_interval", "2" },
	{ "twq_settle_sec", "3" },
	{ "twq_step_down", "5" },
	{ "twq_step_up", "5" },
	{ "twq_up_hold", "3" },
	{ "twq_floor_pct", "75" },
	{ "twq_floor_min", "5" },
	{ "twq_min_hold", "10" },
	{ "twq_release_pct", "50" },
	{ "twq_release_sec", "15" },
	{ "twq_giveup_sec", "20" },
	{ "twq_lockout_min", "15" },
	{ "twq_max_per_hour", "6" },
	{ "twq_fail_rounds", "3" },
	{ "twq_fail_hold", "10" },
#endif
	/* padavan-tw：每天自動重選頻道（只在頻道設為自動、Wi-Fi 閒置時；預設凌晨 4 點） */
	{ "tw_acs_daily", "1" },
	/* padavan-tw：輕量漫遊中控（觀察模式：只記錄、不引導） */
	{ "tw_roam_enable", "1" },
	{ "tw_roam_weak", "-75" },	/* 弱訊號門檻（dBm） */
	{ "tw_acs_hour", "4" },
	{ "tw_acs_adj", "1" },	/* padavan-tw：5G 選頻後避開強的緊鄰頻道（I13）；2026-11-21 D3 實機驗證：運作中換頻道表 13 次都正常換回 */
#if defined(USE_SFE)
	{ "sfe_enable", "2" },		/* Software Offload Routing IPv4/IPv6 */
#endif
	{ "fw_syn_cook", "0" },		/* Prevent SYN Flood Attack */
	{ "fw_dns_notrack", "1" },	/* 路由器自己的 DNS 不進連線追蹤（raw 表 CT --notrack） */
	{ "fw_mac_drop", "0" },
	{ "nf_nat_type", "1" },
	{ "nf_nat_loop", "1" },
#if (BOARD_RAM_SIZE >= 256)
	{ "nf_max_conn", "65536" },	/* 黑潮 DNS 每秒 200 筆新網域時，往上游的 UDP 53 就有 1 萬多筆追蹤；32768 約每秒 300 筆會滿 */
#elif (BOARD_RAM_SIZE > 128)
	{ "nf_max_conn", "32768" },
#elif (BOARD_RAM_SIZE > 32)
	{ "nf_max_conn", "16384" },
#else
	{ "nf_max_conn", "8192" },
#endif
	{ "nf_alg_ftp0", "21" },
	{ "nf_alg_ftp1", "" },
	{ "nf_alg_pptp", "0" },
	{ "nf_alg_h323", "0" },
	{ "nf_alg_sip", "0" },

	{ "help_enable", "1" },

	{ "vpns_enable", "0" },
	{ "vpns_type", "0" },
	{ "vpns_cast", "0" },
	{ "vpns_auth", "0" },
	{ "vpns_mppe", "1" },
	{ "vpns_mtu", "1450" },
	{ "vpns_mru", "1450" },
	{ "vpns_vuse", "0" },
	{ "vpns_vnet", "10.8.0.0" },
	{ "vpns_actl", "0" },
	{ "vpns_cli0", "245" },
	{ "vpns_cli1", "254" },
	{ "vpns_num_x", "0" },

	{ "vpnc_enable", "0" },
	{ "vpnc_type", "0" },
	{ "vpnc_peer", "" },
	{ "vpnc_user", "" },
	{ "vpnc_pass", "" },
	{ "vpnc_auth", "0" },
	{ "vpnc_mppe", "0" },
	{ "vpnc_pppd", "" },
	{ "vpnc_rnet", "" },
	{ "vpnc_rmsk", "" },
	{ "vpnc_pdns", "0" },
	{ "vpnc_mtu", "1450" },
	{ "vpnc_mru", "1450" },
	{ "vpnc_sfw", "0" },
	{ "vpnc_dgw", "0" },

	{ "vpns_ov_mode", "1" },
	{ "vpns_ov_prot", "0" },
	{ "vpns_ov_port", "1194" },
	{ "vpns_ov_mdig", "1" },
	{ "vpns_ov_ciph", "15" },
	{ "vpns_ov_ncp_clist", DEF_OVPNS_CIPH_LIST },
	{ "vpns_ov_compress", "2" },
	{ "vpns_ov_atls", "0" },
	{ "vpns_ov_tcv2", "0" },
	{ "vpns_ov_rdgw", "0" },
	{ "vpnc_ov_mode", "1" },
	{ "vpnc_ov_cnat", "0" },
	{ "vpnc_ov_prot", "0" },
	{ "vpnc_ov_port", "1194" },
	{ "vpnc_ov_auth", "0" },
	{ "vpnc_ov_mdig", "1" },
	{ "vpnc_ov_ciph", "15" },
	{ "vpnc_ov_ncp_clist", DEF_OVPNC_CIPH_LIST },
	{ "vpnc_ov_compress", "2" },
	{ "vpnc_ov_atls", "0" },

#if defined(APP_XTU)
	/* xTun */
	{ "xTun_iface", "tun0" },
	{ "xTun_cidr", "10.0.1.2/24" },
	{ "xTun_server", "server.me" },
	{ "xTun_port", "1082" },
	{ "xTun_tcp", "0" },
	{ "xTun_key", "password" },

	{ "xTun_dns", "1.1.1.1" },
	{ "xTun_black_list", "/etc/storage/xTun_black_list" },
#endif

	{ 0, 0 }
};

struct nvram_pair tables_defaults[] = {

	{ "vts_port_x", "" },
	{ "vts_ipaddr_x", "" },
	{ "vts_lport_x", "" },
	{ "vts_proto_x", "" },
	{ "vts_protono_x", "" },
	{ "vts_srcip_x", "" },
	{ "vts_desc_x", "" },

	{ "filter_lw_srcip_x", "" },
	{ "filter_lw_srcport_x", "" },
	{ "filter_lw_dstip_x", "" },
	{ "filter_lw_dstport_x", "" },
	{ "filter_lw_proto_x", "" },
	{ "filter_lw_protono_x", "" },

	{ "macfilter_list_x", "" },
	{ "macfilter_date_x", "" },
	{ "macfilter_time_x", "" },

	{ "url_keyword_x", "" },

	{ "acc_username", "" },
	{ "acc_password", "" },

	{ "sr_ipaddr_x", "" },
	{ "sr_netmask_x", "" },
	{ "sr_gateway_x", "" },
	{ "sr_matric_x", "" },
	{ "sr_if_x", "" },
#if defined(APP_SHADOWSOCKS)
	{ "ssp_type_x", "" },
	{ "ssp_name_x", "" },
	{ "ssp_server_x", "" },
	{ "ssp_prot_x", "" },
	{ "switch_enable_x", "1" },
	{ "ss_key_x", "" },
	{ "s5_username_x", "" },
	{ "s5_password_x", "" },
	{ "ss_method_x", "" },
	{ "ss_protocol_x", "" },
	{ "ss_proto_param_x", "" },
	{ "ss_obfs_x", "" },
	{ "ss_obfs_param_x", "" },
	//{ "ssp_local_port_x", "" },
	{ "v2_aid_x", "" },
	{ "v2_vid_x", "" },
	{ "v2_security_x", "" },
	{ "v2_net_x", "" },
	{ "v2_type_tcp_x", "none" },
	{ "v2_type_mkcp_x", "none" },
	{ "v2_mkcp_mtu_x", "1350" },
	{ "v2_mkcp_tti_x", "50" },
	{ "v2_mkcp_uplink_x", "50" },
	{ "v2_mkcp_downlink_x", "20" },
	{ "v2_mkcp_readbu_x", "2" },
	{ "v2_mkcp_writebu_x", "2" },
	{ "v2_mkcp_congestion_x", "0" },
	{ "v2_webs_host_x", "" },
	{ "v2_webs_path_x", "" },
	{ "v2_http2_host_x", "" },
	{ "v2_http2_path_x", "" },
	{ "v2_tls_x", "0" },
#endif

#if defined(APP_SMARTDNS)
	{ "sdnss_enable_x", "" },
	{ "sdnss_name_x", "" },
	{ "sdnss_ip_x", "" },
	{ "sdnss_port_x", "" },
	{ "sdnss_type_x", "" },
	{ "sdnss_ipc_x", "" },
	{ "sdnss_named_x", "" },
	{ "sdnss_ipset_x", "" },
	{ "sdnss_non_x", "" },
#endif

	{ "dhcp_staticmac_x", "" },
	{ "dhcp_staticip_x", "" },
	{ "dhcp_staticname_x", "" },

	{"pppoemwan_mac_x", "" },
	{"pppoemwan_ip_x", "" },
	{"pppoemwan_name_x", "" },
	{"pppoemwan_interface_x", "" },

	{"adbybyip_mac_x", "" },
	{"adbybyip_ip_x", "" },
	{"adbybyip_name_x", "" },
	{"adbybyip_ip_road_x", "" },

	{"adbybyrules_x", "" },
	{"adbybyrules_road_x", "" },

	{ "vpns_user_x", "" },
	{ "vpns_pass_x", "" },
	{ "vpns_addr_x", "" },
	{ "vpns_rnet_x", "" },
	{ "vpns_rmsk_x", "" },

	{ "wl_maclist_x", "" },
	{ "wl_macdesc_x", "" },

	{ "rt_maclist_x", "" },
	{ "rt_macdesc_x", "" },

	{ "wl_wdslist_x", "" },
	{ "rt_wdslist_x", "" },

	{ 0, 0 }
};
