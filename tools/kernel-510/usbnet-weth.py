#!/usr/bin/env python3
# usbnet-weth.py <核心樹>：手機 USB 分享、HiLink 數據機的網卡一律叫 weth%d（padavan 的 rc／mdev 只認 weth*、wwan*）
# 主線的命名：看得到真實 MAC 的叫 eth%d、本地 MAC 的叫 usb%d，兩種後台都抓不到。
# 只動「點對點」類（rndis_host、cdc_ether、cdc_ncm）；USB 有線網卡（asix、ax88179 等沒有 FLAG_POINTTOPOINT）照舊叫 eth%d。
import sys
p = sys.argv[1] + '/drivers/net/usb/usbnet.c'
s = open(p, encoding='utf-8').read()
a = "\t\t/* WWAN devices should always be named \"wwan%d\" */\n\t\tif ((dev->driver_info->flags & FLAG_WWAN) != 0)\n\t\t\tstrscpy(net->name, \"wwan%d\", sizeof(net->name));\n"
b = ("\t\t/* padavan-tw: phone tethering and HiLink sticks, rc only knows weth%d */\n"
     "\t\tif ((dev->driver_info->flags & FLAG_POINTTOPOINT) != 0)\n"
     "\t\t\tstrscpy(net->name, \"weth%d\", sizeof(net->name));\n")
if b in s:
    print('usbnet-weth：已經改過'); sys.exit(0)
if s.count(a) != 1:
    print('usbnet-weth：找不到插入點'); sys.exit(1)
w = "\t\t/* WLAN devices should always be named \"wlan%d\" */\n"
if s.count(w) != 1:
    print('usbnet-weth：找不到 WLAN 那段'); sys.exit(1)
s = s.replace(w, b + w)   # 放在 WLAN／WWAN 之前，那兩類照舊蓋過去
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('usbnet-weth：完成')
