/* AB-SSL —— 加密状态账本实现
 *
 * 哈希链 + 单调序号 + 可信 checkpoint 锚点。
 * 只用于"发现篡改"，不宣称阻止物理层整体回滚；后者需要硬件单调计数器（G14）。
 */
#include <xinux/abssl.h>
#include <xinux/sha384.h>
#include <xinux/log.h>
#include <xinux/hal.h>

#define XSSL_EARLY_MAX 64

typedef struct {
    xssl_event_t ev;
    u64 a0, a1;
} xssl_early_t;

static xssl_early_t g_early[XSSL_EARLY_MAX];
static u32 g_early_n;
static bool_t g_early_incomplete;

static xssl_rec_t g_ledger[XSSL_MAX_RECORDS];
static u32 g_seq;              /* 下一条记录的序号（从 1 开始，0 表示"创世"） */
static u32 g_incomplete;
static u32 g_anchor_seq;
static u8  g_anchor_digest[XSSL_DIGEST_LEN];
static bool_t g_inited;

/* ---------------- 早期缓冲 ---------------- */

xstatus_t xssl_early_init(void)
{
    g_early_n = 0;
    g_early_incomplete = false;
    g_inited = false;
    return XOK;
}

xstatus_t xssl_early_record(xssl_event_t ev, u64 a0, u64 a1)
{
    if (g_inited) return xssl_record(ev, a0, a1);   /* 已接管则直接入账 */
    if (g_early_n >= XSSL_EARLY_MAX) {
        /* 缓冲溢出：标记审计不完整，绝不丢弃却宣称完整 */
        g_early_incomplete = true;
        return XE_NOSPC;
    }
    g_early[g_early_n].ev = ev;
    g_early[g_early_n].a0 = a0;
    g_early[g_early_n].a1 = a1;
    g_early_n++;
    return XOK;
}

u32 xssl_pending_count(void) { return g_early_n; }
u32 xssl_incomplete(void) { return g_incomplete; }

/* ---------------- 记录 ---------------- */

static void compute_digest(xssl_rec_t *r, const u8 *blob, u32 blen)
{
    u8 tmp[sizeof(xssl_rec_t) + XSSL_BLOB_MAX];
    u32 n = 0;
    const u8 *src = (const u8 *)r;
    for (u32 i = 0; i < sizeof(xssl_rec_t); i++) {
        if (i >= __builtin_offsetof(xssl_rec_t, digest) &&
            i < __builtin_offsetof(xssl_rec_t, digest) + XSSL_DIGEST_LEN)
            continue;   /* 摘要字段本身不参与计算 */
        tmp[n++] = src[i];
    }
    for (u32 i = 0; i < blen && i < XSSL_BLOB_MAX; i++) tmp[n++] = blob[i];

    u8 full[48];
    xsha384(tmp, n, full);
    for (u32 i = 0; i < XSSL_DIGEST_LEN; i++) r->digest[i] = full[i];
}

static xstatus_t append(xssl_event_t ev, u16 domain, u64 a0, u64 a1,
                        const u8 *blob, u32 blen)
{
    if (!g_inited) return XE_STATE;
    if (g_seq >= XSSL_MAX_RECORDS) return XE_NOSPC;
    if (blen > XSSL_BLOB_MAX) return XE_INVAL;

    xssl_rec_t *r = &g_ledger[g_seq];
    r->seq = g_seq;
    r->event = (u16)ev;
    r->domain = domain;
    r->arg0 = a0;
    r->arg1 = a1;
    r->ts_tick = xhal_ticks();

    if (g_seq == 0) {
        for (u32 i = 0; i < XSSL_DIGEST_LEN; i++) r->prev_digest[i] = 0;
    } else {
        const xssl_rec_t *p = &g_ledger[g_seq - 1];
        for (u32 i = 0; i < XSSL_DIGEST_LEN; i++) r->prev_digest[i] = p->digest[i];
    }
    compute_digest(r, blob, blen);
    g_seq++;
    return XOK;
}

xstatus_t xssl_record(xssl_event_t ev, u64 a0, u64 a1)
{
    return append(ev, (u16)(a0 >> 32), a0, a1, NULL, 0);
}

xstatus_t xssl_record_ex(xssl_event_t ev, const u8 *blob, u32 len)
{
    return append(ev, 0xFFFF, 0, 0, blob, len);
}

xstatus_t xssl_init(void)
{
    g_seq = 0;
    g_incomplete = 0;
    g_anchor_seq = 0;
    for (u32 i = 0; i < XSSL_DIGEST_LEN; i++) g_anchor_digest[i] = 0;
    g_inited = true;

    /* 并入早期缓冲：逐条纳入，来源标记在 arg1 的最高位 */
    for (u32 i = 0; i < g_early_n; i++) {
        append(g_early[i].ev, 0xEEEE /* 早期来源 */,
               g_early[i].a0, g_early[i].a1 | 0x8000000000000000ULL, NULL, 0);
    }
    if (g_early_incomplete) g_incomplete = 1;
    g_early_n = 0;

    append(XSSL_EV_BOOT, 0, 0, 0, NULL, 0);
    return XOK;
}

u32 xssl_seq(void) { return g_seq; }

const xssl_rec_t *xssl_at(u32 idx)
{
    if (!g_inited || idx >= g_seq) return NULL;
    return &g_ledger[idx];
}

xstatus_t xssl_verify(u32 from_seq, u32 to_seq)
{
    if (!g_inited) return XE_STATE;
    if (from_seq > to_seq) return XE_INVAL;
    if (to_seq >= g_seq) return XE_RANGE;

    for (u32 i = from_seq; i <= to_seq; i++) {
        const xssl_rec_t *r = &g_ledger[i];
        if (r->seq != i) return XE_INTEGRITY;              /* 序号连续性 */

        if (i == 0) {
            for (u32 k = 0; k < XSSL_DIGEST_LEN; k++)
                if (r->prev_digest[k]) return XE_INTEGRITY;
        } else {
            const xssl_rec_t *p = &g_ledger[i - 1];
            for (u32 k = 0; k < XSSL_DIGEST_LEN; k++)
                if (r->prev_digest[k] != p->digest[k]) return XE_INTEGRITY;
        }

        /* 重算摘要：复制一份，避免改动账本 */
        xssl_rec_t tmp = *r;
        compute_digest(&tmp, NULL, 0);
        for (u32 k = 0; k < XSSL_DIGEST_LEN; k++)
            if (tmp.digest[k] != r->digest[k]) return XE_INTEGRITY;
    }
    return XOK;
}

xstatus_t xssl_anchor(void)
{
    if (!g_inited || g_seq == 0) return XE_STATE;
    const xssl_rec_t *r = &g_ledger[g_seq - 1];
    g_anchor_seq = r->seq;
    for (u32 i = 0; i < XSSL_DIGEST_LEN; i++) g_anchor_digest[i] = r->digest[i];
    return XOK;
}

xstatus_t xssl_check_rollback(u32 claimed_seq)
{
    if (!g_inited) return XE_STATE;
    if (g_anchor_seq == 0) return XOK;         /* 尚未建立锚点，无从判定 */
    if (claimed_seq < g_anchor_seq) return XE_INTEGRITY;   /* 回滚 */
    return XOK;
}
