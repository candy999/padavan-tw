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
#include <dirent.h>
#include <sys/mount.h>
#include <sys/ioctl.h>
#include <linux/watchdog.h>

#include "rc.h"

#define TW_WDT_DEV	"/dev/watchdog"
#define TW_WDT_PID	"/var/run/tw-wdt.pid"
/* padavan-tw：刷機中的旗標。tw_wdt_disarm_for_flash() 建立，有它就不啟動看門狗：
 * 寫入的約 70 秒裡，WAN 重新取得位址會經 wan_up → 補啟動 rc watchdog → tw_wdt_check 把看門狗叫回來，
 * 這時 squashfs 正被覆寫，tw-wdt 若卡住，60 秒後重開進寫一半的韌體。寫入失敗也保留（可能已寫了一部分） */
#define TW_WDT_FLASHING	"/tmp/.tw-flashing"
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

/*
 * 上次重開機的原因（2026-12-01）。D3 的開機程式（Breed）會清掉晶片的重開原因暫存器，WDIOF_CARDRESET 永遠不會出現；
 * 改看 pstore／ramoops（核心設定與 DTS 保留 1 MB 記憶體，目前只有 NEWIFI3）：
 *   dmesg-ramoops-*（核心當機時寫的）       → 核心當機
 *   console-ramoops 有「Restarting system」等 → 正常重開機
 *   console-ramoops 沒有                      → 看門狗重開（或其他沒有經過正常關機的重開）
 *   都沒有                                    → 斷電後開機（記憶體斷電後內容是亂的，ramoops 認不出簽章）
 * 上一次的核心訊息存到 /tmp/kernel-last.log，讀完就刪掉 pstore 裡的紀錄。每次開機只做一次（tw-wdt 可能被重新啟動）
 */
#define TW_PSTORE_DIR		"/sys/fs/pstore"
#define TW_BOOT_CAUSE_DONE	"/tmp/.tw-boot-cause"
#define TW_LAST_KLOG		"/tmp/kernel-last.log"

static int
tw_copy_append(const char *src, FILE *out, const char *needle1, const char *needle2, const char *needle3)
{
	char line[512];
	int found = 0;
	FILE *in = fopen(src, "r");

	if (!in)
		return 0;
	while (fgets(line, sizeof(line), in)) {
		if (out)
			fputs(line, out);
		if ((needle1 && strstr(line, needle1)) || (needle2 && strstr(line, needle2)) || (needle3 && strstr(line, needle3)))
			found = 1;
	}
	fclose(in);
	return found;
}

static void
tw_boot_cause(int t)
{
	char path[300];
	struct dirent *e;
	DIR *d;
	FILE *out, *fp;
	int console = 0, clean = 0, panic = 0, oops = 0;

	if (access(TW_BOOT_CAUSE_DONE, F_OK) == 0)
		return;
	if ((fp = fopen(TW_BOOT_CAUSE_DONE, "w")))
		fclose(fp);
	if (access(TW_PSTORE_DIR, F_OK) != 0)
		return;		/* 核心沒有 pstore（其他機型） */
	mount("pstore", TW_PSTORE_DIR, "pstore", 0, NULL);	/* 已經掛好會回 EBUSY，沒關係 */
	if (!(d = opendir(TW_PSTORE_DIR)))
		return;
	out = fopen(TW_LAST_KLOG, "w");
	/* 先讀當機紀錄，再讀主控台訊息 */
	while ((e = readdir(d)) != NULL) {
		if (strncmp(e->d_name, "dmesg-", 6) != 0)
			continue;
		snprintf(path, sizeof(path), "%s/%s", TW_PSTORE_DIR, e->d_name);
		if (out)
			fprintf(out, "===== %s =====\n", e->d_name);
		if (tw_copy_append(path, out, "Panic", "Kernel panic", NULL))
			panic = 1;
		else
			oops = 1;
	}
	rewinddir(d);
	while ((e = readdir(d)) != NULL) {
		if (strncmp(e->d_name, "console-", 8) != 0)
			continue;
		snprintf(path, sizeof(path), "%s/%s", TW_PSTORE_DIR, e->d_name);
		if (out)
			fprintf(out, "===== %s =====\n", e->d_name);
		console = 1;
		if (tw_copy_append(path, out, "Restarting system", "System halted", "Power down"))
			clean = 1;
	}
	/* 讀完就刪（ramoops 會清掉那一段記憶體），下次開機只看到這一次的 */
	rewinddir(d);
	while ((e = readdir(d)) != NULL) {
		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof(path), "%s/%s", TW_PSTORE_DIR, e->d_name);
		unlink(path);
	}
	closedir(d);
	if (out)
		fclose(out);

	if (panic)
		logmessage(TW_WDT_LOG, "上次重開機原因：核心當機（panic）。當機前的核心訊息存在 %s", TW_LAST_KLOG);
	else if (console && !clean)
		logmessage(TW_WDT_LOG, "上次重開機原因：硬體看門狗（系統卡住超過 %d 秒，沒有經過正常關機）%s。最後的核心訊息存在 %s",
			   t, oops ? "；之前還有核心錯誤（oops）" : "", TW_LAST_KLOG);
	else if (console)
		logmessage(TW_WDT_LOG, "上次重開機原因：正常重開機%s", oops ? "（之前有核心錯誤 oops，訊息存在 " TW_LAST_KLOG "）" : "");
	else {
		unlink(TW_LAST_KLOG);
		logmessage(TW_WDT_LOG, "上次重開機原因：斷電後開機（或第一次開機）");
	}
}

int
tw_wdt_main(int argc, char *argv[])
{
	struct sigaction sa;
	FILE *fp;
	int fd, t, bootstatus = 0;

	(void)argc; (void)argv;

	if (access(TW_WDT_FLASHING, F_OK) == 0)
		return 1;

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
	tw_boot_cause(t);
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
	/* 鎖定開啟（tw_migrate.c 的鎖定表），不看 watchdog_cpu */
	if (is_tw_wdt_run() || access(TW_WDT_FLASHING, F_OK) == 0)
		return;
	if (tw_wdt_flash_unsafe()) {
		logmessage(TW_WDT_LOG, "這台的 SPI Flash 使用 4-byte 位址模式，看門狗重開後開機程式會讀不到韌體而卡住，所以不啟動硬體看門狗");
		/* 自動超頻時核心可能已經先開了看門狗（tw-oc.c）：關掉，不然核心代餵到 watchdog.open_timeout 後會重開 */
		tw_wdt_magic_close();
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
	if (!is_tw_wdt_run() && !tw_wdt_flash_unsafe() && access(TW_WDT_FLASHING, F_OK) != 0)
		eval("/sbin/tw-wdt");
}

/* 刷機前呼叫。確定看門狗已停止回傳 0；確定不了回傳 -1（呼叫端不可刷機） */
int
tw_wdt_disarm_for_flash(void)
{
	int i;
	char *svcs[] = { "tw-wdt", NULL };

	close(open(TW_WDT_FLASHING, O_WRONLY | O_CREAT, 0644));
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
	unlink(TW_WDT_FLASHING);	/* 什麼都沒寫，看門狗可以照常補開 */
	return -1;
}
