##################################################################
# Board PID # Board Name       # PRODUCT # Note
##################################################################
# MI-MINI   # Xiaomi Mini      # MT7620  # padavan-tw
##################################################################

# USE_SINGLE_MAC：只有一條 GMAC 接 CPU，LAN／WAN 用 eth2.1／eth2.2 分（漏了會變成只能送、收不到）
CFLAGS += -DBOARD_MI_MINI -DUSE_SINGLE_MAC
BOARD_NUM_USB_PORTS=1
CONFIG_BOARD_RAM_SIZE=128
