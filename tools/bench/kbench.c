/*
 * kbench：比較兩個核心（4.4／5.10）在同一台路由器上各條路徑的成本（padavan-tw，2026-12-17）
 *
 * 起因：CR6608 上黑潮 DNS 在 5.10 每筆查詢花的 CPU 比 4.4 多，核心設定逐項比對都一樣，
 * 兩版的時鐘來源也都是 GIC。這支程式直接量：
 *   1. libc 的 clock_gettime（musl 有沒有走 vDSO；musl 1.2 在 4.4 上可能先試 clock_gettime64 失敗再退回）
 *   2. 32 位元系統呼叫 clock_gettime（兩個核心都有）
 *   3. 直接呼叫 vDSO 的 __vdso_clock_gettime（32 位元）與 __vdso_clock_gettime64（5.10 才有）
 *   4. 最便宜的系統呼叫 getppid（系統呼叫進出本身的成本）
 *   5. 本機 UDP 一來一回 sendto＋recvfrom（網路堆疊每個封包的成本，DNS 就是走這條）
 *   6. epoll_wait（逾時 0）
 *   7. 純使用者空間：整數運算、1 MB 記憶體複製、16 MB／64 KB 隨機指標追逐（看使用者程式在兩版跑得一不一樣快）
 * 用法：kbench [倍數]，預設 1；每項印出每次幾奈秒。只讀、不寫任何檔案，跑完就結束。
 * 由 .github/workflows/bench-tools.yml 用 mipsel-linux-musl 靜態編譯。
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <elf.h>
#include <sys/auxv.h>
#include <sys/syscall.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <arpa/inet.h>

/* 舊的 32 位元時間結構：32 位元 clock_gettime 系統呼叫與 __vdso_clock_gettime 用這個；
 * musl 1.2 起 struct timespec 的秒數是 64 位元，不能直接交給它們 */
struct ts32 { int32_t sec, nsec; };
struct ts64 { int64_t sec; int32_t nsec, pad; };

#ifndef SYS_clock_gettime32
#define SYS_clock_gettime32 SYS_clock_gettime	/* musl 1.2 以前叫這個名字，號碼一樣 */
#endif

static uint64_t now_ns(void)	/* 計時一律用 32 位元系統呼叫，不受受測對象影響 */
{
	struct ts32 t;
	syscall(SYS_clock_gettime32, CLOCK_MONOTONIC, &t);
	return (uint64_t)(uint32_t)t.sec * 1000000000ull + (uint32_t)t.nsec;
}

/* 在 vDSO 的 ELF 動態符號表找符號（32 位元 ELF、DT_HASH） */
static void *vdso_sym(const char *want, unsigned long *base_out)
{
	unsigned long base = getauxval(AT_SYSINFO_EHDR);
	if (base_out) *base_out = base;
	if (!base)
		return NULL;
	Elf32_Ehdr *eh = (Elf32_Ehdr *)base;
	Elf32_Phdr *ph = (Elf32_Phdr *)(base + eh->e_phoff);
	unsigned long load_off = 0;
	int have_load = 0, i;
	Elf32_Dyn *dyn = NULL;
	for (i = 0; i < eh->e_phnum; i++) {
		if (ph[i].p_type == PT_LOAD && !have_load) {
			load_off = base + ph[i].p_offset - ph[i].p_vaddr;
			have_load = 1;
		} else if (ph[i].p_type == PT_DYNAMIC)
			dyn = (Elf32_Dyn *)(base + ph[i].p_offset);
	}
	if (!dyn)
		return NULL;
	Elf32_Sym *symtab = NULL; const char *strtab = NULL; Elf32_Word *hash = NULL;
	for (; dyn->d_tag != DT_NULL; dyn++) {
		if (dyn->d_tag == DT_SYMTAB) symtab = (Elf32_Sym *)(load_off + dyn->d_un.d_ptr);
		else if (dyn->d_tag == DT_STRTAB) strtab = (const char *)(load_off + dyn->d_un.d_ptr);
		else if (dyn->d_tag == DT_HASH) hash = (Elf32_Word *)(load_off + dyn->d_un.d_ptr);
	}
	if (!symtab || !strtab || !hash)
		return NULL;
	for (i = 0; i < (int)hash[1]; i++)	/* hash[1]＝符號數 */
		if (symtab[i].st_shndx != SHN_UNDEF && symtab[i].st_value &&
		    !strcmp(strtab + symtab[i].st_name, want))
			return (void *)(load_off + symtab[i].st_value);
	return NULL;
}

static void report(const char *name, uint64_t ns, long n)
{
	printf("%-36s %8.1f ns/次（%ld 次）\n", name, (double)ns / n, n);
}

static long long diff_ns(int64_t s1, int32_t n1, int64_t s2, int32_t n2)
{
	return (long long)(s2 - s1) * 1000000000ll + (n2 - n1);
}

int main(int argc, char **argv)
{
	long k = argc > 1 ? atol(argv[1]) : 1, n, i;
	struct timespec ts;
	struct ts32 a32, b32;
	struct ts64 a64;
	uint64_t t;
	volatile long sink = 0;
	if (k < 1) k = 1;

	{
		FILE *f = fopen("/proc/sys/kernel/osrelease", "r");
		char rel[64] = "?", cs[32] = "?";
		if (f) { if (fgets(rel, sizeof rel, f)) rel[strcspn(rel, "\n")] = 0; fclose(f); }
		f = fopen("/sys/devices/system/clocksource/clocksource0/current_clocksource", "r");
		if (f) { if (fgets(cs, sizeof cs, f)) cs[strcspn(cs, "\n")] = 0; fclose(f); }
		printf("核心 %s，時鐘來源 %s，time_t %d 位元組\n", rel, cs, (int)sizeof(time_t));
	}

	n = 1000000 * k;
	t = now_ns();
	for (i = 0; i < n; i++) { clock_gettime(CLOCK_MONOTONIC, &ts); sink += ts.tv_nsec; }
	report("libc clock_gettime(MONOTONIC)", now_ns() - t, n);

	t = now_ns();
	for (i = 0; i < n; i++) { syscall(SYS_clock_gettime32, CLOCK_MONOTONIC, &a32); sink += a32.nsec; }
	report("32 位元系統呼叫 clock_gettime", now_ns() - t, n);

	unsigned long vbase;
	int (*v32)(clockid_t, struct ts32 *) = (int (*)(clockid_t, struct ts32 *))vdso_sym("__vdso_clock_gettime", &vbase);
	int (*v64)(clockid_t, struct ts64 *) = (int (*)(clockid_t, struct ts64 *))vdso_sym("__vdso_clock_gettime64", NULL);
	printf("vDSO 在 0x%lx：__vdso_clock_gettime %s、__vdso_clock_gettime64 %s\n",
	       vbase, v32 ? "有" : "沒有", v64 ? "有" : "沒有");
	if (v32) {
		/* 先驗證 vDSO 的時間跟系統呼叫差不多；vDSO 讀不了時鐘時會自己退回系統呼叫，速度就跟系統呼叫一樣 */
		int r = v32(CLOCK_MONOTONIC, &a32);
		syscall(SYS_clock_gettime32, CLOCK_MONOTONIC, &b32);
		printf("  __vdso_clock_gettime 回傳 %d，跟系統呼叫差 %lld ns\n", r, diff_ns(a32.sec, a32.nsec, b32.sec, b32.nsec));
		t = now_ns();
		for (i = 0; i < n; i++) { v32(CLOCK_MONOTONIC, &a32); sink += a32.nsec; }
		report("直接呼叫 __vdso_clock_gettime", now_ns() - t, n);
	}
	if (v64) {
		int r = v64(CLOCK_MONOTONIC, &a64);
		syscall(SYS_clock_gettime32, CLOCK_MONOTONIC, &b32);
		printf("  __vdso_clock_gettime64 回傳 %d，跟系統呼叫差 %lld ns\n", r, diff_ns(a64.sec, a64.nsec, b32.sec, b32.nsec));
		t = now_ns();
		for (i = 0; i < n; i++) { v64(CLOCK_MONOTONIC, &a64); sink += a64.nsec; }
		report("直接呼叫 __vdso_clock_gettime64", now_ns() - t, n);
	}

	t = now_ns();
	for (i = 0; i < n; i++) sink += syscall(SYS_getppid);
	report("系統呼叫 getppid", now_ns() - t, n);

	/* 本機 UDP 一來一回：a 送給 b、b 收；再 b 送給 a、a 收 */
	int sa_fd = socket(AF_INET, SOCK_DGRAM, 0), sb_fd = socket(AF_INET, SOCK_DGRAM, 0);
	struct sockaddr_in lo = { .sin_family = AF_INET }, pa, pb, from;
	socklen_t l;
	lo.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (sa_fd >= 0 && sb_fd >= 0 && !bind(sa_fd, (struct sockaddr *)&lo, sizeof lo) && !bind(sb_fd, (struct sockaddr *)&lo, sizeof lo)) {
		l = sizeof pa; getsockname(sa_fd, (struct sockaddr *)&pa, &l);
		l = sizeof pb; getsockname(sb_fd, (struct sockaddr *)&pb, &l);
		char buf[64] = "kbench-dns-size-payload-0123456789abcdef";	/* 約一筆 DNS 查詢大小 */
		long m = 100000 * k;
		t = now_ns();
		for (i = 0; i < m; i++) {
			sendto(sa_fd, buf, 48, 0, (struct sockaddr *)&pb, sizeof pb);
			l = sizeof from; recvfrom(sb_fd, buf, sizeof buf, 0, (struct sockaddr *)&from, &l);
			sendto(sb_fd, buf, 48, 0, (struct sockaddr *)&pa, sizeof pa);
			l = sizeof from; recvfrom(sa_fd, buf, sizeof buf, 0, (struct sockaddr *)&from, &l);
		}
		report("本機 UDP 一來一回（2 送 2 收）", now_ns() - t, m);

		int ep = epoll_create1(0);
		struct epoll_event ev = { .events = EPOLLIN }, out[4];
		if (ep >= 0 && !epoll_ctl(ep, EPOLL_CTL_ADD, sa_fd, &ev)) {
			t = now_ns();
			for (i = 0; i < n; i++) sink += epoll_wait(ep, out, 4, 0);
			report("epoll_wait（逾時 0）", now_ns() - t, n);
		}
	} else {
		printf("本機 UDP 測不了（socket／bind 失敗）\n");
	}

	/*
	 * 純使用者空間（2026-12-17 加）：5.10 上黑潮每筆查詢 88% 是使用者時間，要看同一支程式在兩個核心上
	 * 跑得一不一樣快。核心不同會影響的是記憶體與快取：頁面的快取屬性、TLB 處理、快取一致性。
	 */
	{
		/* 1. 只用暫存器的整數運算（xorshift），不碰記憶體：兩版應該一樣，不一樣就是 CPU 時脈或排程 */
		uint32_t x = 2463534242u;
		long m = 20000000 * k;
		t = now_ns();
		for (i = 0; i < m; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; }
		sink += x;
		report("整數運算（xorshift，只用暫存器）", now_ns() - t, m);

		/* 2. 1 MB 複製（超過 256 KB 的 L2），量 DRAM 頻寬 */
		size_t sz = 1 << 20;
		char *src = malloc(sz), *dst = malloc(sz);
		if (src && dst) {
			memset(src, 1, sz); memset(dst, 0, sz);	/* 先碰過每一頁，排除缺頁 */
			long r = 64 * k;
			t = now_ns();
			for (i = 0; i < r; i++) { memcpy(dst, src, sz); src[i & (sz - 1)] ^= dst[(i * 7) & (sz - 1)]; }
			uint64_t d = now_ns() - t;
			printf("%-36s %8.1f MB/s（%ld 次 1 MB）\n", "記憶體複製 memcpy 1 MB", (double)r * sz / 1048576.0 / (d / 1e9), r);
		}
		free(src); free(dst);

		/* 3. 16 MB 隨機指標追逐：每一步都是快取與 TLB 未命中，量記憶體延遲（含 TLB 重填） */
		size_t cnt = (16 << 20) / sizeof(uint32_t);
		uint32_t *chain = malloc(cnt * sizeof(uint32_t));
		if (chain) {
			for (size_t j = 0; j < cnt; j++) chain[j] = (uint32_t)j;
			uint32_t s = 88172645u;	/* Sattolo 洗牌：形成一個走完全部元素的單一循環 */
			for (size_t j = cnt - 1; j > 0; j--) {
				s ^= s << 13; s ^= s >> 17; s ^= s << 5;
				size_t r2 = s % j, tmp = chain[j]; chain[j] = chain[r2]; chain[r2] = (uint32_t)tmp;
			}
			long steps = 2000000 * k;
			uint32_t p = 0;
			t = now_ns();
			for (i = 0; i < steps; i++) p = chain[p];
			sink += p;
			report("16 MB 隨機指標追逐（快取＋TLB 未命中）", now_ns() - t, steps);

			/* 4. 同樣的追逐只在 64 KB 內（L1 32 KB／L2 256 KB 之間）：量 L2 命中延遲 */
			size_t small = (64 << 10) / sizeof(uint32_t);
			for (size_t j = 0; j < small; j++) chain[j] = (uint32_t)j;
			for (size_t j = small - 1; j > 0; j--) {
				s ^= s << 13; s ^= s >> 17; s ^= s << 5;
				size_t r2 = s % j, tmp = chain[j]; chain[j] = chain[r2]; chain[r2] = (uint32_t)tmp;
			}
			p = 0;
			t = now_ns();
			for (i = 0; i < steps; i++) p = chain[p];
			sink += p;
			report("64 KB 隨機指標追逐（L2 命中）", now_ns() - t, steps);
		}
		free(chain);
	}
	return sink == 42 ? 1 : 0;
}
