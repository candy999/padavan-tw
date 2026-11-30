#!/bin/sh
#
# Copyright (C) 2022 TurBoTse <860018505@qq.com>
#
#nvram set ntp_ready=0

mkdir -p /tmp/dnsmasq.dom
logger -t "自動啟動" "建立 /tmp/dnsmasq.dom/（避免 dnsmasq 啟動失敗）"

# ap relay monitor [simonchen]
if [ ! -x /etc/storage/sh_ezscript.sh ]; then
	cp /usr/bin/sh_ezscript.sh /etc/storage/sh_ezscript.sh
fi
if [ -x /etc/storage/ap_script.sh ]; then
	/etc/storage/ap_script.sh >/dev/null 2>&1 &
else
	cp /usr/bin/ap_script.sh /etc/storage/ap_script.sh
fi
smartdns_conf="/etc/storage/smartdns_custom.conf"
dnsmasq_Conf="/etc/storage/dnsmasq/dnsmasq.conf"
smartdns_Ini="/etc/storage/smartdns_conf.ini"
sdns_port=$(nvram get sdns_port)

logger -t "自動啟動" "正在檢查是否已連上網際網路…"
count=0
while :
do
	ping -c 1 -W 1 -q 168.95.1.1 1>/dev/null 2>&1
	if [ "$?" == "0" ]; then
		break
	fi
	sleep 5
	ping -c 1 -W 1 -q 101.101.101.101 1>/dev/null 2>&1
	if [ "$?" == "0" ]; then
		break
	fi
	sleep 5
	count=$((count+1))
	if [ $count -gt 18 ]; then
		break
	fi
done

if [ $(nvram get pppoemwan_enable) = 1 ] ; then
sleep 20
fi

if [ $(nvram get sqm_enable) = 1 ] ; then
sleep 10
logger -t "自動啟動" "正在啟動 SQM QOS..."
/usr/lib/sqm/run.sh
fi

if [ $(nvram get adbyby_enable) = 1 ] ; then
logger -t "自動啟動" "正在啟動 Adbyby plus..."
/usr/bin/adbyby.sh start
fi

if [ $(nvram get adg_enable) = 1 ] ; then
logger -t "自動啟動" "正在啟動 adguardhome..."
/usr/bin/adguardhome.sh start
fi

if [ $(nvram get ss_enable) = 1 ] ; then
logger -t "自动启动" "正在启动科学上网..."
/usr/bin/shadowsocks.sh start
fi

# padavan-tw：黑潮 DNS（腳本自己檢查 kuroshio_enable）
if [ -x /usr/bin/kuroshio.sh ] ; then
logger -t "自動啟動" "啟動黑潮 DNS..."
/usr/bin/kuroshio.sh start &	# 第一次使用資料區時要清除 Flash（約 1 分鐘），在背景進行
fi

# padavan-tw 已移除 SmartDNS；舊設定還開著時略過
if [ -x /usr/bin/smartdns.sh ] && [ "$(nvram get sdns_enable)" = 1 ] ; then
   if [ -f "$smartdns_conf" ] ; then
       sed -i '/去广告/d' $smartdns_conf
       sed -i '/adbyby/d' $smartdns_conf
       sed -i '/no-resolv/d' "$dnsmasq_Conf"
       sed -i '/server=127.0.0.1#'"$sdns_portd"'/d' "$dnsmasq_Conf"
       sed -i '/port=0/d' "$dnsmasq_Conf"
       rm  -f "$smartdns_Ini"
   fi
logger -t "自動啟動" "正在啟動 SmartDNS..."
/usr/bin/smartdns.sh start
fi

if [ $(nvram get aliddns_enable) = 1 ] ; then
logger -t "自动启动" "正在启动阿里 ddns..."
/usr/bin/aliddns.sh start
fi

if [ $(nvram get ddnsto_enable) = 1 ] ; then
logger -t "自動啟動" "正在啟動 ddnsto..."
/usr/bin/ddnsto.sh start
fi

if [ $(nvram get aliyundrive_enable) = 1 ] ; then
logger -t "自动启动" "正在启动阿里云盘..."
/usr/bin/aliyundrive-webdav.sh start
fi

if [ $(nvram get zerotier_enable) = 1 ] ; then
logger -t "自動啟動" "正在啟動 zerotier..."
/usr/bin/zerotier.sh start
fi

if [ "$(nvram get wireguard_enable)" = 1 ] || [ "$(nvram get wgs_enable)" = 1 ] ; then
logger -t "自動啟動" "正在啟動 wireguard..."
/usr/bin/wireguard.sh start
fi

if [ $(nvram get frpc_enable) = 1 ] ; then
logger -t "自動啟動" "正在啟動 frp client..."
/usr/bin/frp.sh start
fi