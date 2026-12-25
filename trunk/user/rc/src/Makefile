include $(BOARD_CONFIG)
include $(CFLAGS_CONFIG)

CFLAGS += -s -I.
CFLAGS += -I$(ROOTDIR)/$(LINUXDIR)/include/ralink

# Disable/Enable ugly httpd_check
#CFLAGS += -DHTTPD_CHECK

# padavan-tw：tw-octest（自動超頻的壓力測試）是獨立程式，只連 zlib 與 pthread，不讓 rc（PID 1）多依賴共享函式庫
OCT_LDFLAGS := $(LDFLAGS)

LDFLAGS += -L. -lm
LDFLAGS += -liw -lshared
ifeq ($(STORAGE_ENABLED),y)
LDFLAGS += -ldisk
endif

EXEC = rc

OBJS  = rc.o init.o auth.o services.o watchdog.o firewall_ex.o common_ex.o
OBJS += net.o net_lan.o net_wan.o net_wifi.o net_ppp.o services_ex.o rstats.o
OBJS += ralink.o gpio_pins.o detect_link.o detect_internet.o detect_wan.o
OBJS += vpn_server.o vpn_client.o
OBJS += tw_mtu.o tw_roamd.o tw_roam_drv.o tw_sync.o tw_stats.o tw_nat66.o tw_wifibpdu.o tw_aplink.o tw_mod.o tw_pause.o tw_migrate.o tw_wdt.o tw_lanwd.o tw_oc.o tw_wanbk.o tw_zram.o
OBJS += gpio_btn.o btn_action.o
ifeq ($(CONFIG_FIRMWARE_INCLUDE_OPENVPN),y)
OBJS += vpn_openvpn.o
endif
ifeq ($(STORAGE_ENABLED),y)
OBJS += hotplug_stor.o
OBJS += services_stor.o
endif
ifdef CONFIG_USB_SUPPORT
OBJS += hotplug_usb.o usb_modem.o services_usb.o
endif
ifdef CONFIG_RTL8367
OBJS += switch_rtl8367.o
CFLAGS += -I$(ROOTDIR)/$(LINUXDIR)/drivers/net/ethernet/raeth/rtl8367c
else
ifdef CONFIG_RAETH
OBJS += switch_mtk_esw.o
CFLAGS += -I$(ROOTDIR)/$(LINUXDIR)/drivers/net/ethernet/raeth
else
ifdef CONFIG_RAETH_ESW
OBJS += switch_mtk_esw.o
CFLAGS += -I$(ROOTDIR)/$(LINUXDIR)/drivers/net/ethernet/raeth
endif
endif
endif
ifdef CONFIG_RT3352_INIC_MII
OBJS += inicd.o
endif
ifdef CONFIG_IPV6
OBJS += net6.o net_lan6.o net_wan6.o
endif
ifdef CONFIG_SMP
OBJS += smp.o
endif

all: $(OBJS) Makefile tw-octest
	$(CC) -o $(EXEC) $(OBJS) $(LDFLAGS)
	$(STRIP) $(EXEC)

tw-octest: tw_octest.c Makefile
	$(CC) $(CFLAGS) -o $@ tw_octest.c $(OCT_LDFLAGS) -lz -lpthread
	$(STRIP) $@

c.o:
	$(CC) -c $*.c $(CFLAGS)

clean:
	rm -f *.o rc tw-octest
