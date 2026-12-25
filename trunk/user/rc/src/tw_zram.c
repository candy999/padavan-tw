/*
 * padavan-tw：壓縮記憶體（zram）開關，5.10 才有（/usr/bin/tw-zram）
 *
 * nvram tw_zram：0 關、1 一直開、2 自動（預設）：記憶體快滿才開
 * 自動模式怎麼避免反覆開關（看門狗每 10 秒看一次）：
 *   開  可用記憶體低於 10%，連續 3 次（約 30 秒）
 *   關  先算「壓縮的資料全部搬回來之後還剩多少」，剩 20% 以上而且一直維持 10 分鐘才關。
 *       只看現在的可用記憶體不行：關掉那一刻資料要放回來，剛空出來的又會被吃光，馬上又要開
 *   關掉不到 1 小時又要開：表示這台真的不夠用，下次要維持的時間加倍，最長 6 小時
 * 使用者改成「關」時也一樣先算，放得下（剩 10% 以上）才關，放不下就等到放得下。
 * 目前有沒有開寫在暫存 nvram tw_zram_st（1＝開），網頁顯示用
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

#include "rc.h"

#ifndef ZR_BIN
#define ZR_BIN		"/usr/bin/tw-zram"
#define ZR_MEMINFO	"/proc/meminfo"
#define ZR_SWAPS	"/proc/swaps"
#define ZR_MMSTAT	"/sys/block/zram0/mm_stat"
#endif

#define ZR_LOW_PCT	10
#define ZR_LOW_TIMES	3
#define ZR_ROOM_PCT	20
#define ZR_WAIT		600
#define ZR_WAIT_MAX	21600
#define ZR_AGAIN	3600

static long
zr_now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);	/* 不用 time()：校時會跳 */
	return (long)ts.tv_sec + 1;
}

static int
zr_is_on(void)
{
	char line[160];
	int on = 0;
	FILE *fp = fopen(ZR_SWAPS, "r");

	if (!fp)
		return 0;
	while (fgets(line, sizeof(line), fp))
		if (!strncmp(line, "/dev/zram0", 10))
			on = 1;
	fclose(fp);
	return on;
}

/* 單位 KB；讀不到回 -1 */
static int
zr_mem(long *total, long *avail)
{
	char line[128];
	FILE *fp = fopen(ZR_MEMINFO, "r");

	*total = *avail = -1;
	if (!fp)
		return -1;
	while (fgets(line, sizeof(line), fp)) {
		sscanf(line, "MemTotal: %ld", total);
		if (sscanf(line, "MemAvailable: %ld", avail) == 1)
			break;
	}
	fclose(fp);
	return (*total > 0 && *avail >= 0) ? 0 : -1;
}

/* 關掉之後會多用掉多少 KB：原始大小減掉現在壓縮著佔的 */
static long
zr_back(void)
{
	unsigned long long orig = 0, compr = 0, used = 0;
	FILE *fp = fopen(ZR_MMSTAT, "r");

	if (!fp)
		return 0;
	if (fscanf(fp, "%llu %llu %llu", &orig, &compr, &used) != 3)
		orig = used = 0;
	fclose(fp);
	return orig > used ? (long)((orig - used) / 1024) : 0;
}

static void
zr_publish(int on)
{
	if (nvram_get_int("tw_zram_st") != on)
		nvram_set_temp("tw_zram_st", on ? "1" : "0");
}

/* 看門狗每 10 秒呼叫 */
void
tw_zram_check(void)
{
	static int low;
	static long room_since, closed_at, failed_at, hold = ZR_WAIT;
	int mode = nvram_get_int("tw_zram"), on;
	long total, avail, left, now;

	if (access(ZR_BIN, X_OK) != 0)
		return;

	on = zr_is_on();
	if (mode == 1 || (mode != 2 && !on)) {
		low = 0;
		room_since = 0;
		zr_publish(on);
		return;
	}
	if (zr_mem(&total, &avail) != 0)
		return;
	now = zr_now();

	if (!on) {
		room_since = 0;
		low = (avail * 100 < total * ZR_LOW_PCT) ? low + 1 : 0;
		if (low >= ZR_LOW_TIMES && (!failed_at || now - failed_at >= ZR_AGAIN)) {
			low = 0;
			hold = (closed_at && now - closed_at < ZR_AGAIN) ? hold * 2 : ZR_WAIT;
			if (hold > ZR_WAIT_MAX)
				hold = ZR_WAIT_MAX;
			logmessage("tw-zram", "可用記憶體剩 %ld MB，自動打開壓縮記憶體", avail / 1024);
			doSystem(ZR_BIN " on");
			on = zr_is_on();
			failed_at = on ? 0 : now;
		}
	} else {
		low = 0;
		left = avail - zr_back();
		if (left * 100 < total * (mode == 2 ? ZR_ROOM_PCT : ZR_LOW_PCT))
			room_since = 0;
		else if (!room_since)
			room_since = now;
		if (room_since && now - room_since >= (mode == 2 ? hold : 0)) {
			logmessage("tw-zram", "搬回壓縮的資料後還有 %ld MB，關閉壓縮記憶體", left / 1024);
			doSystem(ZR_BIN " off");
			room_since = 0;
			on = zr_is_on();
			if (!on)
				closed_at = now;
		}
	}
	zr_publish(on);
}

/* 開機、改設定時（rc）。自動模式交給看門狗判斷 */
void
tw_zram_apply(void)
{
	if (access(ZR_BIN, X_OK) != 0)
		return;
	if (nvram_get_int("tw_zram") == 1) {
		if (!zr_is_on())
			doSystem(ZR_BIN " on");
		zr_publish(zr_is_on());
	} else if (nvram_get_int("tw_zram") != 2)
		tw_zram_check();
}
