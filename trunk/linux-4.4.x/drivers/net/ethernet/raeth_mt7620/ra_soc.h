/* padavan-tw：3.4 核心的 asm/rt2880/surfboard*.h、ralink/ralink_gpio.h 在 4.4 沒有，MT7620 需要的補在這裡 */
#ifndef __RA_SOC_H__
#define __RA_SOC_H__

#include <linux/types.h>
#include <asm/rt2880/rt_mmap.h>

/* 腳位模式（SYSCTL + 0x60） */
#define RALINK_REG_GPIOMODE		(RALINK_SYSCTL_BASE + 0x60)
#define RALINK_GPIOMODE_MDIO		0x180
#define RALINK_GPIOMODE_GE1		0x200
#define RALINK_GPIOMODE_GE2		0x400

/* 中斷編號從裝置樹取得（raeth_init），沒有固定值 */
extern unsigned int ra_irq_fe;
extern unsigned int ra_irq_esw;
#define SURFBOARDINT_FE			ra_irq_fe
#define SURFBOARDINT_ESW		ra_irq_esw

/* 4.1 起核心拿掉了 IRQF_DISABLED（中斷處理時本來就關中斷） */
#ifndef IRQF_DISABLED
#define IRQF_DISABLED			0
#endif

/* 晶片版本（SYSCTL + 0x0c）：bit 16 是封裝，bit 3:0 是 ECO */
#define ralink_asic_rev_id		(*(volatile u32 *)(RALINK_SYSCTL_BASE + 0x0c))

/* 系統匯流排時脈（Hz） */
unsigned long ra_sysclk(void);
#define get_surfboard_sysclk()		ra_sysclk()

/* drivers/net/wireless/wifi_utility/mt_wifi_mtd.c */
int mt_mtd_read_nm_wifi(char *name, loff_t from, size_t len, u_char *buf);
#define ra_mtd_read_nm			mt_mtd_read_nm_wifi

#endif
