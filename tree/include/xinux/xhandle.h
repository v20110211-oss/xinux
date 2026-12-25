/* XHANDLE —— 能力句柄与 AB 异常分级（冻结接口，见 spec/08） */
#ifndef XINUX_XHANDLE_H
#define XINUX_XHANDLE_H
#include <xinux/types.h>
#include <xinux/error.h>
#include <xinux/domains.h>
#include <xinux/xac.h>

#define XH_MAX_SLOTS 512
#define XH_MAX_PER_DOMAIN 64

typedef struct {
    u32 idx;
    u32 gen;
} xhandle_t;

#define XH_INVALID ((xhandle_t){0xFFFFFFFFu, 0})

xstatus_t xh_init(void);
xstatus_t xh_grant(xdomain_id_t domain, const xcap_t *cap, xhandle_t *out);
xstatus_t xh_revoke(xhandle_t h);
xstatus_t xh_lookup(xdomain_id_t domain, xhandle_t h, xcap_t *out);
xstatus_t xh_close(xdomain_id_t domain, xhandle_t h);
u32       xh_live_count(xdomain_id_t domain);
xstatus_t xh_revoke_all(xdomain_id_t domain);
u8        xh_generation(xhandle_t h);

/* ---- AB 异常分级 ---- */
typedef enum {
    XAB_ISO = 1,
    XAB_FREEZE = 2,
    XAB_HALT = 3,
} xab_level_t;

/* 证据（只接受内核侧事实） */
typedef struct {
    u32 cap_denied_1s;      /* 1 秒内能力拒绝次数 */
    u32 cross_domain_leak;  /* 跨域残留引用 */
    u32 ledger_mismatch;    /* 账本与真实状态不一致 */
    u32 root_trust_fail;    /* 根信任校验失败 */
    u32 kernel_invariant;   /* 内核结构自相矛盾 */
    u32 unhandled_irq;      /* 未处理异常累计 */
} xab_evidence_t;

xstatus_t   xab_init(void);
xab_level_t xab_classify(const xab_evidence_t *ev);
xstatus_t   xab_apply(xdomain_id_t domain, u32 reason);
xab_level_t xab_state(xdomain_id_t domain);
const char *xab_level_name(xab_level_t l);

#endif
