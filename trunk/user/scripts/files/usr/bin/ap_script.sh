#!/bin/sh
#/etc/storage/ap_script.sh
# 修復/tmp/apc.lock一直存在，無法啟動檢查程序
# 避免多次啟動檢查程序/etc/storage/sh_ezscript.sh
# 每隔15秒檢查AP中斷/連線(之前是63秒)

# AP中繼連線守護功能。【0】網際網路斷線後自動搜尋；【1】 當中繼訊號斷開時啟動自動搜尋。
nvram set ap_check=0

# AP連線成功條件，【0】 連上AP即可，不檢查能不能上網；【1】 連上AP並連上網際網路。
nvram set ap_inet_check=0

# 【0】 自動搜尋AP，成功連線後停止搜尋；大於等於【10】時則每隔【N】秒搜尋(無線網路會瞬斷一下)，直到連上最優先訊號。
nvram set ap_time_check=0

# 如搜尋的AP不能上網則列入黑名單/tmp/apblack.txt 功能 【0】關閉；【1】啟動
# 終端機輸入【echo "" > /tmp/apblack.txt】可以清空黑名單
nvram set ap_black=0

# 自定義分隔符號，預設為【@】，注意:下面配置一同修改
nvram set ap_fenge='@'

# 搜尋AP排序設定【0】從第一行開始（第一行的是最優先訊號）；【1】不分順序自動連線最強訊號
nvram set ap_rule=0

# 【自動切換中繼訊號】功能 填寫配置參數啟動
cat >/tmp/ap2g5g.txt <<-\EOF
# 中繼AP配置填寫說明：
# 各參數用【@】分開，如果有多個訊號可按 Enter 換行繼續填寫即可(從第一行的參數開始搜尋)【第一行的是最優先訊號】
# 搜尋時無線網路會瞬斷一下
# 參數說明：
# ①2.4Ghz或5Ghz："2"=【2.4Ghz】"5"=【5Ghz】
# ②無線AP工作模式："3"=【AP-Client（AP被禁用）】"4"=【AP-Client + AP】（不支援WDS）
# ③無線AP-Client角色： "0"=【LAN bridge】"1"=【WAN (Wireless ISP)】
# ④中繼AP 的 SSID："ASUS"
# ⑤中繼AP 密碼："1234567890"
# ⑥中繼AP 的 MAC 位址："20:76:90:20:B0:F0"【SSID有中文時需填寫，不限大小寫】
# 下面是訊號填寫例子：（刪除前面的#可生效）
#2@4@1@ASUS@1234567890
#2@4@1@ASUS_中文@1234567890@34:bd:f9:1f:d2:b1
#2@4@1@ASUS3@1234567890@34:bd:f9:1f:d2:b0





EOF

rt_mode_x=`nvram get rt_mode_x`
wl_mode_x=`nvram get wl_mode_x`
if [ $rt_mode_x -gt 2 ] || [ $wl_mode_x -gt 2 ]; then
cat /tmp/ap2g5g.txt | grep -v '^#'  | grep -v "^$" > /tmp/ap2g5g
fi
killall sh_apauto.sh
if [ -f /tmp/ap2g5g ] ; then
cat >/tmp/sh_apauto.sh <<-\EOF
#!/bin/sh
[ "$1" = "crontabs" ] && sleep 15
logger -t "【AP 中繼】" "連線守護啟動"
while [ -s /tmp/ap2g5g ]; do
# [2023-1-11] check if ap_script.sh / sh_ezscript.sh exists
ap_script_num=$(ps | grep -E "[a]p_script.sh" | wc -l)
sh_ezscript_num=$(ps | grep -E "[s]h_ezscript.sh" | wc -l)
if [[ $ap_script_num == "0" && $ap_script_num == "0" ]]; then
  #logger -t "【移除apc.lock】" "沒有找到中繼檢查程序"
  rm -f /tmp/apc.lock
fi

radio2_apcli=`nvram get radio2_apcli`
[ -z $radio2_apcli ] && radio2_apcli="apcli0"
radio5_apcli=`nvram get radio5_apcli`
[ -z $radio5_apcli ] && radio5_apcli="apclii0"
  ap_check=`nvram get ap_check`
  if [[ "$ap_check" == 1 ]] && [ ! -f /tmp/apc.lock ] ; then
  #【1】 當中繼訊號斷開時啟動自動搜尋
  a2=`ifconfig | grep $radio2_apcli`
  sleep 1
  a5=`ifconfig | grep $radio5_apcli`
  sleep 1
  [ "$a2" = "" -a "$a5" = "" ] && ap=1 || ap=0
  if [ "$ap" = "1" ] ; then
    logger -t "【AP 中繼】" "連線中斷，啟動自動搜尋"
    [ $sh_ezscript_num == "0" ] && /etc/storage/sh_ezscript.sh connAPSite_scan &
    sleep 10
  fi
  fi
  ap_time_check="$(nvram get ap_time_check)"
  if [ "$ap_time_check" -ge 9 ] && [ ! -f /tmp/apc.lock ] ; then
    ap_fenge="$(nvram get ap_fenge)"
    rtwlt_sta_ssid_1=$(echo $(grep -v '^#' /tmp/ap2g5g | grep -v "^$" | head -1) | cut -d $ap_fenge -f4)
    rtwlt_sta_bssid_1=$(echo $(grep -v '^#' /tmp/ap2g5g | grep -v "^$" | head -1) | cut -d $ap_fenge -f6 | tr 'A-Z' 'a-z')
    [ "$(echo $(grep -v '^#' /tmp/ap2g5g | grep -v "^$" | head -1) | cut -d $ap_fenge -f1)" = "5" ] && radio2_apcli="$radio5_apcli"
    rtwlt_sta_ssid="$(iwconfig $radio2_apcli | grep ESSID: | awk -F'"' '/ESSID/ {print $2}')"
    sleep 1
    rtwlt_sta_bssid="$(iwconfig $radio2_apcli |sed -n '/'$radio2_apcli'/,/Rate/{/'$radio2_apcli'/n;/Rate/b;p}' | tr 'A-Z' 'a-z'  | awk -F'point:' '/point/ {print $2}')"
    sleep 1
    rtwlt_sta_bssid="$(echo $rtwlt_sta_bssid)"
    [ ! -z "$rtwlt_sta_ssid_1" ] && [ ! -z "$rtwlt_sta_ssid" ] && [ "$rtwlt_sta_ssid_1" == "$rtwlt_sta_ssid" ] && ap_time_check=0
    [ ! -z "$rtwlt_sta_bssid_1" ] && [ ! -z "$rtwlt_sta_bssid" ] && [ "$rtwlt_sta_bssid_1" == "$rtwlt_sta_bssid" ] && ap_time_check=0
    if [ "$ap_time_check" -ge 9 ] && [ ! -f /tmp/apc.lock ] ; then
    
    logger -t "【連線 AP】" "$ap_time_check 秒後,自動搜尋 ap ,直到連上最優先訊號 $rtwlt_sta_ssid_1 "
    sleep $ap_time_check
    [ $sh_ezscript_num == "0" ] && /etc/storage/sh_ezscript.sh connAPSite_scan &

    sleep 10
    fi
  fi
  if [[ "$ap_check" == 0 ]] && [ ! -f /tmp/apc.lock ] ; then
    #【2】網際網路斷線後自動搜尋
    # padavan-tw：原本只 ping 阿里 DNS 223.5.5.5（中國大陸，跨境路由慢會被誤判成沒網路）；改成 Cloudflare，不通再試 Google
    ping_text=`ping -4 1.1.1.1 -c 1 -w 4 -q`
    echo "$ping_text" | grep -q "round-trip" || ping_text=`ping -4 8.8.8.8 -c 1 -w 4 -q`
    ping_time=`echo $ping_text | awk -F '/' '{print $4}'| awk -F '.' '{print $1}'`
    ping_loss=`echo $ping_text | awk -F ', ' '{print $3}' | awk '{print $1}'`
    if [ ! -z "$ping_time" ] ; then
    echo "online"
    else
    echo "網際網路斷線後自動搜尋"
    [ $sh_ezscript_num == "0" ] && /etc/storage/sh_ezscript.sh connAPSite_scan &
    sleep 10
    fi
  fi
  sleep 15
  cat /tmp/ap2g5g.txt | grep -v '^#'  | grep -v "^$" > /tmp/ap2g5g
done
EOF
  chmod 777 "/tmp/sh_apauto.sh"
  [ -z "$(ps -w | grep sh_apauto.sh | grep -v grep)" ] && /tmp/sh_apauto.sh $1 &
fi

