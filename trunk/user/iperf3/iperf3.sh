#!/bin/sh
# iperf3 測速伺服器（網頁：系統管理 → 服務 → iperf3），rc 的 start_iperf3／stop_iperf3 呼叫
# 聽 TCP／UDP 5201；防火牆沒開 WAN 進來的 5201，所以只有區網（含 VPN 連回來的裝置）連得到
port=5201

func_start(){
	pidof iperf3 >/dev/null && return 0
	iperf3 -s -D -p $port >/dev/null 2>&1 && logger -t iperf3 "測速伺服器啟動（埠 $port）"
}

func_stop(){
	killall -q iperf3
}

case "$1" in
start)
	func_start
	;;
stop)
	func_stop
	;;
restart)
	func_stop
	sleep 1
	func_start
	;;
*)
	echo "Usage: $0 { start | stop | restart }"
	exit 1
	;;
esac
