# padavan-tw：MT7620 的 raeth（padavan 3.4 核心移植），由 ../Makefile 依 CONFIG_RALINK_MT7620 選用
obj-$(CONFIG_RAETH) += raeth.o

raeth-objs := raether.o mii_mgr.o ra_ioctl.o ra_mac.o ra_phy.o ra_eth.o
raeth-objs += ra_esw_mt7620.o ra_esw_base.o
raeth-$(CONFIG_RAETH_ESW_CONTROL) += mtk_esw/ioctl_mt762x.o
raeth-$(CONFIG_ETHTOOL) += ra_ethtool.o

ccflags-$(CONFIG_RAETH_MEMORY_OPTIMIZATION) += -DMEMORY_OPTIMIZATION
