/*
 * padavan-tw：tw-octest，自動超頻用的壓力測試加驗算（docs/AUTO-OC.md 第 4 節）
 *
 * 獨立的小程式（不是 rc 的多重呼叫）：要連結 zlib 與 pthread，rc 是 init（PID 1），不讓它多依賴一個共享函式庫。
 * 全部的測試都是「已知答案」或「互相比對」，只要一次不符就停下來回報：
 *   整數雜湊   固定種子的亂數資料算 SHA-256 與 CRC-32，跟內建答案（tw_oct_kat，編譯時就算好的）比對；兩個執行緒
 *   記憶體複製 比 L2 大的緩衝區（依可用記憶體 4～64 MB）隨機區塊複製、反相再反相，邊做邊比 CRC；整塊來源定期重算 CRC
 *   壓縮往返   zlib 壓縮再解壓，比對內容；同一種子的壓縮結果 CRC 每次都要一樣
 *   coremark   韌體內建的 /usr/bin/coremark，看它自己的「Correct operation validated」
 *   本機加密   openssl s_server／s_client 在 127.0.0.1 上傳 4 MB，兩端各算 SHA-256 比對
 *   閒置與切換 全部停 30 秒；之後 30 秒每秒在滿載與閒置之間切換（有些不穩只在輕載或切換時出現）
 *   效能       整數雜湊的速度跟開始校準時量的基準按頻率比例比較，差太多（< 0.5 或 > 1.6 倍）表示計時或時脈異常
 *
 * 低優先權：所有執行緒與子程序 nice 19，oom_score_adj 1000（記憶體不夠時先殺它），不會餓死 tw-wdt 與 httpd。
 * 每 2 秒寫一次狀態檔（--status，JSON），給網頁顯示進度。
 *
 * 用法：
 *   tw-octest --bg                         背景驗算（約 4 秒，日常每 10 分鐘一次）
 *   tw-octest --quick                      快速檢查（約 15 秒，開始校準前；印出 hash_bps 當效能基準）
 *   tw-octest --cal --warmup 秒 --duration 秒 --freq MHz [--bpm 每 MHz 的雜湊位元組／秒] [--status 檔案]
 *   測試用：--inject-calc 秒（到時間強制回報算錯，驗證 rc 的狀態機）
 * 結束碼：0 通過、1 算錯、2 效能異常、3 本機加密連線內容不符、4 子程序異常結束、5 無法執行（記憶體不足等）
 * 最後印出 result=<pass|calc|perf|net|sig|setup>、detail=<說明>、hash_bps=<位元組/秒>
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <zlib.h>

#define KAT_LEN		65536
#define NET_BYTES	(4u << 20)
#define CHILD_MAX	4

enum { R_PASS, R_CALC, R_PERF, R_NET, R_SIG, R_SETUP };
static const char *const r_name[] = { "pass", "calc", "perf", "net", "sig", "setup" };

/* ---------- 內建答案：xorshift32 填 64 KB（見 prng_fill）的 CRC-32 與 SHA-256 ---------- */
struct kat { uint32_t seed, crc; uint8_t sha[32]; };
static const struct kat tw_oct_kat[16] = {
	{  1, 0x262782efU, { 0x23, 0x55, 0xbc, 0xb5, 0xb6, 0x1b, 0x62, 0xd4, 0x8e, 0x88, 0x62, 0x55, 0x49, 0x28, 0x43, 0x0f, 0x08, 0x12, 0xf7, 0xe2, 0x13, 0x88, 0x89, 0xa2, 0xe5, 0x81, 0xae, 0xca, 0xa7, 0x76, 0x9a, 0xaa } },
	{  2, 0x85b88aa2U, { 0x93, 0x89, 0x7a, 0x2b, 0xcc, 0xf0, 0x75, 0x33, 0x05, 0x28, 0xcd, 0xe6, 0x9b, 0x00, 0xa3, 0x2d, 0x3b, 0xc1, 0x78, 0xd1, 0x58, 0x98, 0x1f, 0x50, 0x1b, 0xfd, 0x0a, 0x2c, 0xa2, 0xb4, 0xa7, 0x16 } },
	{  3, 0x4e676a22U, { 0xaa, 0x33, 0x40, 0x46, 0xd2, 0x8a, 0x10, 0x81, 0x4e, 0xa6, 0xc8, 0xd4, 0x6c, 0x76, 0x3d, 0x93, 0x31, 0xb4, 0x2a, 0xaf, 0xe9, 0x7a, 0x49, 0x54, 0xa0, 0xfc, 0x27, 0x02, 0x45, 0x7f, 0x8b, 0x20 } },
	{  4, 0x7259b5c4U, { 0xa0, 0x09, 0x45, 0x8c, 0xa0, 0x97, 0x59, 0x04, 0xc0, 0x67, 0x87, 0xfe, 0xe2, 0xc9, 0x03, 0xa9, 0x05, 0x3f, 0x75, 0x67, 0xd0, 0x98, 0xdf, 0x6f, 0x65, 0xf3, 0x21, 0xb7, 0xbd, 0xb4, 0x40, 0x21 } },
	{  5, 0x92a757d1U, { 0xf9, 0x6f, 0x94, 0xb3, 0x4a, 0x60, 0x7f, 0x2b, 0x3a, 0x5a, 0x94, 0x91, 0x03, 0x63, 0x55, 0xbd, 0xf4, 0xc0, 0x0d, 0xca, 0x79, 0xde, 0xd5, 0x07, 0x06, 0x40, 0xce, 0xef, 0x66, 0xb5, 0x73, 0x1b } },
	{  6, 0x878bda59U, { 0x91, 0x69, 0x53, 0x5c, 0x69, 0xca, 0x42, 0xf5, 0x1e, 0xe6, 0xaf, 0xf0, 0xb2, 0x11, 0x8a, 0x7d, 0x75, 0xb1, 0xfe, 0x3e, 0x02, 0x34, 0xd1, 0x39, 0x1d, 0xd3, 0x63, 0x00, 0xc2, 0x3c, 0x16, 0x83 } },
	{  7, 0xd25ee2e1U, { 0xf6, 0x74, 0x37, 0x3a, 0x09, 0x5e, 0xc7, 0xeb, 0xb8, 0x4e, 0xd1, 0x5d, 0x27, 0x6b, 0x95, 0x84, 0x26, 0x94, 0xf6, 0x92, 0xef, 0xaa, 0xfc, 0xbd, 0x52, 0xea, 0x55, 0x44, 0xd0, 0xdf, 0xa5, 0x8c } },
	{  8, 0xe894e4ccU, { 0x07, 0xaa, 0xab, 0xe8, 0xf2, 0xe3, 0xc0, 0xa2, 0xe2, 0xb6, 0xd1, 0x59, 0xb5, 0x47, 0x74, 0xf8, 0xeb, 0xe0, 0xb8, 0x90, 0x82, 0x69, 0x0f, 0xe6, 0x6f, 0x76, 0xe3, 0x09, 0x67, 0x4d, 0x50, 0xb0 } },
	{  9, 0xe6398cdcU, { 0x9d, 0x0c, 0x97, 0xdc, 0x50, 0xdf, 0x90, 0x3d, 0x42, 0x33, 0x14, 0x85, 0xb1, 0x5e, 0xe9, 0xac, 0xf1, 0x6a, 0xc2, 0x15, 0x8a, 0x64, 0x7a, 0x3e, 0xb8, 0x9d, 0xed, 0x89, 0xfb, 0x74, 0xc1, 0x17 } },
	{ 10, 0x6e46aa05U, { 0x94, 0x78, 0xcd, 0xe4, 0xc2, 0xcf, 0x44, 0xdf, 0xf0, 0x5a, 0x24, 0xeb, 0x3f, 0xf3, 0x52, 0x30, 0xe0, 0x7f, 0xed, 0x8d, 0xc6, 0xbd, 0x66, 0x42, 0xa8, 0x48, 0xec, 0xdb, 0x5e, 0xa2, 0x18, 0x3f } },
	{ 11, 0xb01644b1U, { 0x21, 0xea, 0x24, 0x38, 0xc4, 0x8f, 0x3f, 0x7e, 0xd2, 0x5e, 0xdf, 0x9b, 0xad, 0xb6, 0x54, 0x7d, 0x59, 0x29, 0xc3, 0xe2, 0x8d, 0xfd, 0x73, 0x2d, 0xaa, 0x2c, 0x9c, 0x4f, 0xec, 0x4e, 0x20, 0xf1 } },
	{ 12, 0xfee2b44dU, { 0x5e, 0x35, 0x0f, 0x07, 0x15, 0x57, 0x64, 0x8a, 0xcc, 0x34, 0xa6, 0x82, 0x68, 0x50, 0x85, 0xc7, 0xde, 0x00, 0x94, 0x3d, 0xc5, 0xb3, 0x40, 0x70, 0xa6, 0x95, 0xf8, 0xc4, 0x5d, 0xb1, 0x50, 0xa4 } },
	{ 13, 0x667187d6U, { 0x00, 0xa9, 0x42, 0x1f, 0x6f, 0xa3, 0xb5, 0x8c, 0x29, 0xfa, 0x35, 0xb0, 0x6c, 0xd3, 0x79, 0x30, 0xa3, 0x1d, 0x61, 0x38, 0x84, 0x6e, 0x62, 0x47, 0x2d, 0x8e, 0xb6, 0x0e, 0xa5, 0x57, 0x51, 0x86 } },
	{ 14, 0xc1b6d4eeU, { 0x6d, 0xf1, 0x6c, 0xd8, 0xf6, 0x24, 0x0b, 0x0a, 0x7f, 0x99, 0x0c, 0x6b, 0xbc, 0x84, 0xa0, 0xb2, 0x7d, 0xad, 0x57, 0xa3, 0x71, 0xcf, 0x8c, 0xee, 0x18, 0xe0, 0xcb, 0xa6, 0xf0, 0x0b, 0xb4, 0x98 } },
	{ 15, 0x4cdd71d9U, { 0x7d, 0x8f, 0xe9, 0x13, 0x15, 0xaa, 0xa3, 0x0c, 0x38, 0x7e, 0x51, 0xa4, 0x8e, 0x06, 0xdf, 0xfb, 0x72, 0xe0, 0xc4, 0x53, 0xf6, 0x3d, 0xbd, 0x62, 0xce, 0x5d, 0xdd, 0xdc, 0x4c, 0x7f, 0xc9, 0x4a } },
	{ 16, 0x5146dd91U, { 0xcc, 0xa3, 0x12, 0xcc, 0x04, 0x7b, 0xa2, 0xbe, 0xd7, 0xbc, 0xb1, 0xc3, 0x7b, 0x60, 0x37, 0x13, 0x91, 0x12, 0x18, 0x6a, 0x6c, 0xb7, 0xb0, 0x5b, 0x86, 0xfd, 0x65, 0xf7, 0x53, 0xa8, 0xa6, 0x5d } }
};

/* ---------- 共用狀態 ---------- */
static volatile int g_stop;		/* 結束 */
static volatile int g_pause;		/* 1＝閒置（工作執行緒睡覺） */
static volatile int g_result = R_PASS;
static char g_detail[200];
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static volatile pid_t g_child[CHILD_MAX];
static volatile int g_cm_done, g_tls_done;	/* coremark／本機加密執行緒做完了 */

/* 處理量（KB）。用 32 位元：MIPS32 沒有 64 位元的原子操作（__sync_*_8 要 libatomic） */
static volatile unsigned long g_hash_kb, g_mem_kb, g_zlib_kb, g_tls_kb;
static volatile unsigned long g_rounds, g_tls_ok, g_tls_skip, g_cm_ok, g_cm_skip;
static char g_phase[16] = "start";

static void fail(int code, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void fail(int code, const char *fmt, ...)
{
	va_list ap;

	pthread_mutex_lock(&g_mu);
	if (g_result == R_PASS) {
		va_start(ap, fmt);
		vsnprintf(g_detail, sizeof(g_detail), fmt, ap);
		va_end(ap);
		g_result = code;
	}
	pthread_mutex_unlock(&g_mu);
	g_stop = 1;
}

static double now_s(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

/* 閒置時睡覺；要結束時回傳 1 */
static int wait_run(void)
{
	while (g_pause && !g_stop)
		usleep(50000);
	return g_stop;
}

/* ---------- 亂數、CRC-32、SHA-256（自己實作，不依賴可能有硬體加速的函式庫） ---------- */
static void prng_fill(uint8_t *b, size_t n, uint32_t seed)
{
	uint32_t x = seed * 2654435761U + 0x9e3779b9U;
	size_t i;

	if (!x)
		x = 1;
	for (i = 0; i + 4 <= n; i += 4) {
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		b[i] = x;
		b[i + 1] = x >> 8;
		b[i + 2] = x >> 16;
		b[i + 3] = x >> 24;
	}
}

static uint32_t crc_tab[256];

static void crc_init(void)
{
	uint32_t c;
	int i, k;

	for (i = 0; i < 256; i++) {
		c = i;
		for (k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xedb88320U & (0U - (c & 1)));
		crc_tab[i] = c;
	}
}

static uint32_t crc32_buf(uint32_t crc, const uint8_t *p, size_t n)
{
	crc = ~crc;
	while (n--)
		crc = crc_tab[(crc ^ *p++) & 0xff] ^ (crc >> 8);
	return ~crc;
}

struct sha256 { uint32_t h[8]; uint64_t len; uint8_t buf[64]; size_t n; };

static const uint32_t sha_k[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha_block(struct sha256 *s, const uint8_t *p)
{
	uint32_t w[64], a, b, c, d, e, f, g, h, t1, t2;
	int i;

	for (i = 0; i < 16; i++)
		w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
	for (i = 16; i < 64; i++)
		w[i] = (ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10)) + w[i - 7] +
		       (ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 16];
	a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
	for (i = 0; i < 64; i++) {
		t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + sha_k[i] + w[i];
		t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
		h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
	}
	s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}

static void sha_init(struct sha256 *s)
{
	static const uint32_t iv[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };

	memcpy(s->h, iv, sizeof(iv));
	s->len = 0;
	s->n = 0;
}

static void sha_update(struct sha256 *s, const void *data, size_t n)
{
	const uint8_t *p = data;

	s->len += n;
	while (n) {
		size_t k = 64 - s->n;

		if (k > n)
			k = n;
		memcpy(s->buf + s->n, p, k);
		s->n += k;
		p += k;
		n -= k;
		if (s->n == 64) {
			sha_block(s, s->buf);
			s->n = 0;
		}
	}
}

static void sha_final(struct sha256 *s, uint8_t out[32])
{
	uint64_t bits = s->len * 8;
	uint8_t pad = 0x80, z = 0, lb[8];
	int i;

	sha_update(s, &pad, 1);
	while (s->n != 56)
		sha_update(s, &z, 1);
	for (i = 0; i < 8; i++)
		lb[i] = bits >> (56 - i * 8);
	sha_update(s, lb, 8);
	for (i = 0; i < 8; i++) {
		out[i * 4] = s->h[i] >> 24;
		out[i * 4 + 1] = s->h[i] >> 16;
		out[i * 4 + 2] = s->h[i] >> 8;
		out[i * 4 + 3] = s->h[i];
	}
}

/* 標準測試向量：SHA-256("abc")、CRC-32("123456789") */
static int self_test(void)
{
	static const uint8_t abc[32] = {
		0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
		0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad };
	struct sha256 s;
	uint8_t h[32];

	sha_init(&s);
	sha_update(&s, "abc", 3);
	sha_final(&s, h);
	return memcmp(h, abc, 32) == 0 && crc32_buf(0, (const uint8_t *)"123456789", 9) == 0xcbf43926U;
}

/* ---------- 工作執行緒 ---------- */
static void *th_hash(void *arg)
{
	int idx = (int)(intptr_t)arg;
	uint8_t *buf = malloc(KAT_LEN), h[32];
	struct sha256 s;
	unsigned i = idx * 5;

	if (!buf) {
		fail(R_SETUP, "記憶體不足（整數雜湊）");
		return NULL;
	}
	while (!wait_run()) {
		const struct kat *k = &tw_oct_kat[i++ % 16];
		uint32_t c;

		prng_fill(buf, KAT_LEN, k->seed);
		c = crc32_buf(0, buf, KAT_LEN);
		sha_init(&s);
		sha_update(&s, buf, KAT_LEN);
		sha_final(&s, h);
		if (c != k->crc || memcmp(h, k->sha, 32)) {
			fail(R_CALC, "整數雜湊算錯（種子 %u：CRC %08x，應為 %08x%s）", k->seed, c, k->crc,
			     memcmp(h, k->sha, 32) ? "；SHA-256 也不符" : "");
			break;
		}
		__sync_fetch_and_add(&g_hash_kb, (unsigned long)(KAT_LEN * 2 / 1024));
	}
	free(buf);
	return NULL;
}

static size_t g_mem_size;

static void *th_mem(void *arg)
{
	size_t half = g_mem_size / 2, off, len, blk;
	uint8_t *a = malloc(half), *b = malloc(half);
	uint32_t x = 12345, ref, c1, c2, i;
	unsigned long it = 0;

	(void)arg;
	if (!a || !b) {
		free(a);
		free(b);
		fail(R_SETUP, "記憶體不足（記憶體複製，%zu MB）", g_mem_size >> 20);
		return NULL;
	}
	prng_fill(a, half, 777);
	memset(b, 0, half);
	ref = crc32_buf(0, a, half);
	blk = half / 16;
	while (!wait_run()) {
		x ^= x << 13; x ^= x >> 17; x ^= x << 5;
		len = 65536 + (x % (blk - 65536 + 1)) / 4 * 4;
		x ^= x << 13; x ^= x >> 17; x ^= x << 5;
		off = (x % (half - len + 1)) / 4 * 4;
		memcpy(b + off, a + off, len);
		for (i = 0; i < len / 4; i++)
			((uint32_t *)(b + off))[i] = ~((uint32_t *)(b + off))[i];
		for (i = 0; i < len / 4; i++)
			((uint32_t *)(b + off))[i] = ~((uint32_t *)(b + off))[i];
		c1 = crc32_buf(0, a + off, len);
		c2 = crc32_buf(0, b + off, len);
		if (c1 != c2 || memcmp(a + off, b + off, len)) {
			fail(R_CALC, "記憶體複製後內容不符（位移 %zu、長度 %zu）", off, len);
			break;
		}
		__sync_fetch_and_add(&g_mem_kb, (unsigned long)(len * 4 / 1024));
		if (++it % 64 == 0 && crc32_buf(0, a, half) != ref) {
			fail(R_CALC, "記憶體內容自己變了（%zu MB 的來源區塊 CRC 不符）", half >> 20);
			break;
		}
	}
	free(a);
	free(b);
	return NULL;
}

static void *th_zlib(void *arg)
{
	const size_t n = 256 * 1024;
	uLongf clen, dlen;
	uLong cap = compressBound(n);
	uint8_t *src = malloc(n), *cmp = malloc(cap), *dst = malloc(n);
	uint32_t first[8] = { 0 }, c;
	unsigned s = 0;
	size_t i;

	(void)arg;
	if (!src || !cmp || !dst) {
		fail(R_SETUP, "記憶體不足（壓縮）");
		goto out;
	}
	while (!wait_run()) {
		unsigned seed = s++ % 8;

		/* 可以壓縮的資料：亂數只取 0～15 的「字」，重複片段多 */
		prng_fill(src, n, 1000 + seed);
		for (i = 0; i < n; i++)
			src[i] = 'a' + (src[i] & 15) + ((i / 64) & 1);
		clen = cap;
		if (compress2(cmp, &clen, src, n, 6) != Z_OK) {
			fail(R_CALC, "zlib 壓縮失敗");
			break;
		}
		c = crc32_buf(0, cmp, clen);
		if (first[seed] == 0)
			first[seed] = c;
		else if (first[seed] != c) {
			fail(R_CALC, "zlib 壓縮結果跟上一次不同（種子 %u）", seed);
			break;
		}
		dlen = n;
		if (uncompress(dst, &dlen, cmp, clen) != Z_OK || dlen != n || memcmp(src, dst, n)) {
			fail(R_CALC, "zlib 壓縮再解壓後內容不符（種子 %u）", seed);
			break;
		}
		__sync_fetch_and_add(&g_zlib_kb, (unsigned long)(n / 1024));
	}
out:
	free(src);
	free(cmp);
	free(dst);
	return NULL;
}

/* ---------- 子程序 ---------- */
static void child_track(pid_t p, int on)
{
	int i;

	for (i = 0; i < CHILD_MAX; i++) {
		if (on && __sync_bool_compare_and_swap(&g_child[i], 0, p))
			return;
		if (!on && __sync_bool_compare_and_swap(&g_child[i], p, 0))
			return;
	}
}

static void child_kill_all(void)
{
	int i;

	for (i = 0; i < CHILD_MAX; i++)
		if (g_child[i] > 0)
			kill(g_child[i], SIGKILL);
}

/* 子程序被 SIGSEGV／SIGILL／SIGBUS／SIGFPE 殺掉：CPU 算錯的典型症狀 */
static int crash_sig(int st)
{
	return WIFSIGNALED(st) && (WTERMSIG(st) == SIGSEGV || WTERMSIG(st) == SIGILL ||
				   WTERMSIG(st) == SIGBUS || WTERMSIG(st) == SIGFPE);
}

static pid_t spawn(char *const argv[], int in_fd, int out_fd)
{
	/* fork 之後只能用 async-signal-safe 的呼叫（別的執行緒可能正拿著 malloc 的鎖），環境變數直接給 */
	static char *const envp[] = { "PATH=/sbin:/usr/sbin:/bin:/usr/bin", "HOME=/tmp",
				      "OPENSSL_CONF=/etc_ro/openssl.cnf", NULL };
	pid_t p = fork();

	if (p == 0) {
		int nul = open("/dev/null", O_RDWR), fd;

		dup2(in_fd >= 0 ? in_fd : nul, 0);
		dup2(out_fd >= 0 ? out_fd : nul, 1);
		dup2(nul, 2);
		/* 其他管線（含自己輸入的寫入端）一律關掉，不然讀不到檔尾 */
		for (fd = 3; fd < 1024; fd++)
			close(fd);
		execve(argv[0], argv, envp);
		_exit(127);
	}
	if (p > 0)
		child_track(p, 1);
	return p;
}

static int reap(pid_t p, int *st, double timeout)
{
	double t0 = now_s();

	while (waitpid(p, st, WNOHANG) == 0) {
		if (now_s() - t0 > timeout) {
			kill(p, SIGKILL);
			waitpid(p, st, 0);
			child_track(p, 0);
			return -1;
		}
		usleep(100000);
	}
	child_track(p, 0);
	return 0;
}

static const char *coremark_bin(void)
{
	return access("/usr/bin/coremark", X_OK) == 0 ? "/usr/bin/coremark" : NULL;
}

static void cm_body(void)
{
	char *argv[] = { (char *)coremark_bin(), NULL };
	char out[8192];
	size_t n = 0;
	ssize_t r;
	int pfd[2], st = 0;
	pid_t p;

	if (!argv[0] || pipe(pfd) < 0) {
		g_cm_skip++;
		return;
	}
	p = spawn(argv, -1, pfd[1]);
	close(pfd[1]);
	if (p < 0) {
		close(pfd[0]);
		g_cm_skip++;
		return;
	}
	while (n < sizeof(out) - 1 && (r = read(pfd[0], out + n, sizeof(out) - 1 - n)) > 0)
		n += r;
	out[n] = 0;
	close(pfd[0]);
	if (reap(p, &st, 120) < 0) {
		g_cm_skip++;
		return;
	}
	if (crash_sig(st))
		fail(R_SIG, "coremark 異常結束（訊號 %d）", WTERMSIG(st));
	else if (g_stop)
		;
	else if (strstr(out, "Correct operation validated"))
		g_cm_ok++;
	else if (strstr(out, "Errors detected") || strstr(out, "ERROR"))
		fail(R_CALC, "coremark 自己的驗算不符");
	else
		g_cm_skip++;
}

static void *th_coremark(void *arg)
{
	(void)arg;
	cm_body();
	g_cm_done = 1;
	return NULL;
}

/* ---------- 本機加密連線（openssl s_server／s_client，127.0.0.1） ---------- */
#define TLS_DIR "/tmp/tw_oc/tls"
static const char *ossl;
static int tls_ready;

static int tls_setup(void)
{
	char *a1[] = { (char *)ossl, "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes",
		       "-keyout", TLS_DIR "/k.pem", "-out", TLS_DIR "/c.pem", "-subj", "/CN=tw-octest", "-days", "3650", NULL };
	char *a2[] = { (char *)ossl, "req", "-x509", "-newkey", "rsa:2048", "-nodes",
		       "-keyout", TLS_DIR "/k.pem", "-out", TLS_DIR "/c.pem", "-subj", "/CN=tw-octest", "-days", "3650", NULL };
	int st;
	pid_t p;

	if (access(TLS_DIR "/c.pem", R_OK) == 0 && access(TLS_DIR "/k.pem", R_OK) == 0)
		return 1;
	mkdir("/tmp/tw_oc", 0755);
	mkdir(TLS_DIR, 0700);
	p = spawn(a1, -1, -1);
	if (p > 0 && reap(p, &st, 60) == 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0)
		return 1;
	p = spawn(a2, -1, -1);
	return p > 0 && reap(p, &st, 120) == 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

static void tls_body(void)
{
	static unsigned tls_round;
	char port[8], conn[32];
	char *as[] = { (char *)ossl, "s_server", "-quiet", "-naccept", "1", "-accept", port,
		       "-cert", TLS_DIR "/c.pem", "-key", TLS_DIR "/k.pem", NULL };
	char *ac[] = { (char *)ossl, "s_client", "-nocommands", "-connect", conn, NULL };
	int sin[2] = { -1, -1 }, sout[2] = { -1, -1 }, cin[2] = { -1, -1 }, st;
	uint8_t gen[4096], rb[8192], hs[32], hr[32];
	struct sha256 ss, sr;
	size_t sent = 0, recvd = 0, gl = 0, gp = 0;
	uint32_t x;
	pid_t ps = -1, pc = -1;
	double t0;
	int done_w = 0, ok = 0;

	if (!tls_ready) {
		g_tls_skip++;
		return;
	}
	tls_round++;
	x = 0x1234567u * tls_round + 99;
	snprintf(port, sizeof(port), "%d", 40000 + (getpid() + tls_round) % 20000);
	snprintf(conn, sizeof(conn), "127.0.0.1:%s", port);
	if (pipe(sin) < 0 || pipe(sout) < 0 || pipe(cin) < 0)
		goto out;
	/* s_server 的輸入一直開著（讀到檔尾會出問題），收到的資料從它的輸出讀回來 */
	ps = spawn(as, sin[0], sout[1]);
	close(sin[0]); sin[0] = -1;
	close(sout[1]); sout[1] = -1;
	if (ps < 0)
		goto out;
	sleep(1);
	pc = spawn(ac, cin[0], -1);
	close(cin[0]); cin[0] = -1;
	if (pc < 0)
		goto out;
	fcntl(cin[1], F_SETFL, O_NONBLOCK);
	fcntl(sout[0], F_SETFL, O_NONBLOCK);
	sha_init(&ss);
	sha_init(&sr);
	t0 = now_s();
	while (!g_stop && now_s() - t0 < 120) {
		struct pollfd pf[2];
		int n = 0;

		memset(pf, 0, sizeof(pf));
		ssize_t r;

		pf[n].fd = sout[0]; pf[n].events = POLLIN; n++;
		if (!done_w) { pf[n].fd = cin[1]; pf[n].events = POLLOUT; n++; }
		if (poll(pf, n, 1000) < 0 && errno != EINTR)
			break;
		if (pf[0].revents) {
			r = read(sout[0], rb, sizeof(rb));
			if (r > 0) {
				sha_update(&sr, rb, r);
				recvd += r;
			} else if (r == 0 || errno != EAGAIN)
				break;		/* s_server 結束（收到 close_notify） */
		}
		if (!done_w && n > 1 && pf[1].revents) {
			if (gp == gl) {
				/* 只用 0-9a-f 與換行：s_client 不會把開頭的 Q、R、k 當成指令 */
				static const char hx[] = "0123456789abcdef";
				size_t i;

				for (gl = 0, i = 0; i < 64; i++) {
					int j;

					x ^= x << 13; x ^= x >> 17; x ^= x << 5;
					for (j = 0; j < 8; j++)
						gen[gl++] = hx[(x >> (j * 4)) & 15];
					if (i % 8 == 7)
						gen[gl++] = '\n';
				}
				gp = 0;
			}
			r = write(cin[1], gen + gp, gl - gp);
			if (r > 0) {
				sha_update(&ss, gen + gp, r);
				gp += r;
				sent += r;
				if (sent >= NET_BYTES && gp == gl) {
					close(cin[1]);	/* s_client 讀到檔尾就送 close_notify 結束 */
					cin[1] = -1;
					done_w = 1;
				}
			} else if (r < 0 && errno != EAGAIN)
				break;
		}
	}
	sha_final(&ss, hs);
	sha_final(&sr, hr);
	ok = done_w && recvd == sent && memcmp(hs, hr, 32) == 0;
out:
	if (cin[1] >= 0) close(cin[1]);
	if (cin[0] >= 0) close(cin[0]);
	if (sout[0] >= 0) close(sout[0]);
	if (sout[1] >= 0) close(sout[1]);
	if (sin[1] >= 0) close(sin[1]);
	if (sin[0] >= 0) close(sin[0]);
	if (pc > 0) {
		if (reap(pc, &st, 10) == 0 && crash_sig(st))
			fail(R_SIG, "openssl s_client 異常結束（訊號 %d）", WTERMSIG(st));
	}
	if (ps > 0) {
		if (reap(ps, &st, 10) == 0 && crash_sig(st))
			fail(R_SIG, "openssl s_server 異常結束（訊號 %d）", WTERMSIG(st));
	}
	if (g_stop)
		return;
	if (ok) {
		g_tls_ok++;
		__sync_fetch_and_add(&g_tls_kb, (unsigned long)(sent / 1024));
	} else if (recvd == 0 || !done_w) {
		/* 連不上、逾時：不是內容錯，當成這一輪沒做（連續 3 次就不再做） */
		g_tls_skip++;
		if (g_tls_skip >= 3 && g_tls_ok == 0)
			tls_ready = 0;
	} else
		fail(R_NET, "本機加密連線兩端內容不符（送出 %zu、收到 %zu 位元組%s）", sent, recvd,
		     recvd == sent ? "，SHA-256 不同" : "");
}

static void *th_tls(void *arg)
{
	(void)arg;
	tls_body();
	g_tls_done = 1;
	return NULL;
}

/* ---------- 主程式 ---------- */
static void on_sig(int s)
{
	(void)s;
	g_stop = 1;
}

static size_t mem_avail(void)
{
	char line[128];
	unsigned long kb = 0;
	FILE *fp = fopen("/proc/meminfo", "r");

	if (!fp)
		return 0;
	while (fgets(line, sizeof(line), fp))
		if (sscanf(line, "MemAvailable: %lu kB", &kb) == 1)
			break;
	fclose(fp);
	return (size_t)kb * 1024;
}

static const char *status_path;
static double g_t0, g_total;
static double g_perf_ratio = -1;

static void write_status(int final)
{
	char tmp[160];
	FILE *fp;
	double el = now_s() - g_t0;

	if (!status_path)
		return;
	snprintf(tmp, sizeof(tmp), "%s.tmp", status_path);
	if (!(fp = fopen(tmp, "w")))
		return;
	pthread_mutex_lock(&g_mu);
	fprintf(fp, "{\"phase\":\"%s\",\"elapsed\":%d,\"total\":%d,\"done\":%s,\"result\":\"%s\",\"detail\":\"",
		final ? "done" : g_phase, (int)el, (int)g_total, final ? "true" : "false", r_name[g_result]);
	{
		const char *p;

		for (p = g_detail; *p; p++) {
			if (*p == '"' || *p == '\\')
				fputc('\\', fp);
			if ((unsigned char)*p >= 0x20)
				fputc(*p, fp);
		}
	}
	pthread_mutex_unlock(&g_mu);
	fprintf(fp, "\",\"rounds\":%lu,\"mb\":{\"hash\":%lu,\"mem\":%lu,\"zlib\":%lu,\"tls\":%lu},"
		"\"tls_ok\":%lu,\"tls_skip\":%lu,\"coremark_ok\":%lu,\"coremark_skip\":%lu,\"perf_ratio\":%.3f,\"mem_mb\":%zu}\n",
		g_rounds, g_hash_kb >> 10, g_mem_kb >> 10, g_zlib_kb >> 10, g_tls_kb >> 10,
		g_tls_ok, g_tls_skip, g_cm_ok, g_cm_skip, g_perf_ratio, g_mem_size >> 20);
	fclose(fp);
	rename(tmp, status_path);
}

static int cmp_d(const void *a, const void *b)
{
	double x = *(const double *)a, y = *(const double *)b;

	return x < y ? -1 : x > y;
}

int main(int argc, char **argv)
{
	enum { M_NONE, M_BG, M_QUICK, M_CAL } mode = M_NONE;
	double warm = 180, dur = 600, inject = -1, last_status = 0, seg_t0 = 0;
	unsigned long seg_h0 = 0;
	double ratios[256];
	int nratio = 0, nthreads = 4, freq = 0, i, cm_running = 0, tls_running = 0;
	long bpm = 0;
	pthread_t th[4], tcm, ttls;
	FILE *fp;

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--bg")) mode = M_BG;
		else if (!strcmp(argv[i], "--quick")) mode = M_QUICK;
		else if (!strcmp(argv[i], "--cal")) mode = M_CAL;
		else if (!strcmp(argv[i], "--warmup") && i + 1 < argc) warm = atof(argv[++i]);
		else if (!strcmp(argv[i], "--duration") && i + 1 < argc) dur = atof(argv[++i]);
		else if (!strcmp(argv[i], "--freq") && i + 1 < argc) freq = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--bpm") && i + 1 < argc) bpm = atol(argv[++i]);
		else if (!strcmp(argv[i], "--status") && i + 1 < argc) status_path = argv[++i];
		else if (!strcmp(argv[i], "--inject-calc") && i + 1 < argc) inject = atof(argv[++i]);
		else {
			fprintf(stderr, "用法：tw-octest --bg | --quick | --cal --warmup 秒 --duration 秒 --freq MHz [--bpm N] [--status 檔] [--inject-calc 秒]\n");
			return R_SETUP;
		}
	}
	if (mode == M_NONE) {
		fprintf(stderr, "要指定 --bg、--quick 或 --cal\n");
		return R_SETUP;
	}

	/* 低優先權：之後建立的執行緒與子程序都繼承 nice 19 */
	setpriority(PRIO_PROCESS, 0, 19);
	if ((fp = fopen("/proc/self/oom_score_adj", "w"))) {
		fputs("1000", fp);
		fclose(fp);
	}
	signal(SIGTERM, on_sig);
	signal(SIGINT, on_sig);
	signal(SIGHUP, on_sig);
	signal(SIGPIPE, SIG_IGN);

	crc_init();
	if (!self_test()) {
		printf("result=calc\ndetail=標準測試向量（SHA-256 abc、CRC-32 123456789）就算錯了\nhash_bps=0\n");
		return R_CALC;
	}

	if (mode == M_BG) { g_total = 4; nthreads = 2; }
	else if (mode == M_QUICK) g_total = 15;
	else g_total = warm + dur;

	/* 記憶體複製的緩衝區：比 L2（256 KB）大得多；校準時用可用記憶體的 1/4，4～64 MB */
	g_mem_size = mem_avail() / 4;
	if (mode == M_BG) g_mem_size = 2u << 20;
	else if (mode == M_QUICK && g_mem_size > (8u << 20)) g_mem_size = 8u << 20;
	if (g_mem_size > (64u << 20)) g_mem_size = 64u << 20;
	if (g_mem_size < (4u << 20)) g_mem_size = mode == M_BG ? (2u << 20) : (4u << 20);

	if (mode == M_CAL) {
		ossl = access("/usr/bin/openssl", X_OK) == 0 ? "/usr/bin/openssl" :
		       access("/bin/openssl", X_OK) == 0 ? "/bin/openssl" : NULL;
		tls_ready = ossl && tls_setup();
	}

	g_t0 = now_s();
	snprintf(g_phase, sizeof(g_phase), "%s", mode == M_CAL ? "warmup" : "load");
	pthread_create(&th[0], NULL, th_hash, (void *)(intptr_t)0);
	pthread_create(&th[1], NULL, th_mem, NULL);
	if (nthreads > 2) {
		pthread_create(&th[2], NULL, th_zlib, NULL);
		pthread_create(&th[3], NULL, th_hash, (void *)(intptr_t)1);
	}
	seg_t0 = now_s();

	while (!g_stop) {
		double t = now_s() - g_t0;
		const char *ph = "load";
		int pure = 1;	/* 這段只有四個工作執行緒（量效能用） */

		if (t >= g_total)
			break;
		if (inject >= 0 && t >= inject)
			fail(R_CALC, "故障注入：測試用參數強制回報計算錯誤");

		g_pause = 0;
		if (mode == M_QUICK) {
			if (t >= 10) { ph = "toggle"; g_pause = ((int)t) & 1; pure = 0; }
		} else if (mode == M_CAL) {
			if (t < warm) {
				ph = "warmup";
				/* 熱機時也跑一次 coremark（開頭就讓晶片熱起來） */
				if (t > 5 && t < 6 && !cm_running) { g_cm_done = 0; pthread_create(&tcm, NULL, th_coremark, NULL); cm_running = 1; }
			} else {
				double c = (double)((long)(t - warm) % 150) + (t - warm - (long)(t - warm));

				/* 每 150 秒：0～60 純負載（量效能）、60～90 加上 coremark 與本機加密、90～120 全部閒置、120～150 每秒切換 */
				if (c < 60) ph = "load";
				else if (c < 90) {
					ph = "mixed";
					pure = 0;
					if (!cm_running && c < 61) { g_cm_done = 0; pthread_create(&tcm, NULL, th_coremark, NULL); cm_running = 1; }
					if (!tls_running && c < 61) { g_tls_done = 0; pthread_create(&ttls, NULL, th_tls, NULL); tls_running = 1; }
				} else if (c < 120) { ph = "idle"; g_pause = 1; pure = 0; }
				else { ph = "toggle"; g_pause = ((int)c) & 1; pure = 0; }
			}
		}
		if (cm_running || tls_running)
			pure = 0;
		if (strcmp(ph, g_phase)) {
			pthread_mutex_lock(&g_mu);
			snprintf(g_phase, sizeof(g_phase), "%s", ph);
			pthread_mutex_unlock(&g_mu);
		}

		/* 效能：純負載的段落每 10 秒取一個樣本（熱機的前 30 秒不算） */
		if (!pure || (mode == M_CAL && t < 30)) {
			seg_t0 = now_s();
			seg_h0 = g_hash_kb;
		} else if (now_s() - seg_t0 >= 10) {
			double rate = (g_hash_kb - seg_h0) * 1024.0 / (now_s() - seg_t0);

			if (bpm > 0 && freq > 0 && nratio < 256) {
				ratios[nratio++] = rate / ((double)bpm * freq);
				g_perf_ratio = ratios[nratio - 1];
			}
			if (mode == M_QUICK && nratio < 256)
				ratios[nratio++] = rate;
			seg_t0 = now_s();
			seg_h0 = g_hash_kb;
		}

		/* 子執行緒做完了就收回 */
		if (cm_running && g_cm_done) { pthread_join(tcm, NULL); cm_running = 0; }
		if (tls_running && g_tls_done) { pthread_join(ttls, NULL); tls_running = 0; }
		g_rounds = (unsigned long)(t / 150);

		if (now_s() - last_status >= 2) {
			write_status(0);
			last_status = now_s();
		}
		usleep(250000);
	}
	g_stop = 1;
	g_pause = 0;
	child_kill_all();
	for (i = 0; i < nthreads; i++)
		pthread_join(th[i], NULL);
	if (cm_running) pthread_join(tcm, NULL);
	if (tls_running) pthread_join(ttls, NULL);

	/* 效能：中位數超出 0.5～1.6 倍才算異常（背景負載、熱機都會讓單一樣本偏差） */
	if (g_result == R_PASS && mode == M_CAL && nratio >= 3) {
		double med;

		qsort(ratios, nratio, sizeof(double), cmp_d);
		med = ratios[nratio / 2];
		g_perf_ratio = med;
		if (med < 0.5 || med > 1.6)
			fail(R_PERF, "效能異常：整數雜湊速度是預期的 %.2f 倍（時脈或計時可能不對）", med);
	}
	write_status(1);

	{
		double hb = 0;

		if (mode == M_QUICK && nratio > 0) {
			qsort(ratios, nratio, sizeof(double), cmp_d);
			hb = ratios[nratio / 2];
		} else if (now_s() - g_t0 > 0)
			hb = g_hash_kb * 1024.0 / (now_s() - g_t0);
		printf("result=%s\ndetail=%s\nhash_bps=%.0f\nperf_ratio=%.3f\n", r_name[g_result],
		       g_detail[0] ? g_detail : "全部通過", hb, g_perf_ratio);
	}
	return g_result;
}
