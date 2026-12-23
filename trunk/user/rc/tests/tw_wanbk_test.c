/* 模擬網路線、手機、ONU，一秒一格跑排程，檢查每個動作發生的時間 */
#include <stdio.h>
#include <stdlib.h>
#include "tw_wanbk_core.h"

static struct wb s;
static struct wb_cfg c;
static long now, t0;
static int wire_good, link_up, phone_here, wire_busy, phone_busy, find, probe_run, act_all;
static int on_phone, fails, ver_bad;
static struct { long t; int act; } lg[4000];
static int nlg;

static void setup(void)
{
	memset(&c, 0, sizeof(c));
	c.sw_wire = c.sw_phone = c.sw_onu = 1;
	c.phone_after = 60; c.hold = 0; c.onu_after = 300; c.onu_len = 630; c.onu_max = 3;
	now = 5000; wire_good = 1; link_up = 1;
	phone_here = wire_busy = phone_busy = find = probe_run = on_phone = nlg = act_all = ver_bad = 0;
	wb_init(&s, now);
}

static int lost, back;
static void tick(void)
{
	struct wb_in in;
	int a;

	memset(&in, 0, sizeof(in));
	in.now = now; in.link = link_up; in.go_back = back; in.phone_lost = lost;
	back = lost = 0;
	in.down = !wire_good;
	in.main_ok = on_phone ? 1 : wire_good && !ver_bad;
	if (wire_busy && --wire_busy == 0 && probe_run) {
		probe_run = 0;
		in.wire_ok = wire_good; in.wire_bad = !wire_good;
	}
	if (phone_busy && --phone_busy == 0 && find)
		in.phone_ready = phone_here;
	if (on_phone && !phone_here) in.phone_lost = 1;
	in.wire_busy = wire_busy > 0; in.phone_busy = phone_busy > 0;
	a = wb_step(&s, &c, &in);
	if (a & (WB_DO_REDIAL | WB_DO_PORT | WB_DO_ONU | WB_DO_PROBE)) {
		if (in.wire_busy) { printf("FAIL %ld：修復動作重疊 %x\n", now - t0, a); exit(1); }
		wire_busy = a & WB_DO_ONU ? 35 : a & WB_DO_PORT ? 8 : a & WB_DO_PROBE ? 12 : 3;
		probe_run = !!(a & WB_DO_PROBE);
	}
	if (a & WB_DO_SCAN) { phone_busy = 18; find = 1; }
	if (a & WB_DO_PHONE) on_phone = 1;
	if (a & WB_DO_WIRE) on_phone = 0;
	if (a & WB_DO_CLEAN) { phone_busy = 0; on_phone = 0; }
	if (a && nlg < 4000) { lg[nlg].t = now - t0; lg[nlg++].act = a; }
	act_all |= a;
	now++;
}
static void run(int n) { while (n-- > 0) tick(); }
static void down(void) { t0 = now; wire_good = 0; nlg = 0; act_all = 0; }
static int cnt(int act) { int i, n = 0; for (i = 0; i < nlg; i++) n += !!(lg[i].act & act); return n; }
static long at(int act, int k) { int i; for (i = 0; i < nlg; i++) if ((lg[i].act & act) && k-- == 0) return lg[i].t; return -1; }
static void ck(const char *n, int ok) { printf("%s  %s\n", ok ? "ok  " : "FAIL", n); fails += !ok; }

int main(void)
{
	int i;
	setup(); run(4000);
	ck("平常：完全不動作、不搜尋", act_all == 0);

	setup(); down(); run(40000);
	ck("0:00 重新連線、1:00 重開網路孔、5:00 重開 ONU", at(WB_DO_REDIAL, 0) == 0 && at(WB_DO_PORT, 0) == 60 && at(WB_DO_ONU, 0) == 300);
	ck("手機 1:00 開始找，每 40 秒", at(WB_DO_SCAN, 0) == 60 && at(WB_DO_SCAN, 1) == 100 && at(WB_DO_SCAN5, 0) == 140);
	ck("修復最多 3 輪、ONU 最多 3 次", cnt(WB_DO_REDIAL) == 3 && cnt(WB_DO_PORT) == 3 && cnt(WB_DO_ONU) == 3);
	ck("ONU 三次的間隔至少 30 分鐘", at(WB_DO_ONU, 1) - at(WB_DO_ONU, 0) >= 1800 && at(WB_DO_ONU, 2) - at(WB_DO_ONU, 1) >= 7200);
	ck("修復做完仍一直找手機（11 小時）", cnt(WB_DO_SCAN) > 900);
	ck("沒有開的重開路由器不做", !cnt(WB_DO_BOOT));
	wire_good = 1; run(3);
	ck("網路線恢復：馬上回到平常並停止尋找", s.state == WB_READY && (act_all & WB_DO_CLEAN));

	setup(); down(); phone_here = 1; run(1200);
	ck("手機在旁邊：約 80 秒接上", at(WB_DO_PHONE, 0) > 60 && at(WB_DO_PHONE, 0) < 90);
	ck("接上手機後 ONU 照時間重開", at(WB_DO_ONU, 0) >= 300 && at(WB_DO_ONU, 0) < 320);
	ck("接上手機後約每 30 秒監控", cnt(WB_DO_PROBE) >= 30);
	ck("接上手機後不再搜尋", at(WB_DO_SCAN, 1) < 0);
	i = nlg; wire_good = 1; run(60);
	ck("恢復後立刻切回（60 秒內），確認能上網才放掉手機", s.state == WB_READY && nlg > i && (lg[nlg - 1].act & WB_DO_CLEAN) && at(WB_DO_WIRE, 0) > 0);

	setup(); down(); phone_here = 1; run(320); wire_good = 1; run(60);
	ck("ONU 開機中就恢復：不等 10 分鐘", s.state == WB_READY);
	run(700);
	ck("恢復後不再做後面的修復", cnt(WB_DO_ONU) == 1 && s.state == WB_READY);

	setup(); c.hold = 300; down(); phone_here = 1; run(100); wire_good = 1; run(100);
	ck("設定至少 5 分鐘：時間沒到不切回", s.state == WB_BACK);
	run(250);
	ck("設定至少 5 分鐘：時間到切回", s.state == WB_READY);

	setup(); c.hold = -1; down(); phone_here = 1; run(100); wire_good = 1; run(5000);
	ck("設定自己按：不會自動切回", s.state == WB_BACK);
	back = 1; run(5);
	ck("按「現在就切回」才切", s.state == WB_READY);

	setup(); down(); phone_here = 1; run(200); wire_good = 1; ver_bad = 1; run(160);
	ck("切回後不通：90 秒退回手機", s.state == WB_BACK || s.state == WB_UP);
	i = cnt(WB_DO_WIRE); run(400);
	ck("退回後 10 分鐘內不再切", cnt(WB_DO_WIRE) == i && on_phone);
	ver_bad = 0; run(400);
	ck("之後正常切回", s.state == WB_READY);

	setup(); down(); phone_here = 1; run(200); phone_here = 0; run(5);
	ck("手機離開：回到尋找", s.state == WB_SEARCH && !on_phone);
	phone_here = 1; run(60);
	ck("手機回來：再接上", s.state == WB_UP);

	setup(); link_up = 0; down(); run(400);
	ck("網路孔沒訊號：跳過重撥，馬上重開網路孔", !cnt(WB_DO_REDIAL) && at(WB_DO_PORT, 0) >= 0 && at(WB_DO_PORT, 0) <= 2 && at(WB_DO_ONU, 0) == 300);

	setup(); c.sw_wire = c.sw_onu = c.sw_boot = 0; down(); run(20000);
	ck("只開手機：完全不碰網路線", !(act_all & (WB_DO_REDIAL | WB_DO_PORT | WB_DO_ONU | WB_DO_BOOT)) && cnt(WB_DO_SCAN) > 400);
	setup(); c.sw_phone = c.sw_onu = 0; down(); phone_here = 1; run(20000);
	ck("只開重新連線：不找手機、不重開 ONU", !(act_all & (WB_DO_SCAN | WB_DO_ONU | WB_DO_PHONE)) && cnt(WB_DO_REDIAL) == 3);
	setup(); c.sw_wire = c.sw_phone = 0; down(); run(20000);
	ck("只開重開 ONU：5:00 開始", at(WB_DO_ONU, 0) == 300 && cnt(WB_DO_ONU) == 3 && !(act_all & (WB_DO_REDIAL | WB_DO_SCAN)));

	setup(); c.sw_boot = 1; down(); run(20000);
	ck("重開路由器：ONU 等完（15:30）才做，只做 1 次", at(WB_DO_BOOT, 0) >= 930 && at(WB_DO_BOOT, 0) < 960 && cnt(WB_DO_BOOT) == 1);
	setup(); c.sw_boot = 1; down(); phone_here = 1; run(20000);
	ck("已接上手機：不重開路由器", !cnt(WB_DO_BOOT));

	setup(); now = 100; down(); run(700);
	ck("開機 10 分鐘內不重開 ONU", at(WB_DO_ONU, 0) + 100 >= 600);

	setup(); down(); run(400); wire_good = 1; run(100); down(); run(1000);
	ck("網路斷斷續續：30 分鐘內不再重開 ONU", !cnt(WB_DO_ONU));
	run(1000);
	ck("滿 30 分鐘後可以再重開", cnt(WB_DO_ONU) == 1);

	setup(); down(); run(302); wb_onu_result(&s, now, WB_ONU_FAIL); wire_busy = 0; run(120);
	ck("插座連不上：1 分鐘後再試，不算次數", cnt(WB_DO_ONU) == 2 && s.onu_n == 1);
	setup(); down(); run(302); wb_onu_result(&s, now, WB_ONU_SKIP); wire_busy = 0; run(600);
	ck("電信端有回應：這一輪不重開 ONU", cnt(WB_DO_ONU) == 1 && s.onu_n == 0 && s.st[WB_ONU] == WB_S_SKIP);

	/* 隨機：斷線、恢復、手機來去、網路孔訊號，檢查不會卡住、動作不重疊 */
	for (srand(1), i = 0; i < 300; i++) {
		int k;
		setup();
		c.sw_boot = rand() & 1; c.sw_onu = rand() & 1; c.sw_phone = rand() & 1; c.sw_wire = rand() & 1;
		c.hold = rand() % 3 * 300 - (rand() % 5 == 0 ? 1 : 0); if (c.hold < 0 || c.hold == 299 || c.hold == 599) c.hold = 0;
		for (k = 0; k < 60; k++) {
			wire_good = rand() & 1; phone_here = rand() & 1; link_up = wire_good || (rand() & 1); ver_bad = rand() % 8 == 0;
			run(rand() % 900);
		}
		wire_good = link_up = 1; ver_bad = 0; run(1500);
		if (s.state != WB_READY) { printf("FAIL 隨機 %d：恢復後沒有回到平常（狀態 %d）\n", i, s.state); fails++; break; }
	}
	ck("隨機 300 組：最後都回到平常", i == 300);
	printf("%s\n", fails ? "有失敗" : "全部通過");
	return !!fails;
}
