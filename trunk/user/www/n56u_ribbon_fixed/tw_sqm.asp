<!DOCTYPE html>
<html>
<head>
<title><#Web_Title#> - 封包排序（SQM）</title>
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
/* padavan-tw：封包排序（SQM）。設計：核心移植試編/SQM頁面選項說明.md；腳本 /usr/bin/tw-sqm、tw-sqm-auto */
<% login_state_hook(); %>
var NV = {
	twq_mode: "<% nvram_get_x("", "twq_mode"); %>",
	twq_threaded: "<% nvram_get_x("", "twq_threaded"); %>",
	twq_wifi: "<% nvram_get_x("", "twq_wifi"); %>",
	twq_classes: "<% nvram_get_x("", "twq_classes"); %>",
	twq_prio_rate: "<% nvram_get_x("", "twq_prio_rate"); %>",
	twq_top_rate: "<% nvram_get_x("", "twq_top_rate"); %>",
	twq_bg_weight: "<% nvram_get_x("", "twq_bg_weight"); %>",
	twq_small_len: "<% nvram_get_x("", "twq_small_len"); %>",
	twq_class_method: "<% nvram_get_x("", "twq_class_method"); %>",
	twq_udp_rt_len: "<% nvram_get_x("", "twq_udp_rt_len"); %>",
	twq_trust_dscp: "<% nvram_get_x("", "twq_trust_dscp"); %>",
	twq_prio_ports: "<% nvram_get_x("", "twq_prio_ports"); %>",
	twq_prio_ips: "<% nvram_get_x("", "twq_prio_ips"); %>",
	twq_bulk_ports: "<% nvram_get_x("", "twq_bulk_ports"); %>",
	twq_bulk_ips: "<% nvram_get_x("", "twq_bulk_ips"); %>",
	twq_down_mode: "<% nvram_get_x("", "twq_down_mode"); %>",
	twq_up_mode: "<% nvram_get_x("", "twq_up_mode"); %>",
	twq_cap_method: "<% nvram_get_x("", "twq_cap_method"); %>",
	twq_plan_down: "<% nvram_get_x("", "twq_plan_down"); %>",
	twq_plan_up: "<% nvram_get_x("", "twq_plan_up"); %>",
	twq_reflectors: "<% nvram_get_x("", "twq_reflectors"); %>",
	twq_idle_interval: "<% nvram_get_x("", "twq_idle_interval"); %>",
	twq_rtt_samples: "<% nvram_get_x("", "twq_rtt_samples"); %>",
	twq_base_window: "<% nvram_get_x("", "twq_base_window"); %>",
	twq_rtt_high: "<% nvram_get_x("", "twq_rtt_high"); %>",
	twq_rtt_low: "<% nvram_get_x("", "twq_rtt_low"); %>",
	twq_load_pct: "<% nvram_get_x("", "twq_load_pct"); %>",
	twq_min_load: "<% nvram_get_x("", "twq_min_load"); %>",
	twq_confirm_n: "<% nvram_get_x("", "twq_confirm_n"); %>",
	twq_confirm_k: "<% nvram_get_x("", "twq_confirm_k"); %>",
	twq_ctl_interval: "<% nvram_get_x("", "twq_ctl_interval"); %>",
	twq_settle_sec: "<% nvram_get_x("", "twq_settle_sec"); %>",
	twq_step_down: "<% nvram_get_x("", "twq_step_down"); %>",
	twq_step_up: "<% nvram_get_x("", "twq_step_up"); %>",
	twq_up_hold: "<% nvram_get_x("", "twq_up_hold"); %>",
	twq_floor_pct: "<% nvram_get_x("", "twq_floor_pct"); %>",
	twq_floor_min: "<% nvram_get_x("", "twq_floor_min"); %>",
	twq_min_hold: "<% nvram_get_x("", "twq_min_hold"); %>",
	twq_release_pct: "<% nvram_get_x("", "twq_release_pct"); %>",
	twq_release_sec: "<% nvram_get_x("", "twq_release_sec"); %>",
	twq_giveup_sec: "<% nvram_get_x("", "twq_giveup_sec"); %>",
	twq_lockout_min: "<% nvram_get_x("", "twq_lockout_min"); %>",
	twq_max_per_hour: "<% nvram_get_x("", "twq_max_per_hour"); %>",
	twq_fail_rounds: "<% nvram_get_x("", "twq_fail_rounds"); %>",
	twq_fail_hold: "<% nvram_get_x("", "twq_fail_hold"); %>",
	hw_nat_mode: "<% nvram_get_x("", "hw_nat_mode"); %>",
	sw_mode: "<% nvram_get_x("", "sw_mode"); %>"
};
</script>
<script type="text/javascript" src="/tw_p_sqm.js"></script>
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
	<input type="hidden" name="current_page" value="tw_sqm.asp">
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
