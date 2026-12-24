##################################################################
# Board PID # Board Name       # PRODUCT # Note
##################################################################
# MI-MINI   # Xiaomi Mini      # MT7620  # padavan-tw
##################################################################

# USE_SINGLE_MAC：只有一條 GMAC 接 CPU，LAN／WAN 用 eth2.1／eth2.2 分（漏了會變成只能送、收不到）
# AP_MODE_LAN_TAGGED：AP 模式交換器給 CPU 的封包也帶 VLAN 1 標籤，網橋要接 eth2.1（接 eth2 會只能送、收不到）
CFLAGS += -DBOARD_MI_MINI -DUSE_SINGLE_MAC -DAP_MODE_LAN_TAGGED
BOARD_NUM_USB_PORTS=1
CONFIG_BOARD_RAM_SIZE=128
