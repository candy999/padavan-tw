/*
 * padavan-tw：解析無線驅動 get_site_survey 的文字表（httpd 的搜尋頁、rc 的斷線備援共用）
 */
#ifndef _TW_SSURV_H_
#define _TW_SSURV_H_

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* 在表頭找完整的欄名（前後是行首／空白），回傳起始位置；找不到回傳 -1。prefix=1 時只比對開頭 */
static int
ssurv_col(const char *hdr, const char *name, int prefix)
{
	const char *p = hdr;
	size_t n = strlen(name);

	while ((p = strstr(p, name)) != NULL) {
		if ((p == hdr || p[-1] == ' ') &&
		    (prefix || p[n] == ' ' || p[n] == '\0' || p[n] == '\r'))
			return (int)(p - hdr);
		p += n;
	}
	return -1;
}

/* 表頭中位置 pos 之後的下一欄起點（找不到回傳 -1） */
static int
ssurv_next_col(const char *hdr, int pos)
{
	const char *p = hdr + pos;

	while (*p && *p != ' ')
		p++;
	while (*p == ' ')
		p++;
	return (*p && *p != '\r') ? (int)(p - hdr) : -1;
}

/* 取出 line[from, to) 並去掉前後空白；to < 0 表示到行尾 */
static void
ssurv_field(const char *line, int len, int from, int to, char *out, size_t outlen)
{
	int i, j;

	out[0] = '\0';
	if (from < 0 || from >= len)
		return;
	if (to < 0 || to > len)
		to = len;
	while (from < to && line[from] == ' ')
		from++;
	while (to > from && (line[to - 1] == ' ' || line[to - 1] == '\r'))
		to--;
	for (i = from, j = 0; i < to && j < (int)outlen - 1; i++, j++)
		out[j] = line[i];
	out[j] = '\0';
}

static int
ssurv_is_mac(const char *s)
{
	int i;

	if (strlen(s) != 17)
		return 0;
	for (i = 0; i < 17; i++) {
		if ((i % 3) == 2) {
			if (s[i] != ':')
				return 0;
		} else if (!isxdigit((unsigned char)s[i]))
			return 0;
	}
	return 1;
}

/* 驅動遇到非英數的名稱（中文…）會印成 0x 開頭的十六進位；還原成原本的位元組 */
static void
ssurv_unhex(char *s)
{
	size_t i, n = strlen(s);

	if (n < 4 || (n & 1) || s[0] != '0' || (s[1] != 'x' && s[1] != 'X'))
		return;
	for (i = 2; i < n; i++)
		if (!isxdigit((unsigned char)s[i]))
			return;
	for (i = 2; i < n; i += 2) {
		char h[3] = { s[i], s[i + 1], 0 };
		s[i / 2 - 1] = (char)strtol(h, NULL, 16);
	}
	s[n / 2 - 1] = 0;
}

/* 名稱欄寬 33，十六進位的中文名（6 個字以上）會更長，把後面的欄位往右擠。
 * 用 BSSID 找出這一行往右移了幾格；找不到 MAC 回 -1（這行不是資料） */
static int
ssurv_shift(const char *line, int len, int col_b)
{
	char b[24];
	int k;

	for (k = 0; k <= 40 && col_b + k + 17 <= len; k++) {
		memcpy(b, line + col_b + k, 17);
		b[17] = '\0';
		if (ssurv_is_mac(b))
			return k;
	}
	return -1;
}

#endif
