/* AB-SSL —— 加密状态账本（冻结接口，见 spec/09）
 *
 * 设计要点：
 *   * 每条记录 48 字节，含 prev_digest 构成哈希链；
 *   * digest = SHA-384(全部字段 + blob) 截断 16 字节，仅用于链完整性；
 *   * 早期缓冲（AB-SSL 就绪前）在 init 时并入，并标记来源，不伪造完整状态。
 */
#ifndef XINUX_ABSSL_H
#define XINUX_ABSSL_H
#include <xinux/types.h>
#include <xinux/error.h>
#include <xinux/domains.h>

typedef enum {
    XSSL_EV_BOOT          = 0x0001,
    XSSL_EV_DOMAIN_CREATE = 0x0002,
    XSSL_EV_DOMAIN_DEL    = 0x0003,
    XSSL_EV_CAP_GRANT     = 0x0004,
    XSSL_EV_CAP_REVOKE    = 0x0005,
    XSSL_EV_POLICY        = 0x0006,
    XSSL_EV_QUOTA         = 0x0007,
    XSSL_EV_ANOMALY       = 0x0008,
    XSSL_EV_RESOURCE      = 0x0009,
    XSSL_EV_SANDBOX       = 0x000A,
} xssl_event_t;

#define XSSL_REC_SIZE     48
#define XSSL_DIGEST_LEN   16
#define XSSL_MAX_RECORDS  2048
#define XSSL_BLOB_MAX     64

typedef struct {
    u32 seq;
    u16 event;
    u16 domain;
    u64 arg0;
    u64 arg1;
    u8  prev_digest[XSSL_DIGEST_LEN];
    u8  digest[XSSL_DIGEST_LEN];
    u64 ts_tick;
} __attribute__((packed)) xssl_rec_t;

/* 早期缓冲（Crypto 就绪前） */
xstatus_t xssl_early_init(void);

xstatus_t xssl_init(void);
xstatus_t xssl_record(xssl_event_t ev, u64 a0, u64 a1);
xstatus_t xssl_record_ex(xssl_event_t ev, const u8 *blob, u32 len);
xstatus_t xssl_verify(u32 from_seq, u32 to_seq);
u32       xssl_seq(void);
u32       xssl_pending_count(void);
u32       xssl_incomplete(void);
xstatus_t xssl_anchor(void);
xstatus_t xssl_check_rollback(u32 claimed_seq);
const xssl_rec_t *xssl_at(u32 idx);

#endif

/* 早期缓冲直接写入（AB-SSL 未接管前使用；接管后转发到正式账本） */
xstatus_t xssl_early_record(xssl_event_t ev, u64 a0, u64 a1);
