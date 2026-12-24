<!DOCTYPE html>
<html>
<head>
<title><#Web_Title#> - 怎麼上網</title>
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
/* padavan-tw：怎麼上網：網路線或 Wi-Fi（docs/TRAVEL-MODE.md） */
<% login_state_hook(); %>
var NV = {
	sw_mode: "<% nvram_get_x("", "sw_mode"); %>",
	wan_proto: "<% nvram_get_x("", "wan_proto"); %>",
	wire_proto: "<% nvram_get_x("", "tw_wire_proto"); %>",
	modem_rule: "<% nvram_get_x("", "modem_rule"); %>",
	modem_type: "<% nvram_get_x("", "modem_type"); %>",
	rt_mode: "<% nvram_get_x("", "rt_mode_x"); %>",
	wl_mode: "<% nvram_get_x("", "wl_mode_x"); %>",
	rt_wisp: "<% nvram_get_x("", "rt_sta_wisp"); %>",
	wl_wisp: "<% nvram_get_x("", "wl_sta_wisp"); %>",
	rt_radio: "<% nvram_get_x("", "rt_radio_x"); %>",
	wl_radio: "<% nvram_get_x("", "wl_radio_x"); %>",
	rt_ssid: "", rt_psk: "",
	rt_sta: decodeURIComponent("<% nvram_char_to_ascii("", "rt_sta_ssid"); %>"),
	wl_sta: decodeURIComponent("<% nvram_char_to_ascii("", "wl_sta_ssid"); %>")
};
</script>
<script type="text/javascript" src="/tw_p_uplink.js"></script>
<script type="text/javascript" src="/tw_p_wifiwan.js"></script>
<script type="text/javascript" src="/tw_p_backup.js"></script>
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
	<input type="hidden" name="current_page" value="tw_wifiwan.asp">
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
