/* padavan-tw：切換 AP 角色失敗時要還原的設定（httpd 的 tw_api_ap.c 存、rc 的 tw_aplink.c 還原） */
#ifndef _TW_AP_H_
#define _TW_AP_H_

#define TW_AP_TRY_BAND(p) \
	p "_mode_x", p "_ssid", p "_auth_mode", p "_wpa_mode", p "_crypto", p "_wpa_psk", \
	p "_sta_ssid", p "_sta_bssid", p "_sta_auth_mode", p "_sta_wpa_mode", p "_sta_crypto", \
	p "_sta_wpa_psk", p "_sta_auto", p "_sta_wisp"

#define TW_AP_TRY_KEYS	"sw_mode", "tw_uplink", TW_AP_TRY_BAND("rt"), TW_AP_TRY_BAND("wl")

#endif
