/* padavan-tw：多台 AP 的 Wi-Fi 同步與統一管理（tw_sync.c；設計 docs/MULTI-AP.md 第 4 節） */
#ifndef TW_SYNC_H
#define TW_SYNC_H

#ifndef TWR_TEST
#define TWS_CMD_FILE	"/tmp/tw-sync.cmd"
#define TWS_PUSH_FILE	"/tmp/tw-sync.push"
#else
#define TWS_CMD_FILE	"tw-sync.cmd"
#define TWS_PUSH_FILE	"tw-sync.push"
#endif

/* 給 tw-roamd：同一個 socket、同一個迴圈 */
void tw_sync_init(const unsigned char *node);
void tw_sync_step(int s, const char *bcast, long now);
int  tw_sync_recv(int s, char *msg, const struct sockaddr_in *from, long now);	/* 1＝是同步訊息，已處理 */
int  tw_sync_flags(long now, int src, int pairing);
void tw_sync_json(FILE *fp, long now);

/* 給 rc：Wi-Fi 要用新設定重新啟動之前，先把新設定送給其他 AP（最多等 5 秒） */
void tw_sync_before_wifi(void);

/* tw-roamd 提供 */
void twr_note(const char *msg);

#endif
