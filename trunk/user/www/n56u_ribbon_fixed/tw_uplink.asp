<!DOCTYPE html>
<html>
<head>
<title><#Web_Title#> - 接回主路由器</title>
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
<script type="text/javascript" src="/tw_ui.js"></script>
<script>
/* padavan-tw：接回主路由器（docs/MULTI-AP.md） */
<% login_state_hook(); %>
var NV = {
	sw_mode: "<% nvram_get_x("", "sw_mode"); %>",
	uplink: "<% nvram_get_x("", "tw_uplink"); %>",
	wl_mode: "<% nvram_get_x("", "wl_mode_x"); %>",
	rt_mode: "<% nvram_get_x("", "rt_mode_x"); %>",
	lan_ip: "<% nvram_get_x("", "lan_ipaddr"); %>",
	rt_radio: "<% nvram_get_x("", "rt_radio_x"); %>",
	wl_radio: "<% nvram_get_x("", "wl_radio_x"); %>",
	name: "<% nvram_get_x("", "computer_name"); %>",
	ap_name: decodeURIComponent("<% nvram_char_to_ascii("", "tw_ap_name"); %>"),
	rt_ssid: decodeURIComponent("<% nvram_char_to_ascii("", "rt_ssid"); %>"),
	rt_psk: decodeURIComponent("<% nvram_char_to_ascii("", "rt_wpa_psk"); %>"),
	rt_sta: decodeURIComponent("<% nvram_char_to_ascii("", "rt_sta_ssid"); %>"),
	wl_sta: decodeURIComponent("<% nvram_char_to_ascii("", "wl_sta_ssid"); %>")
};
</script>
<script type="text/javascript" src="/tw_p_uplink.js"></script>
</head>

<body onload="TW.start('ap', page_init);" onunLoad="return unload_body();">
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
	<input type="hidden" name="current_page" value="tw_uplink.asp">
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
