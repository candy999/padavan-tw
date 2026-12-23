/*
 * padavan-tw：多台 AP 同步用的小型加密工具（只給 tw_sync.c 用，全部是 static）
 *
 * 只靠 SHA-256：HMAC 簽章、PBKDF2 由 Wi-Fi 密碼導出金鑰、HMAC 計數器模式當串流加密（先加密再簽章）。
 * 不連 libcrypto：rc 是一個檔當很多常駐程式用，連進去每個行程都要多佔記憶體。
 * 測試向量在 tests/tw-sync-host-test.sh。
 */
#ifndef TW_CRYPT_H
#define TW_CRYPT_H

#include <stdint.h>
#include <string.h>

struct twc_sha { uint32_t h[8]; uint64_t n; unsigned char b[64]; };

static void
twc_block(uint32_t *h, const unsigned char *p)
{
	static const uint32_t k[64] = {
		0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
		0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
		0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
		0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
		0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
		0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
		0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
		0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
	uint32_t w[64], v[8], t1, t2;
	int i;

#define TWC_R(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
	for (i = 0; i < 16; i++)
		w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
	for (; i < 64; i++)
		w[i] = w[i - 16] + w[i - 7] + (TWC_R(w[i - 15], 7) ^ TWC_R(w[i - 15], 18) ^ (w[i - 15] >> 3)) +
		       (TWC_R(w[i - 2], 17) ^ TWC_R(w[i - 2], 19) ^ (w[i - 2] >> 10));
	memcpy(v, h, sizeof(v));
	for (i = 0; i < 64; i++) {
		t1 = v[7] + (TWC_R(v[4], 6) ^ TWC_R(v[4], 11) ^ TWC_R(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
		t2 = (TWC_R(v[0], 2) ^ TWC_R(v[0], 13) ^ TWC_R(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
		v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + t1;
		v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = t1 + t2;
	}
	for (i = 0; i < 8; i++)
		h[i] += v[i];
#undef TWC_R
}

static void
twc_init(struct twc_sha *s)
{
	static const uint32_t iv[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
	memcpy(s->h, iv, sizeof(iv));
	s->n = 0;
}

static void
twc_add(struct twc_sha *s, const void *d, size_t len)
{
	const unsigned char *p = d;

	while (len) {
		size_t o = s->n & 63, c = 64 - o < len ? 64 - o : len;
		memcpy(s->b + o, p, c);
		s->n += c; p += c; len -= c;
		if (!(s->n & 63))
			twc_block(s->h, s->b);
	}
}

static void
twc_end(struct twc_sha *s, unsigned char *out)
{
	uint64_t bits = s->n * 8;
	unsigned char l[8], z = 0x80;
	int i;

	twc_add(s, &z, 1);
	for (z = 0; (s->n & 63) != 56; )
		twc_add(s, &z, 1);
	for (i = 0; i < 8; i++)
		l[i] = bits >> (56 - i * 8);
	twc_add(s, l, 8);
	for (i = 0; i < 32; i++)
		out[i] = s->h[i / 4] >> (24 - (i & 3) * 8);
}

struct twc_mac { struct twc_sha in, out; };

static void
twc_mac_key(struct twc_mac *m, const void *key, size_t klen)
{
	unsigned char k[64], x[64];
	int i;

	memset(k, 0, sizeof(k));
	if (klen > 64) {
		twc_init(&m->in);
		twc_add(&m->in, key, klen);
		twc_end(&m->in, k);
	} else
		memcpy(k, key, klen);
	for (i = 0; i < 64; i++)
		x[i] = k[i] ^ 0x36;
	twc_init(&m->in);
	twc_add(&m->in, x, 64);
	for (i = 0; i < 64; i++)
		x[i] = k[i] ^ 0x5c;
	twc_init(&m->out);
	twc_add(&m->out, x, 64);
}

/* a、b 兩段接起來算（b 可以是空的） */
static void
twc_mac_do(const struct twc_mac *m, const void *a, size_t al, const void *b, size_t bl, unsigned char *out)
{
	struct twc_sha s = m->in;
	unsigned char t[32];

	twc_add(&s, a, al);
	if (bl)
		twc_add(&s, b, bl);
	twc_end(&s, t);
	s = m->out;
	twc_add(&s, t, 32);
	twc_end(&s, out);
}

static void
twc_hmac(const void *key, size_t kl, const void *d, size_t dl, unsigned char *out)
{
	struct twc_mac m;

	twc_mac_key(&m, key, kl);
	twc_mac_do(&m, d, dl, NULL, 0, out);
}

/* PBKDF2-HMAC-SHA256，只取一塊（32 bytes） */
static void
twc_pbkdf2(const char *pw, const void *salt, size_t sl, int iter, unsigned char *out)
{
	static const unsigned char one[4] = { 0, 0, 0, 1 };
	struct twc_mac m;
	unsigned char u[32];
	int i, j;

	twc_mac_key(&m, pw, strlen(pw));
	twc_mac_do(&m, salt, sl, one, 4, u);
	memcpy(out, u, 32);
	for (i = 1; i < iter; i++) {
		twc_mac_do(&m, u, 32, NULL, 0, u);
		for (j = 0; j < 32; j++)
			out[j] ^= u[j];
	}
}

/* 串流加解密：第 i 塊金鑰流 = HMAC(金鑰, 隨機數 || i) */
static void
twc_xor(const unsigned char *key, const unsigned char *nonce16, unsigned char *d, size_t len)
{
	struct twc_mac m;
	unsigned char ks[32], c[4];
	size_t i;

	twc_mac_key(&m, key, 32);
	for (i = 0; i < len; i++) {
		if (!(i & 31)) {
			uint32_t n = i >> 5;
			c[0] = n >> 24; c[1] = n >> 16; c[2] = n >> 8; c[3] = n;
			twc_mac_do(&m, nonce16, 16, c, 4, ks);
		}
		d[i] ^= ks[i & 31];
	}
}

static int
twc_same(const unsigned char *a, const unsigned char *b, size_t n)
{
	unsigned char d = 0;

	while (n--)
		d |= *a++ ^ *b++;
	return d == 0;
}

static void
twc_hex(const unsigned char *d, size_t n, char *out)
{
	static const char x[] = "0123456789abcdef";

	while (n--) {
		*out++ = x[*d >> 4];
		*out++ = x[*d++ & 15];
	}
	*out = 0;
}

/* 十六進位字串 → 位元組，回傳長度；格式不對或放不下回 -1 */
static int
twc_unhex(const char *s, unsigned char *out, int cap)
{
	int n = 0, i, v;

	for (; *s; s += 2, n++) {
		if (n >= cap || !s[1])
			return -1;
		for (i = v = 0; i < 2; i++) {
			char c = s[i];
			v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 1000);
		}
		if (v > 255)
			return -1;
		out[n] = v;
	}
	return n;
}

#endif
