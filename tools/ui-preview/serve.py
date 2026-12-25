#!/usr/bin/env python3
"""padavan-tw 後台預覽工具

在電腦上模擬路由器的 httpd：把 .asp / .js 裡的 <% ... %> 換成範例資料、
把 <#key#> 換成 TW.dict 的字串，並套用 www/Makefile 安裝時注入的 viewport 與 tw.css。
不需要路由器，也不會送出任何設定。

用法：
    python3 tools/ui-preview/serve.py [--port 8088] [--lang TW]
然後用瀏覽器開 http://127.0.0.1:8088/
"""
import argparse
import http.server
import json
import os
import re
import socketserver
import time
import urllib.parse

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
WWW = os.path.join(ROOT, 'trunk', 'user', 'www')
WEBUI = os.path.join(WWW, 'n56u_ribbon_fixed')
WEB_EX = os.path.join(ROOT, 'trunk', 'user', 'httpd', 'src', 'web_ex.c')

# 與 www/Makefile 的注入內容保持一致
INJECT_AFTER = '<link rel="stylesheet" type="text/css" href="/bootstrap/css/main.css">'
INJECT = ('\n<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">'
          '\n<link rel="stylesheet" type="text/css" href="/bootstrap/css/tw.css">')

# 範例 nvram（Newifi D3、中華電信 PPPoE）
NVRAM = {
    'tw_pause_until': '5CE50C000077=%d' % (int(time.time()) + 5400),  # 小明的 Switch 暫停到 1.5 小時後
    'tw_zram': '2', 'tw_zram_st': '0',
    'tw_mod_auto': '1', 'tw_mod_soft': '2', 'tw_mod_mac': '58c41e000001', 'wan_stb_x': '0',  # MOD 機上盒：自動轉送中
    'sw_mode': '1', 'wan_route_x': 'IP_Routed', 'wan_proto': 'pppoe', 'lan_proto_x': '0',
    'log_float_ui': '0', 'preferred_lang': 'TW', 'rt_radio_x': '1', 'wl_radio_x': '1',
    'rt_guest_enable': '0', 'wl_guest_enable': '0', 'nvram_manual': '0', 'link_internet': '1',
    'lan_ipaddr': '192.168.2.1', 'lan_netmask': '255.255.255.0', 'productid': 'NEWIFI3',
    'firmver_sub': '5.10.276-100_8cd049b', 'computer_name': 'NEWIFI3', 'time_zone': 'CCT-8',
    'ntp_server0': 'time.stdtime.gov.tw', 'ntp_server1': 'tock.stdtime.gov.tw',
    'wl_ssid': 'padavan-tw_5G', 'rt_ssid': 'padavan-tw', 'wl_channel': '149', 'rt_channel': '6', 'wl_country_code': 'TW', 'rt_country_code': 'TW', 'wl_TxPower': '100', 'rt_TxPower': '100', 'tw_acs_daily': '1', 'kuroshio_enable': '1', 'kuroshio_domain': 'home.example.net', 'kuroshio_cf_token': 'x', 'kuroshio_dns_provider': '', 'kuroshio_takeover': '', 'kuroshio_ula': '', 'ip6_service': 'native', 'redirect_all_dns': '0', 'kuroshio_acme_provider': '', 'kuroshio_duckdns_token': '', 'kuroshio_dynu_id': '', 'kuroshio_dynu_secret': '', 'kuroshio_desec_token': '', 'ddns_hostname_x': 'home.example.net', 'ddns_hostname2_x': '', 'ddns_hostname3_x': '', 'ddns2_hname': '', 'kuroshio_ddns': '1', 'kuroshio_dot': '1', 'kuroshio_doq': '0', 'kuroshio_doh': '1', 'kuroshio_doh_port': '8443', 'kuroshio_doh_wan_port': '443', 'kuroshio_wan': '1', 'kuroshio_access': 'taiwan', 'kuroshio_log': 'warn', 'tw_roam_enable': '1', 'tw_roam_weak': '-75', 'wgs_enable': '1', 'wgs_port': '51820', 'wgs_addr': '10.66.0.1', 'wgs_host': '', 'wgs_lan_nat': '1', 'wgs_pubkey': 'xTIBA5rboUvnH4htodjb6e697QjLERt1NAB4mZqp8Dg=', 'wgs_num_x': '2', 'ddns_enable_x': '0', 'wan0_ipaddr': '1.163.20.30', 'lan_ipaddr': '192.168.2.1', 'lan_netmask': '255.255.255.0', 'tw_acs_hour': '4', 'rt_HT_BW': '0',
    'wan_pppoe_username': '87654321@hinet.net', 'sqm_enable': '0', 'hw_nat_mode': '1', 'twq_mode': '2', 'twq_threaded': '1', 'twq_wifi': '1',
    'rt_wpa_psk': 'family-2024', 'wl_wpa_psk': 'family-2024', 'rt_auth_mode': 'psk', 'wl_auth_mode': 'psk', 'rt_wpa_mode': '2', 'wl_wpa_mode': '2',
    'rt_guest_ssid': 'padavan-tw_Guest', 'wl_guest_ssid': 'padavan-tw_Guest_5G', 'rt_guest_wpa_psk': 'welcome123', 'rt_guest_auth_mode': 'psk', 'rt_guest_lan_isolate': '1',
    'rt_guest_time_x': '00002359', 'rt_guest_date_x': '1111111', 'macfilter_enable_x': '2', 'macfilter_num_x': '1',
    'wl_HT_BW': '2', 'tw_acs_hour': '4', 'ipv6_service': 'dhcp6', 'wan_dnsenable_x': '1', 'upnp_enable_x': '1', 'wan_mtu': '1500', 'wan_pppoe_mtu': '1492',
    'wan_pppoe_passwd': 'secret', 'wan_ipaddr': '', 'wan_netmask': '', 'wan_gateway': '', 'wan_dns1_x': '', 'wan_dns2_x': '', 'wan_hostname': '',
    'kuroshio_filter': '1', 'kuroshio_cdn': '1', 'reboot_schedule_enable': '1', 'reboot_schedule': '00000010500', 'front_led_all': '1',
    'http_username': 'admin', 'dhcp_static_arp': '0', 'dhcp_static_x': '1', 'dhcp_staticnum_x': '3', 'dmz_ip': '', 'vts_enable_x': '1', 'vts_num_x': '2', 'dhcp_start': '192.168.2.100', 'dhcp_end': '192.168.2.244',
}

FUNC_VALUES = {
    # firmware_caps_hook
    'support_ipv6': 1, 'support_ipv6_ppe': 1, 'support_ipv4_ppe': 1, 'support_http_ssl': 0,
    'support_usb': 1, 'support_num_usb': 1, 'support_storage': 1, 'support_num_ephy': 5,
    'support_switch_type': 0, 'support_2g_radio': 1, 'support_5g_radio': 1, 'support_5g_11ac': 1,
    'support_5g_wid': 7612, 'support_2g_wid': 7603, 'support_5g_stream_tx': 2, 'support_5g_stream_rx': 2,
    'support_2g_stream_tx': 2, 'support_2g_stream_rx': 2, 'support_sfe': 1, 'support_5g_txbf': 1,
    'support_max_conn': 16384, 'support_min_vlan': 3,
    'found_app_smbd': 1, 'found_app_nmbd': 1, 'found_app_ftpd': 1, 'found_app_sshd': 1,
    'found_app_ttyd': 1, 'found_app_iperf3': 1, 'found_app_sqm': 1, 'found_app_wireguard': 1,
    'found_app_xupnpd': 1, 'found_app_vpnsvr': 1, 'found_app_vpncli': 1, 'found_app_smartdns': 0,
    'found_app_kuroshio': 1,
    'found_app_ovpn': 1, 'found_app_l2tp': 1,
    # login_state_hook
    'login_safe': 1, 'login_ip_str': "'192.168.2.12'", 'login_mac_str': "'3C:22:FB:00:00:12'",
    # wanlink
    'wanlink_status': 0, 'wanlink_etherlink': "'1000 Full'", 'wanlink_uptime': 2002800,
    'wanlink_type': "'PPPoE'", 'wanlink_ip4_wan': "'114.32.10.20'", 'wanlink_gw4_wan': "'168.95.98.254'",
    'wanlink_dns': "'168.95.192.1<br/>168.95.1.1<br/>2001:b000:168::2'", 'wanlink_mac': "'20:76:93:00:00:01'",
    'wanlink_bytes_rx': 103300000000, 'wanlink_bytes_tx': 9100000000, 'nf_conntrack_count': 3412,
    'board_boot_time': 23, 'board_flash_time': 1, 'get_usb_ports_num': 1,
}


# 線上裝置（get_static_client：IP、MAC、名稱、類型）與 Wi-Fi 訊號（wl_auth_list）
STATIC_CLIENTS = [
    ('192.168.2.31', '7C:1E:52:00:00:A4', 'LivingRoom-TV.lan', '6'),
    ('192.168.2.105', 'A4:83:E7:00:00:21', 'Ming-iPhone.lan', '6'),
    ('192.168.2.112', '3C:06:30:00:00:35', 'Mom-iPad.lan', '6'),
    ('192.168.2.10', '3C:22:FB:00:00:10', 'DESKTOP-STUDY.lan', '1'),
    ('192.168.2.44', '00:1A:2B:00:00:44', 'roborock-vacuum.lan', '6'),
    ('192.168.2.52', 'F8:46:1C:00:00:52', 'PS5.lan', '6'),
    ('192.168.2.20', '00:11:32:00:00:20', 'DiskStation.lan', '4'),
]
SCAN_2G = [('CHT-Wi-Fi-8F21', 'C0:00:00:00:00:01', '6', '92'), ('TP-Link_5A10', 'C0:00:00:00:00:02', '6', '81'), ('ASUS_2G', 'C0:00:00:00:00:03', '1', '66'),
           ('Xiaomi_3F', 'C0:00:00:00:00:04', '6', '60'), ('MOD-2.4G', 'C0:00:00:00:00:05', '11', '44'), ('FET-家', 'C0:00:00:00:00:06', '6', '40'),
           ('D-Link', 'C0:00:00:00:00:07', '3', '35'), ('HP-Print-B2', 'C0:00:00:00:00:08', '6', '30'), ('TOTOLINK', 'C0:00:00:00:00:09', '11', '22')]
SCAN_2G += [('(hidden)', 'C0:00:00:00:00:%02X' % (0x10 + i), '6', '28') for i in range(6)] + [('王小明家的無線網路', 'C0:00:00:00:00:20', '1', '21')]
SCAN_5G = [('CHT-Wi-Fi-8F21_5G', 'C0:00:00:00:01:01', '36', '55'), ('ASUS_5G', 'C0:00:00:00:01:02', '157', '41'), ('Xiaomi_3F_5G', 'C0:00:00:00:01:03', '44', '30')]
WL_RSSI = {
    '7C:1E:52:00:00:A4': -78, 'A4:83:E7:00:00:21': -52, '3C:06:30:00:00:35': -61, '00:1A:2B:00:00:44': -70,
}
# tw_wl_detail：[頻段, 訊號, 下行 Mbps, 上行 Mbps, 已連線秒數, IoT]（掃地機器人在 IoT 網路）
WL_DETAIL = {
    '7C:1E:52:00:00:A4': [2, -78, 39, 24, 51830, 0], 'A4:83:E7:00:00:21': [5, -52, 866, 780, 7420, 0],
    '3C:06:30:00:00:35': [5, -61, 433, 351, 1290, 0], '00:1A:2B:00:00:44': [2, -70, 65, 58, 259200, 1],
}


def rstats_js():
    """rstats 的 24 小時流量（speed_history），每 60 秒一筆、單位每秒位元組（同 rstats.c），晚上比較高；先 ESW_P0 再 WAN（同 tw_rstats.asp）"""
    import math
    n = 1440
    rx, tx = [], []
    now = time.time()
    for i in range(n):
        hour = ((now - (n - 1 - i) * 60) / 3600 + 8) % 24
        evening = math.exp(-((hour - 21.5) / 2.2) ** 2)
        night = 0.15 if 1 < hour < 7 else 1
        mbps = (12 + 210 * evening) * night + (math.sin(i * 1.7) + 1) * 15 * night
        rx.append(int(mbps * 1e6 / 8))
        tx.append(int(mbps * 0.08 * 1e6 / 8))
    p0 = "\nnetdev = 'ESW_P0';\nspeed_history = {'ESW_P0': {rx: [%s], tx: [%s]}};\ndata_period = 60;\npoll_next = 60;\n" % (
        ','.join(str(x * 9 // 10) for x in rx), ','.join(str(x * 9 // 10) for x in tx))
    return p0 + "var tw_hist_p0 = speed_history;\n" + ("\nnetdev = 'WAN';\nspeed_history = {'WAN': {rx: [%s], tx: [%s]}};\n"
            "data_period = 60;\npoll_next = 60;\n") % (','.join(str(x // 5) for x in rx), ','.join(str(x // 5) for x in tx))


# ---------- 未來功能的模擬資料（docs/HANDOFF-UI.md 第 6 節） ----------
MOCK = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mock')
TIME_KEYS = {'ts', 't', 'start', 'last_handshake_ts', 'cert_expiry_ts', 'published_ts', 'since_ts', 'last_ts', 'until_ts'}


def expand_mock(v, now, key=None):
    """模擬資料的小工具：
    - 時間欄位寫小數字＝相對現在的秒數（"ts": -600 是 10 分鐘前；憑證到期這類未來時間寫正數）
    - {"$gen": "wave", ...}＝產生一段序列，免得 JSON 裡塞幾百個數字"""
    import math
    import random
    if isinstance(v, dict):
        if '$gen' in v:
            rnd = random.Random(v.get('seed', 1))
            n, step = v.get('n', 96), v.get('step', 900)
            base, amp, peak, width = v.get('base', 10), v.get('amp', 0), v.get('peak_hour', 21), v.get('width', 2)
            noise, spikes, nulls = v.get('noise', 0), v.get('spikes', []), v.get('nulls', [])
            out = []
            for i in range(n):
                hour = ((now - (n - 1 - i) * step) / 3600 + 8) % 24
                x = base + amp * math.exp(-((hour - peak) / width) ** 2) + rnd.random() * noise
                for s in spikes:   # [起始索引, 結束索引, 數值]
                    if s[0] <= i <= s[1]:
                        x = s[2] + rnd.random() * noise
                out.append(None if any(a <= i <= b for a, b in nulls) else round(x, v.get('digits', 0)) if v.get('digits') else int(round(x)))
            return out
        return {k: expand_mock(x, now, k) for k, x in v.items()}
    if isinstance(v, list):
        return [expand_mock(x, now, key) for x in v]
    # 寫 0 就維持 0（例如 vpn 的 last_handshake_ts：0＝從來沒有連線）
    if key in TIME_KEYS and isinstance(v, (int, float)) and v != 0 and abs(v) < 1e9:
        return int(now + v)
    return v


def mock_api(q, scenario):
    """回傳 /tw_api.asp?q=... 的內容。scenario：normal（預設）、problem、empty（資料收集中）、none（現在的韌體＝沒有 API）"""
    if scenario == 'none':
        return ''
    now = time.time()
    names = []
    if scenario and scenario != 'normal':
        names.append('%s.%s.json' % (q, scenario))
    names.append('%s.json' % q)
    if scenario == 'empty' and not os.path.isfile(os.path.join(MOCK, names[0])):
        return json.dumps({'ok': True, 'ts': int(now), 'available': True, 'warming_up': True})
    for n in names:
        p = os.path.join(MOCK, n)
        if os.path.isfile(p):
            data = json.load(open(p, encoding='utf-8'))
            data = expand_mock(data, now)
            data.setdefault('ok', True)
            data.setdefault('ts', int(now))
            data.setdefault('available', True)
            data.setdefault('warming_up', False)
            return json.dumps(data, ensure_ascii=False)
    return json.dumps({'ok': True, 'ts': int(now), 'available': False, 'warming_up': False})


def load_js_functions():
    """從 web_ex.c 找出 httpd 會輸出的所有 JS 函式名稱，以及它回傳字串還是數字。"""
    names = {}
    try:
        src = open(WEB_EX, encoding='utf-8', errors='replace').read()
    except OSError:
        return names
    for m in re.finditer(r'"function ([a-z_0-9]+)\(\) \{ ?return ([^;]*);', src):
        names[m.group(1)] = "''" if "'" in m.group(2) else '0'
    # 其他原始檔（aidisk.c 等）輸出的函式：多半回傳陣列，數量類回傳 0
    srcdir = os.path.dirname(WEB_EX)
    for f in os.listdir(srcdir):
        if not f.endswith('.c'):
            continue
        text = open(os.path.join(srcdir, f), encoding='utf-8', errors='replace').read()
        for name in re.findall(r'function ([a-z_0-9]+)\(', text):
            if name not in names:
                numeric = re.search(r'(num|count|number|size|status|support|found|kilobytes)', name)
                names[name] = '0' if numeric else '[]'
    return names


JS_FUNCS = load_js_functions()
ALL_APPS = False


def js_functions_block():
    out = []
    for name, default in JS_FUNCS.items():
        v = FUNC_VALUES.get(name, default)
        if ALL_APPS and name.startswith('found_app_'):
            v = 1   # --all-apps：假裝韌體包含所有套件，檢查每個頁面都到得了
        out.append('function %s() { return %s; }' % (name, v))
    return '\n'.join(out) + '\n'


def load_dict(lang):
    d = {}
    files = [os.path.join(WWW, 'dict', 'EN.footer')]
    if lang != 'EN':
        files.append(os.path.join(WWW, 'dict', lang + '.dict'))
    for f in files:
        try:
            for line in open(f, encoding='utf-8'):
                line = line.rstrip('\n')
                if '=' in line and not line.startswith('['):
                    k, v = line.split('=', 1)
                    d[k] = v
        except OSError:
            pass
    d.update({'LANG_EN': 'English', 'LANG_TW': '繁體中文（台灣）', 'LANG_CN': '简体中文'})
    return d


def system_status_json():
    return ('{ lavg: "0.21 0.18 0.15", uptime: {days: 23, hours: 4, minutes: 12}, '
            'ram: {total: 508560, used: 183080, free: 325480, buffers: 8192, cached: 61440}, '
            'swap: {total: 0, used: 0, free: 0}, '
            'cpu: {busy: 0x2f0000, user: 0x100000, nice: 0x0, system: 0x150000, idle: 0xd00000, '
            'iowait: 0x0, irq: 0x10000, sirq: 0x80000, total: 0x1000000}, '
            'wifi2: {state: 1, guest: 0}, wifi5: {state: 1, guest: 0}, logmt: 0 }')


def call_hook(name, args):
    if name == 'nvram_get_x' or name == 'nvram_get':
        return NVRAM.get(args[-1], '')
    if name == 'nvram_char_to_ascii':
        return urllib.parse.quote(NVRAM.get(args[-1], ''), safe='')
    if name == 'nvram_match_x':
        return args[3] if NVRAM.get(args[1], '') == args[2] else ''
    if name == 'nvram_double_match_x':
        ok = NVRAM.get(args[1], '') == args[2] and NVRAM.get(args[4], '') == args[5]
        return args[6] if ok else ''
    if name == 'json_system_status':
        return system_status_json()
    if name == 'uptime':
        return 'Thu, 12 Nov 2026 21:40:35 +0800(23 days, 04:12:08)'
    if name in ('firmware_caps_hook', 'hardware_pins', 'login_state_hook', 'wanlink', 'lanlink',
                'disk_pool_mapping_info', 'available_disk_names_and_sizes', 'get_usb_ports_info',
                'get_ext_ports_info'):
        return js_functions_block()
    if name == 'netdev':
        # 計數器隨時間增加，讓前端算得出即時速率（約下行 38 Mbps、上行 4 Mbps）
        t = time.time()
        rx = 0x180000000 + int(t * 4_750_000) % 0x100000000
        tx = 0x22000000 + int(t * 500_000) % 0x100000000
        return ("\nnetdevs = {\n 'WAN':{rx:0x%x,tx:0x%x},\n"
                " 'LAN':{rx:0x30000000,tx:0x170000000},\n 'WLAN2':{rx:0x8000000,tx:0x40000000},\n"
                " 'WLAN5':{rx:0x20000000,tx:0x120000000}\n};\n") % (rx, tx)
    if name == 'get_nvram_list' and args[-1] == 'ManualDHCPList':
        # 與 httpd 相同：欄位依 variables.c 的順序（MAC 不含冒號、IP、名稱），不附索引
        return ('["3C22FB000010","192.168.2.10","書房桌機"],'
                '["7C1E520000A4","192.168.2.31","客廳電視"],'
                '["001A2B000044","192.168.2.44","掃地機器人"]')
    if name == 'get_nvram_list' and args[-1] == 'VSList':
        return '["3478:3480","192.168.2.52","","BOTH","","","PS5"],["5001","192.168.2.20","","TCP","","","NAS 遠端存取"]'
    if name == 'get_nvram_list' and 'WGSPeerList' in args:
        return '["我的手機","Hj8kZ3T0aB9cD1eF2gH3iJ4kL5mN6oP7qR8sT9uV0wX=","*","2"],["公司筆電","Qw1eR2tY3uI4oP5aS6dF7gH8jK9lZ0xC1vB2nM3qW4=","*","3"]'
    if name == 'nvram_dump' and args and args[0].startswith('kuroshio.'):
        # 黑潮 DNS 的 UCI 設定檔、自訂規則（mock/kuroshio/ 底下；沒有的檔案跟 httpd 一樣輸出空白）
        f = os.path.join(MOCK_KURO, args[0][9:].replace('/', '_'))
        return open(f, encoding='utf-8').read() if os.path.isfile(f) else ''
    if name == 'kuroshio_status':
        return 'function kuroshio_status() { return 2;}\n'
    if name == 'nf_values':
        return "function nf_conntrack_count() { return '3412';}\nfunction tw_accel_conn() { return [128,-1];}\n"
    if name == 'get_static_client':
        return ', '.join('["%s", "%s", "%s", "%s", "0", "0"]' % (c[0], c[1], c[2], c[3]) for c in STATIC_CLIENTS)
    if name == 'tw_wl_detail':
        return ', '.join('"%s":[%s]' % (mac, ','.join(str(x) for x in v)) for mac, v in WL_DETAIL.items())
    if name == 'wl_auth_list':
        return ', '.join('"%s":%d' % (mac, rssi) for mac, rssi in WL_RSSI.items())
    if name == 'get_nvram_list' and args[-1] == 'MFList':
        return '["5CE50C000077","00002359","1111111"]'
    if name in ('wl_scan_2g', 'wl_scan_5g'):
        import urllib.parse as up
        aps = SCAN_2G if name == 'wl_scan_2g' else SCAN_5G
        return '[' + ', '.join('["%s", "%s", "%s", "%s"]' % (up.quote(a[0], safe=''), a[1], a[2], a[3]) for a in aps) + ']'
    if name == 'bandwidth':
        if args and args[0] == 'history':
            return "\nnetdev = 'WAN';\nnetdevs = ['WAN'];\ndaily_history = [];\nmonthly_history = [];\npoll_next = 120;\n"
        return rstats_js()
    if name == 'get_static_ccount':
        return '0'
    if name == 'shown_language_option':
        return '<option value="TW" selected>繁體中文（台灣）</option><option value="EN">English</option>'
    return ''


ASP_BLOCK = re.compile(r'<%(.*?)%>', re.S)
ASP_CALL = re.compile(r'([A-Za-z_][A-Za-z_0-9]*)\s*\((.*?)\)\s*;')
ASP_ARG = re.compile(r'"((?:[^"\\]|\\.)*)"')
DICT_TOKEN = re.compile(r'<#([A-Za-z0-9_]+)#>')


def render(text, dct):
    def block(m):
        out = []
        for c in ASP_CALL.finditer(m.group(1)):
            out.append(call_hook(c.group(1), ASP_ARG.findall(c.group(2))))
        return ''.join(out)
    text = ASP_BLOCK.sub(block, text)
    text = DICT_TOKEN.sub(lambda m: dct.get(m.group(1), m.group(1)), text)
    text = text.replace('ZVMODELVZ', 'NEWIFI3').replace('ZVCOPYRVZ', '© 2011-2026 Padavan 與 N56U 專案社群・編譯時間 2026.11.24 19:30')
    return text


MOCK_KURO = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mock', 'kuroshio')
KURO_DATA = ''
# 黑潮 3.3.0（管理 API 版本 2）：立即更新過濾清單改成背景執行，預覽假裝跑 8 秒
FILTER_RUN = {'runId': None, 'startedAt': None, 'finishedAt': None}


KURO_MARKS, KURO_KEYS = [], []


def kuroshio_debug_mock(path, arg, now, post):
    """黑潮 3.6.9 的查詢紀錄、「出問題了」標記、除錯網址（記在記憶體，重開預覽就清空）；不是這幾個路徑回 None"""
    names = [('www.google.com', 1, 'hit', 0, ['142.250.196.196'], 'cache'), ('ads.doubleclick.net', 1, 'blocked', 0, [], '廣告：||doubleclick.net^'),
             ('api.example-app.com', 28, 'miss', 2, [], 'https://dns.example.net/dns-query'), ('cdn.example-video.com', 1, 'miss', 0, ['203.0.113.10', '203.0.113.11', '203.0.113.12', '203.0.113.13'], 'https://dns.example.net/dns-query'),
             ('<b>怪網域</b>.example', 65, 'stale', 3, [], 'cache')]
    rows = []
    for i in range(60):
        n = names[i % 5]
        e = {'at': now - i * 47000, 'name': n[0], 'type': n[1], 'client': '192.168.2.%d' % (100 + i % 3), 'result': n[2], 'rcode': n[3], 'ms': (i * 7) % 90, 'source': n[5], 'answers': n[4], 'answerCount': len(n[4]) + (2 if i % 5 == 3 else 0), 'ttl': 60, 'cname': i % 5 == 3}
        if i % 5 == 3:
            e['original'] = '198.51.100.7'
            e['cdnCheck'] = ('verified', 'ecs', 'trial')[i // 5 % 3]
        if i % 5 == 2 and i % 2:
            e['cdnCheck'] = 'failed'
        if i % 5 == 1:
            e.update(count=3, last=e['at'] + 1500)
        rows.append(e)
    if path in ('/api/querylog', '/api/querylog/mark') and not post:
        r = arg('result')
        ok = lambda e: arg('name') in e['name'] and (not arg('client') or e['client'] == arg('client')) and (not arg('since') or e['at'] >= int(arg('since'))) and (not arg('until') or e['at'] <= int(arg('until'))) and (not r or (r == 'fail' and e['rcode']) or (r == 'swap' and 'original' in e) or e['result'] == r)
        hit = [e for e in rows if ok(e)]
        return {'enabled': True, 'permanent': True, 'keepMinutes': 120, 'until': None, 'capacity': 15000, 'configuredCapacity': 30000, 'shrunk': True, 'size': 8123, 'oldest': rows[-1]['at'], 'dropped': 0, 'bytes': 2193210, 'marks': len(KURO_MARKS), 'total': len(hit), 'entries': hit[:int(arg('limit') or 200)]}
    if path == '/api/querylog/marks':
        return {'marks': KURO_MARKS, 'max': 3, 'recordsMax': 5000}
    if path == '/api/querylog/mark/add':
        if len(KURO_MARKS) >= 3:
            return {'ok': False, 'error': '標記最多 3 個，請先刪除不用的'}
        m = {'id': now, 'at': now, 'note': arg('note').strip(), 'before': 30, 'after': 30, 'expires': now + 48 * 3600000, 'from': now - 1800000, 'to': now, 'size': 412, 'bytes': 111240, 'active': True, 'cutByCap': bool(KURO_MARKS), 'cutByMemory': False}
        KURO_MARKS.insert(0, m)
        return dict(m, ok=True)
    if path in ('/api/querylog/mark/update', '/api/querylog/mark/delete'):
        for m in list(KURO_MARKS):
            if str(m['id']) == arg('id'):
                if path.endswith('delete'):
                    KURO_MARKS.remove(m)
                else:
                    m.update(before=int(arg('before')), after=int(arg('after')), expires=m['at'] + int(arg('keep')) * 3600000, note=arg('note').strip())
        return {'ok': True}
    if path == '/api/debug/keys':
        return {'keys': KURO_KEYS}
    if path == '/api/debug/keys/add':
        d = arg('days')
        k = {'id': 'k%d' % now, 'name': arg('name'), 'created': now, 'expires': int(arg('until')) if arg('until') else now + int(d) * 86400000 if d else None, 'act': arg('act') == '1', 'expired': False, 'lastUsed': None, 'lastIp': None}
        KURO_KEYS.append(k)
        return dict(k, ok=True, key='EXAMPLE', path='/debug/EXAMPLE/', url='https://home.example.net/debug/EXAMPLE/', qr='<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 10 10"><rect width="10" height="10" fill="#fff"/><path d="M1 1h3v3h-3zM6 1h3v3h-3zM1 6h3v3h-3zM5 5h1v1h-1zM7 7h2v2h-2z"/></svg>')
    if path == '/api/debug/keys/revoke':
        KURO_KEYS[:] = [k for k in KURO_KEYS if k['id'] != arg('id')]
        return {'ok': True}
    return None


def kuroshio_api(query, post):
    """/kuroshio_api.cgi 的模擬：查看類讀 mock/kuroshio/（從實機抓的回應，已遮掉個人資料），動作類回成功"""
    qv = urllib.parse.parse_qs(query, keep_blank_values=True)
    op = qv.get('op', [''])[0]
    path = qv.get('path', [''])[0]
    inner = urllib.parse.parse_qs(qv.get('q', [''])[0])
    arg = lambda k: inner.get(k, [''])[0]
    now = int(time.time() * 1000)

    def load(name):
        f = os.path.join(MOCK_KURO, name)
        return open(f, encoding='utf-8').read() if os.path.isfile(f) else None
    if op in ('api', 'action'):
        r = kuroshio_debug_mock(path, arg, now, op == 'action')
        if r is not None:
            return json.dumps({'ok': True, 'result': r}, ensure_ascii=False)
    if op in ('status', 'defaults', 'about', 'dnr', 'log'):
        return load('op_%s.json' % op) or '{"ok":false,"error":"預覽沒有這個模擬資料"}'
    if op == 'api':
        if path == '/api/filter/check' and arg('name'):
            n = arg('name')
            hit = any(w in n for w in ('ad', 'track', 'doubleclick'))
            return json.dumps({'ok': True, 'result': {'action': 'block' if hit else None, 'rule': '||%s^' % n if hit else None, 'tier': 'list' if hit else None, 'cat': 'ads' if hit else None}}, ensure_ascii=False)
        if path == '/api/access' and arg('ip'):
            ip = arg('ip')
            tw = ip.startswith(('1.', '36.', '59.', '61.', '101.', '114.', '118.', '168.95.'))
            return json.dumps({'ok': True, 'result': {'allowed': tw, 'reason': '台灣 IP（中華電信）' if tw else '不是台灣的 IP', 'applyTo': ['dot', 'doh', 'doq', 'doh3', 'site']}}, ensure_ascii=False)
        body = load('api_%s.json' % path.replace('/api/', '', 1).replace('/', '_'))
        if body and path == '/api/status':
            j = json.loads(body)
            r = j.get('result') or {}
            r['api'] = 2
            run = FILTER_RUN
            busy = run['runId'] is not None and now < run['runId'] + 8000
            r.setdefault('filter', {})['update'] = {
                'state': 'running' if busy else 'idle', 'runId': run['runId'], 'startedAt': run['startedAt'],
                'finishedAt': None if busy or run['runId'] is None else run['runId'] + 8000,
                'changed': None if busy or run['runId'] is None else True, 'error': None}
            body = json.dumps(j, ensure_ascii=False)
        return body or '{"ok":false,"error":"黑潮 DNS 沒有回應"}'
    if not post:
        return '{"ok":false,"error":"不支援的操作，或這個操作需要用 POST"}'
    if op == 'action':
        if path == '/api/persist/flush':
            return json.dumps({'ok': True, 'result': {'ok': True, 'files': 1, 'bytes': 4255, 'at': now, 'dir': '/media/kuroshio/kuroshio/state'}})
        if path == '/api/filter/reset-rules':
            return json.dumps({'ok': True, 'result': {'ok': True, 'changed': True, 'backup': '/etc/storage/kuroshio/custom-rules.txt.bak'}})
        if path == '/api/ddns/update':
            return load('api_ddns.json')
        if path == '/api/filter/update':
            run = FILTER_RUN
            started = run['runId'] is None or now >= run['runId'] + 8000
            if started:
                run['runId'] = run['startedAt'] = now
            u = {'state': 'running', 'runId': run['runId'], 'startedAt': run['startedAt'], 'finishedAt': None, 'changed': None, 'error': None}
            return json.dumps({'ok': True, 'result': {'started': started, 'running': True, 'runId': run['runId'], 'startedAt': run['startedAt'], 'update': u}})
        return json.dumps({'ok': True, 'result': {'ok': True}})
    if op == 'backup-export':
        return '{"ok":true,"size":304128}'
    if op in ('notify', 'flush', 'acme'):
        return '{"ok":true}'
    return '{"ok":false,"error":"不支援的操作，或這個操作需要用 POST"}'


class Handler(http.server.SimpleHTTPRequestHandler):
    lang = 'TW'

    def __init__(self, *a, **kw):
        super().__init__(*a, directory=WEBUI, **kw)

    def do_POST(self):
        url = urllib.parse.urlparse(self.path)
        if url.path == '/kuroshio_api.cgi':
            n = int(self.headers.get('Content-Length') or 0)
            body = self.rfile.read(n).decode('utf-8', 'replace')
            self._send(kuroshio_api(body, True).encode('utf-8'), 'application/json')
            return
        if url.path == '/tw_ap_api.cgi':
            self.rfile.read(int(self.headers.get('Content-Length') or 0))
            self._send(b'{"ok":1}', 'application/json')
            return
        if url.path == '/tw_bk_api.cgi':
            self.rfile.read(int(self.headers.get('Content-Length') or 0))
            self._send(b'{"ok":1}', 'application/json')
            return
        self.send_response(204)
        self.end_headers()

    def do_GET(self):
        url = urllib.parse.urlparse(self.path)
        path = url.path
        if path in ('', '/'):
            path = '/index.asp'
        if path == '/tw_api.asp':
            qv = urllib.parse.parse_qs(url.query)
            body = mock_api(qv.get('q', [''])[0], qv.get('scenario', [''])[0])
            self._send(body.encode('utf-8'), 'text/html; charset=utf-8')
            return
        if path == '/kuroshio_api.cgi':
            self._send(kuroshio_api(url.query, False).encode('utf-8'), 'application/json')
            return
        if path.startswith('/kuroshio-shared/') and KURO_DATA:
            # 黑潮 3.3.0 的介面共用純函式（韌體裡是 /usr/share/kuroshio/shared 的連結）：data/dashboard 旁邊的 data/shared
            f = os.path.join(os.path.dirname(os.path.normpath(KURO_DATA)), 'shared', os.path.basename(path))
            if os.path.isfile(f):
                self._send(open(f, 'rb').read(), 'application/javascript')
                return
        if path.startswith('/kuroshio/') and KURO_DATA:
            # 儀表板（韌體裡是 /usr/share/kuroshio/dashboard 的連結）：--kuroshio-data 指到黑潮 DNS 原始碼的 data/dashboard
            f = os.path.join(KURO_DATA, os.path.basename(path))
            if os.path.isfile(f):
                self._send(open(f, 'rb').read(), 'text/css' if f.endswith('.css') else 'application/javascript')
                return
        if path == '/kuroshio_backup.kuroshio':
            self._send(b'KUROSHIO-PREVIEW', 'application/octet-stream')
            return
        if path.startswith('/update.cgi') or path.endswith('.cgi'):
            self._send(b'', 'text/plain')
            return
        if path == '/console_response.asp':
            self._send('介面 ppp0（目前 MTU 1480），測試範圍 1280～1492：\n  1.1.1.1：1492\n  8.8.8.8：1492\n  101.101.101.101：1492\n建議 MTU：1492\nMTU=1492\n'.encode('utf-8'), 'text/plain; charset=utf-8')
            return
        local = os.path.join(WEBUI, path.lstrip('/'))
        if os.path.isfile(local) and os.path.splitext(local)[1] in ('.asp', '.js', '.htm', '.html'):
            text = open(local, encoding='utf-8', errors='replace').read()
            text = render(text, load_dict(self.lang))
            if local.endswith('.asp') and INJECT_AFTER in text:
                text = text.replace(INJECT_AFTER, INJECT_AFTER + INJECT, 1)
            ctype = 'application/javascript' if local.endswith('.js') else 'text/html; charset=utf-8'
            self._send(text.encode('utf-8'), ctype)
            return
        super().do_GET()

    def _send(self, body, ctype):
        self.send_response(200)
        self.send_header('Content-Type', ctype)
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *a):
        pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--port', type=int, default=8088)
    ap.add_argument('--lang', default='TW')
    ap.add_argument('--all-apps', action='store_true', help='假裝韌體包含所有套件（found_app_* 都是 1）')
    ap.add_argument('--kuroshio-data', default=os.environ.get('KUROSHIO_DATA', ''), help='黑潮 DNS 原始碼的 data/dashboard（儀表板分頁用）')
    args = ap.parse_args()
    global ALL_APPS, KURO_DATA
    KURO_DATA = args.kuroshio_data
    ALL_APPS = args.all_apps
    Handler.lang = args.lang
    socketserver.TCPServer.allow_reuse_address = True
    with socketserver.ThreadingTCPServer(('127.0.0.1', args.port), Handler) as srv:
        print('padavan-tw 後台預覽：http://127.0.0.1:%d/' % args.port)
        srv.serve_forever()


if __name__ == '__main__':
    main()
