<!DOCTYPE html>
<html>
<head>
<title><#Web_Title#> - 網際網路</title>
<meta http-equiv="Content-Type" content="text/html; charset=utf-8">
<meta http-equiv="Pragma" content="no-cache">
<meta http-equiv="Expires" content="-1">

<link rel="shortcut icon" href="images/favicon.ico">
<link rel="icon" href="images/favicon.png">
<link rel="stylesheet" type="text/css" href="/bootstrap/css/bootstrap.min.css">
<link rel="stylesheet" type="text/css" href="/bootstrap/css/main.css">

<script type="text/javascript" src="/jquery.js"></script>
<script type="text/javascript" src="/bootstrap/js/bootstrap.min.js"></script>
<script type="text/javascript" src="/state.js"></script>
<script type="text/javascript" src="/general.js"></script>
<script type="text/javascript" src="/popup.js"></script>
<script type="text/javascript" src="/qrcode.js"></script>
<script type="text/javascript" src="/tw_ui.js"></script>
<script>
/* padavan-tw：網際網路：連線方式對不對？（docs/HANDOFF-UI.md 5.5） */
<% login_state_hook(); %>
var NV = {
	wan_proto: "<% nvram_get_x("", "wan_proto"); %>",
	pppoe_user: "<% nvram_get_x("", "wan_pppoe_username"); %>",
	pppoe_mtu: "<% nvram_get_x("", "wan_pppoe_mtu"); %>",
	pppoe_mru: "<% nvram_get_x("", "wan_pppoe_mru"); %>",
	wan_mtu: "<% nvram_get_x("", "wan_mtu"); %>",
	wan_ip: "<% nvram_get_x("", "wan_ipaddr"); %>",
	wan_mask: "<% nvram_get_x("", "wan_netmask"); %>",
	wan_gw: "<% nvram_get_x("", "wan_gateway"); %>",
	dns_auto: "<% nvram_get_x("", "wan_dnsenable_x"); %>",
	dns1: "<% nvram_get_x("", "wan_dns1_x"); %>",
	dns2: "<% nvram_get_x("", "wan_dns2_x"); %>",
	ipv6: "<% nvram_get_x("", "ip6_service"); %>",
	ip6_lan_auto: "<% nvram_get_x("", "ip6_lan_auto"); %>",
	nat66_auto: "<% nvram_get_x("", "ip6_nat66_auto"); %>",
	nat66_state: "<% nvram_get_x("", "ip6_nat66_state"); %>",
	kuro_on: "<% nvram_get_x("", "kuroshio_enable"); %>",
	kuro_domain: "<% nvram_get_x("", "kuroshio_domain"); %>",
	kuro_ddns: "<% nvram_get_x("", "kuroshio_ddns"); %>",
	kuro_dot: "<% nvram_get_x("", "kuroshio_dot"); %>",
	kuro_doh: "<% nvram_get_x("", "kuroshio_doh"); %>",
	kuro_doq: "<% nvram_get_x("", "kuroshio_doq"); %>",
	kuro_wan: "<% nvram_get_x("", "kuroshio_wan"); %>",
	sw_mode: "<% nvram_get_x("", "sw_mode"); %>",
	/* MOD／IPTV（中華電信 MOD 機上盒孔、VLAN、群播） */
	stb: "<% nvram_get_x("", "wan_stb_x"); %>",
	stb_iso: "<% nvram_get_x("", "wan_stb_iso"); %>",
	vlan_on: "<% nvram_get_x("", "vlan_filter"); %>",
	vlan_cpu: "<% nvram_get_x("", "vlan_vid_cpu"); %>",
	vlan_lan1: "<% nvram_get_x("", "vlan_vid_lan1"); %>",
	vlan_lan2: "<% nvram_get_x("", "vlan_vid_lan2"); %>",
	vlan_lan3: "<% nvram_get_x("", "vlan_vid_lan3"); %>",
	vlan_lan4: "<% nvram_get_x("", "vlan_vid_lan4"); %>",
	mr_on: "<% nvram_get_x("", "mr_enable_x"); %>",
	udpxy: "<% nvram_get_x("", "udpxy_enable_x"); %>",
	mod_auto: "<% nvram_get_x("", "tw_mod_auto"); %>",
	mod_auto_last: "<% nvram_get_x("", "tw_mod_auto_last"); %>",
	mod_soft: "<% nvram_get_x("", "tw_mod_soft"); %>",
	mod_mac: "<% nvram_get_x("", "tw_mod_mac"); %>",
	wan_mac: "<% nvram_get_x("", "wan_hwaddr"); %>",
	rt_radio: "<% nvram_get_x("", "rt_radio_x"); %>",
	wl_radio: "<% nvram_get_x("", "wl_radio_x"); %>",
	rt_mode: "<% nvram_get_x("", "rt_mode_x"); %>",
	wl_mode: "<% nvram_get_x("", "wl_mode_x"); %>",
	rt_wisp: "<% nvram_get_x("", "rt_sta_wisp"); %>",
	wl_wisp: "<% nvram_get_x("", "wl_sta_wisp"); %>",
	rt_sta: decodeURIComponent("<% nvram_char_to_ascii("", "rt_sta_ssid"); %>"),
	wl_sta: decodeURIComponent("<% nvram_char_to_ascii("", "wl_sta_ssid"); %>"),
	modem_rule: "<% nvram_get_x("", "modem_rule"); %>",
	modem_type: "<% nvram_get_x("", "modem_type"); %>",
	modem_prio: "<% nvram_get_x("", "modem_prio"); %>",
	wire_proto: "<% nvram_get_x("", "tw_wire_proto"); %>",
	wan_mac_x: "<% nvram_get_x("", "wan_hwaddr_x"); %>",
	lan_ip: "<% nvram_get_x("", "lan_ipaddr"); %>"
};
</script>
<script type="text/javascript" src="/tw_p_uplink.js"></script>
<script type="text/javascript" src="/tw_p_wifiwan.js"></script>
<script type="text/javascript" src="/tw_p_backup.js"></script>
<script type="text/javascript" src="/tw_p_internet.js"></script>
</head>

<body onload="TW.start('internet', page_init);" onunLoad="return unload_body();">
<div class="wrapper">
	<div class="container-fluid" style="padding-right: 0px">
		<div class="row-fluid">
			<div class="span3"><center><div id="logo"></div></center></div>
			<div class="span9"><div id="TopBanner"></div></div>
		</div>
	</div>
	<div id="Loading" class="popup_bg"></div>
	<iframe name="hidden_frame" id="hidden_frame" src="" width="0" height="0" frameborder="0"></iframe>
	<form method="post" name="form" id="ruleForm" action="/start_apply.htm" target="hidden_frame" onsubmit="return false;">
	<input type="hidden" name="current_page" value="tw_internet.asp">
	<div class="container-fluid">
		<div class="row-fluid">
			<div class="span3">
				<div class="well sidebar-nav side_nav" style="padding: 0px;">
					<ul id="mainMenu" class="clearfix"></ul>
					<ul class="clearfix"><li><div id="subMenu" class="accordion"></div></li></ul>
				</div>
			</div>
			<div class="span9">
				<div id="tabMenu"></div>
				<div id="tw-page" class="tw-page"></div>
			</div>
		</div>
	</div>
	</form>
	<div id="footer"></div>
</div>
</body>
</html>
