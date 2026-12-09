#!/usr/bin/env python3
# wext-olddrv.py <核心樹>：把無線擴充（WEXT）「舊式驅動」的 ioctl 轉交補回 5.10
#
# MTK 原廠 Wi-Fi 驅動（mt76x2_ap、mt76x3_ap）沒有登記 wireless_handlers，所有私有指令
# （iwpriv set／get_site_survey／get_mac_table…，httpd 的 RTPRIV_IOCTL_*）都靠 wext-core 在
# 「找不到處理函式」時轉給 ndo_do_ioctl。4.4 的 wireless_process_ioctl 結尾有這段：
#     /* Old driver API : call driver ioctl handler */
#     if (dev->netdev_ops->ndo_do_ioctl)
#         return dev->netdev_ops->ndo_do_ioctl(dev, ifr, cmd);
# 5.10 拿掉了，結果 iwpriv 回「no private ioctls」、Wi-Fi 頁「掃描附近的 Wi-Fi」沒有結果、
# 自動選頻道（tw-wifi-acs）掃描失敗（2026-12-08 D3 實測）。這裡照 4.4 補回去。
import re, sys, os

p = os.path.join(sys.argv[1], 'net/wireless/wext-core.c')
s = open(p).read()

if 'padavan：舊式驅動' in s:
    print('wext-olddrv: 已經補過')
    sys.exit(0)

# 5.10：get_handler 那段之後直接 return -EOPNOTSUPP;
pat = (r'(\t\telse if \(private\)\n'
       r'\t\t\treturn private\(dev, iwr, cmd, info, handler\);\n'
       r'\t\}\n)'
       r'(\treturn -EOPNOTSUPP;\n\})')
rep = (r'\1'
       '\t/* padavan：舊式驅動 API（4.4 有、5.10 拿掉）。MTK 原廠 Wi-Fi 驅動的私有指令只走這條 */\n'
       '\tif (dev->netdev_ops->ndo_do_ioctl)\n'
       '\t\treturn dev->netdev_ops->ndo_do_ioctl(dev, (struct ifreq *)iwr, cmd);\n'
       r'\2')
s, n = re.subn(pat, rep, s, count=1)
if n != 1:
    sys.exit('wext-olddrv: 找不到 wireless_process_ioctl 的結尾')

open(p, 'w').write(s)
print('wext-olddrv: wext-core.c 補回 ndo_do_ioctl 轉交')
