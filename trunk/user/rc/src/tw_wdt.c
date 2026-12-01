/*
 * padavan-tw：硬體看門狗（MT7621 晶片內建，/dev/watchdog）
 *
 * 為什麼要有這個：2026-12-01 04:48 D3 壓測時整台卡死（有線也不通），一直到有人拔電才恢復。
 * 核心有 mt7621_wdt 驅動，但從來沒有程式打開 /dev/watchdog，所以看門狗沒啟動過。
 * 後台的「CPU 看門狗」（watchdog_cpu，預設開）原本要載入 rt_timer_wdg 模組，這版核心沒有這個模組，等於沒作用。
 *
 *   tw-wdt     背景程式：開啟看門狗，逾時 TW_WDT_TIMEOUT 秒，每 TW_WDT_FEED 秒餵一次。
 *              系統卡到這個程式超過逾時都跑不到，硬體就重開機。
 *              收到 SIGTERM／SIGINT／SIGHUP：寫入「V」再關閉（magic close），看門狗停止，不會重開。
 *              被 SIGKILL 或當掉：看門狗繼續倒數，到時間重開（這正是要的行為）。
 *
 * 核心把 SPI NOR Flash 切到 4-byte 位址模式時不啟動（/sys/module/spi_nor/parameters/tw_4byte_mode 是 1）：
 *   只有正常關機（spi_nor_restore）才會切回 3-byte。看門狗重開只重設 CPU、不經過關機流程，Flash 還停在 4-byte，
 *   Breed 讀不到韌體就卡住，要拔電才會好（2026-12-01 D3 實測：看門狗 59 秒觸發重開，之後卡住沒開回來）。
 *   D3 的 W25Q256 已改用 4-byte 專用指令（spi-nor.c），Flash 不再切模式，tw_4byte_mode 是 0，可以啟用。
 *   舊核心沒有這個參數：有大於 16 MB 的 SPI NOR 就當作不安全。
 *
 * 刷機（rc.c flash_firmware）：寫入約 70 秒，比最長逾時 65 秒還久，而且寫到一半重開就會變磚。
 *   所以寫入前呼叫 tw_wdt_disarm_for_flash()：停掉 tw-wdt，再自己開一次 /dev/watchdog 寫「V」關閉，
 *   確定看門狗已停才寫入；確定不了就不刷（回傳 -1）。
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <linux/watchdog.h>

#include "rc.h"

#define TW_WDT_DEV	"/dev/watchdog"
#define TW_WDT_PID	"/var/run/tw-wdt.pid"
#define TW_WDT_TIMEOUT	60	/* MT7621 最長約 65 秒；取 60 秒，負載很重時也不會誤重開 */
#define TW_WDT_FEED	5
#define TW_WDT_LOG	"看門狗"

static volatile sig_atomic_t tw_wdt_stop;

/* SPI NOR Flash 被切到 4-byte 位址模式（看門狗重開後會卡住）就回傳 1 */
static int
tw_wdt_flash_unsafe(void)
{
	char path[64], type[16];
	unsigned long long size;
	FILE *fp;
	int i, mode, unsafe = 0;

	/* 核心直接回報有沒有切模式 */
	if ((fp = fopen("/sys/module/spi_nor/parameters/tw_4byte_mode", "r")) != NULL) {
		if (fscanf(fp, "%d", &mode) != 1)
			mode = 1;
		fclose(fp);
		return mode != 0;
	}

	/* 沒有這個參數（舊核心）：有大於 16 MB 的 SPI NOR 分割區就當作不安全 */
	for (i = 0; i < 32 && !unsafe; i++) {
		snprintf(path, sizeof(path), "/sys/class/mtd/mtd%d/type", i);
		if (!(fp = fopen(path, "r")))
			continue;
		type[0] = 0;
		if (!fgets(type, sizeof(type), fp))
			type[0] = 0;
		fclose(fp);
		if (strncmp(type, "nor", 3) != 0)
			continue;
		snprintf(path, sizeof(path), "/sys/class/mtd/mtd%d/size", i);
		if (!(fp = fopen(path, "r")))
			continue;
		if (fscanf(fp, "%llu", &size) == 1 && size > 0x1000000ULL)
			unsafe = 1;
		fclose(fp);
	}
	return unsafe;
}

static void
tw_wdt_on_signal(int sig)
{
	(void)sig;
	tw_wdt_stop = 1;
}

/* 開啟看門狗再寫「V」關閉：看門狗若在跑就會停下。成功回傳 0 */
static int
tw_wdt_magic_close(void)
{
	int fd = open(TW_WDT_DEV, O_WRONLY);
	if (fd < 0)
		return -1;
	if (write(fd, "V", 1) != 1) {
		close(fd);
		return -1;
	}
	close(fd);
	return 0;
}

int
tw_wdt_main(int argc, char *argv[])
{
	struct sigaction sa;
	FILE *fp;
	int fd, t, bootstatus = 0;

	(void)argc; (void)argv;

	if (daemon(0, 0) < 0)
		return 1;

	fd = open(TW_WDT_DEV, O_WRONLY);
	if (fd < 0) {
		logmessage(TW_WDT_LOG, "無法開啟 %s（%s），硬體看門狗沒有啟動", TW_WDT_DEV, strerror(errno));
		return 1;
	}

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = tw_wdt_on_signal;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
	signal(SIGPIPE, SIG_IGN);

	/* 不讓 OOM 選中它：被 OOM 殺掉會在 60 秒後重開 */
	oom_score_adjust(getpid(), OOM_SCORE_ADJ_MIN);

	if ((fp = fopen(TW_WDT_PID, "w")) != NULL) {
		fprintf(fp, "%d", getpid());
		fclose(fp);
	}

	t = TW_WDT_TIMEOUT;
	ioctl(fd, WDIOC_SETTIMEOUT, &t);
	ioctl(fd, WDIOC_GETTIMEOUT, &t);
	if (ioctl(fd, WDIOC_GETBOOTSTATUS, &bootstatus) == 0 && (bootstatus & WDIOF_CARDRESET))
		logmessage(TW_WDT_LOG, "上次重開機是硬體看門狗觸發的（系統曾經卡住超過 %d 秒）", t);
	logmessage(TW_WDT_LOG, "硬體看門狗已啟動：系統卡住超過 %d 秒會自動重開機", t);

	while (!tw_wdt_stop) {
		ioctl(fd, WDIOC_KEEPALIVE, 0);
		sleep(TW_WDT_FEED);	/* 收到訊號會提早醒來 */
	}

	/* 正常停止：magic close，看門狗停下，不重開 */
	if (write(fd, "V", 1) != 1)
		logmessage(TW_WDT_LOG, "停止時寫入失敗，看門狗可能還在倒數");
	close(fd);
	unlink(TW_WDT_PID);
	logmessage(TW_WDT_LOG, "硬體看門狗已停止");
	return 0;
}

int
is_tw_wdt_run(void)
{
	return pids("tw-wdt");
}

void
start_tw_wdt(void)
{
	if (nvram_get_int("watchdog_cpu") == 0 || is_tw_wdt_run())
		return;
	if (tw_wdt_flash_unsafe()) {
		logmessage(TW_WDT_LOG, "這台的 SPI Flash 使用 4-byte 位址模式，看門狗重開後開機程式會讀不到韌體而卡住，所以不啟動硬體看門狗");
		return;
	}
	eval("/sbin/tw-wdt");
}

void
stop_tw_wdt(void)
{
	char *svcs[] = { "tw-wdt", NULL };

	if (!is_tw_wdt_run())
		return;
	kill_services(svcs, 3, 1);
	/* 被 SIGKILL 的話看門狗還在倒數，這裡補一次 magic close */
	tw_wdt_magic_close();
}

/* rc watchdog 每 10 秒呼叫：設定開著但程式不在（例如被誤殺）就補開 */
void
tw_wdt_check(void)
{
	if (nvram_get_int("watchdog_cpu") != 0 && !is_tw_wdt_run() && !tw_wdt_flash_unsafe())
		eval("/sbin/tw-wdt");
}

/* 刷機前呼叫。確定看門狗已停止回傳 0；確定不了回傳 -1（呼叫端不可刷機） */
int
tw_wdt_disarm_for_flash(void)
{
	int i;
	char *svcs[] = { "tw-wdt", NULL };

	kill_services(svcs, 3, 1);
	for (i = 0; i < 5; i++) {
		if (!is_tw_wdt_run() && tw_wdt_magic_close() == 0) {
			logmessage(TW_WDT_LOG, "刷機前已停止硬體看門狗");
			return 0;
		}
		sleep(1);
	}
	/* 驅動不存在（其他機型）就沒有看門狗會中途重開，可以刷 */
	if (access(TW_WDT_DEV, F_OK) != 0)
		return 0;
	logmessage(TW_WDT_LOG, "刷機前無法確定看門狗已停止（%s），這次不刷機", strerror(errno));
	return -1;
}
