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
	return sink == 42 ? 1 : 0;
}
