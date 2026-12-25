/* XHANDLE + AB —— 能力句柄与异常分级实现
 *
 * 句柄 = (槽位, 世代)。槽位复用后世代递增，旧句柄永久失效（防 ABA）。
 * 分级判定只读内核侧证据，任何进程自报状态都不参与判定。
 */
#include <xinux/xhandle.h>
#include <xinux/abssl.h>
#include <xinux/log.h>
#include <xinux/xipc.h>

typedef struct {
    xcap_t cap;
    xdomain_id_t domain;
    u32  gen;
    u8   live;
    u8   _pad[3];
} xh_slot_t;

static xh_slot_t g_slots[XH_MAX_SLOTS];
static u32 g_gen_next = 1;
static bool_t g_inited;

xstatus_t xh_init(void)
{
    for (u32 i = 0; i < XH_MAX_SLOTS; i++) {
        g_slots[i].live = 0;
        g_slots[i].gen = 1;
        g_slots[i].domain = XDOMAIN_INVALID;
    }
    g_gen_next = 1;
    g_inited = true;
    return XOK;
}

static u32 per_domain(xdomain_id_t d)
{
    u32 n = 0;
    for (u32 i = 0; i < XH_MAX_SLOTS; i++)
        if (g_slots[i].live && g_slots[i].domain == d) n++;
    return n;
}

xstatus_t xh_grant(xdomain_id_t domain, const xcap_t *cap, xhandle_t *out)
{
    if (!g_inited) return XE_STATE;
    if (!cap || !out) return XE_INVAL;
    if (!xdomain_get(domain)) return XE_NOENT;
    if ((int)xab_state(domain) == (int)XAB_HALT) return XE_STATE;
    if (per_domain(domain) >= XH_MAX_PER_DOMAIN) return XE_QUOTA;

    for (u32 i = 0; i < XH_MAX_SLOTS; i++) {
        if (g_slots[i].live) continue;
        g_slots[i].cap = *cap;
        g_slots[i].domain = domain;
        g_slots[i].live = 1;
        g_slots[i].gen = g_gen_next++;      /* 每次授予推进世代，旧的同槽句柄即失效 */
        if (!g_slots[i].gen) g_slots[i].gen = 1;
        out->idx = i;
        out->gen = g_slots[i].gen;
        xssl_record(XSSL_EV_CAP_GRANT, ((u64)domain << 32) | i, cap->ops);
        return XOK;
    }
    return XE_QUOTA;
}

xstatus_t xh_revoke(xhandle_t h)
{
    if (!g_inited) return XE_STATE;
    if (h.idx >= XH_MAX_SLOTS) return XE_RANGE;
    if (!g_slots[h.idx].live || g_slots[h.idx].gen != h.gen) return XE_NOENT;
    g_slots[h.idx].live = 0;
    g_slots[h.idx].cap.revoked = 1;
    g_slots[h.idx].gen = g_gen_next++;      /* 世代推进，旧句柄永久失效 */
    if (!g_slots[h.idx].gen) g_slots[h.idx].gen = 1;
    xssl_record(XSSL_EV_CAP_REVOKE, h.idx, g_slots[h.idx].gen);
    return XOK;
}

/* 关闭：域必须与句柄归属一致，防止跨域释放他人能力 */
xstatus_t xh_close(xdomain_id_t domain, xhandle_t h)
{
    if (!g_inited) return XE_STATE;
    if (h.idx >= XH_MAX_SLOTS) return XE_RANGE;
    if (!g_slots[h.idx].live || g_slots[h.idx].gen != h.gen) return XE_NOENT;
    if (g_slots[h.idx].domain != domain) return XE_PERM;
    return xh_revoke(h);
}

xstatus_t xh_lookup(xdomain_id_t domain, xhandle_t h, xcap_t *out)
{
    if (!g_inited) return XE_STATE;
    if (!out) return XE_INVAL;
    if (h.idx >= XH_MAX_SLOTS) return XE_RANGE;
    if (!g_slots[h.idx].live || g_slots[h.idx].gen != h.gen) return XE_NOENT;
    if (g_slots[h.idx].domain != domain) return XE_PERM;   /* 跨域一律拒绝 */
    *out = g_slots[h.idx].cap;
    return XOK;
}

u32 xh_live_count(xdomain_id_t domain) { return per_domain(domain); }

xstatus_t xh_revoke_all(xdomain_id_t domain)
{
    if (!g_inited) return XE_STATE;
    u32 n = 0;
    for (u32 i = 0; i < XH_MAX_SLOTS; i++) {
        if (g_slots[i].live && g_slots[i].domain == domain) {
            xhandle_t h = { i, g_slots[i].gen };
            xh_revoke(h);
            n++;
        }
    }
    return n ? XOK : XE_NOENT;
}

u8 xh_generation(xhandle_t h)
{
    if (h.idx >= XH_MAX_SLOTS) return 0;
    return (u8)(g_slots[h.idx].gen & 0xFF);
}

/* ---------------- AB 异常分级 ---------------- */

static u8 g_domain_ab[XCFG_MAX_DOMAINS];

xstatus_t xab_init(void)
{
    for (u32 i = 0; i < XCFG_MAX_DOMAINS; i++) g_domain_ab[i] = 0;
    return XOK;
}

/*
 * 判定表（spec/08 §4）：
 *   root_trust_fail / kernel_invariant → HALT
 *   cross_domain_leak / ledger_mismatch → FREEZE
 *   高频能力拒绝                        → ISOLATE（不升级）
 *   普通单次拒绝                        → ISOLATE
 *   一切正常                            → 0（无动作）
 */
xab_level_t xab_classify(const xab_evidence_t *ev)
{
    if (!ev) return 0;
    if (ev->root_trust_fail || ev->kernel_invariant) return XAB_HALT;
    if (ev->cross_domain_leak || ev->ledger_mismatch) return XAB_FREEZE;
    if (ev->cap_denied_1s >= 8) return XAB_FREEZE;
    if (ev->cap_denied_1s > 0 || ev->unhandled_irq) return XAB_ISO;
    return (xab_level_t)0;
}

const char *xab_level_name(xab_level_t l)
{
    switch (l) {
    case XAB_ISO:    return "ISOLATE";
    case XAB_FREEZE: return "FREEZE";
    case XAB_HALT:   return "SAFE_HALT";
    default:         return "NORMAL";
    }
}

xstatus_t xab_apply(xdomain_id_t domain, u32 reason)
{
    if (!g_inited) return XE_STATE;
    if (domain >= XCFG_MAX_DOMAINS || !xdomain_get(domain)) return XE_NOENT;

    xab_evidence_t ev = {0};
    ev.cross_domain_leak = reason & 0x1;
    ev.ledger_mismatch = (reason >> 1) & 0x1;
    ev.root_trust_fail = (reason >> 2) & 0x1;
    ev.kernel_invariant = (reason >> 3) & 0x1;
    ev.cap_denied_1s = (reason >> 8) & 0xFF;

    xab_level_t want = xab_classify(&ev);
    if (!want) return XE_NOENT;

    /* 等级只能升不能降；恢复必须走显式恢复流程（G8） */
    if ((u8)want < g_domain_ab[domain]) return XE_STATE;
    g_domain_ab[domain] = (u8)want;

    xssl_record(XSSL_EV_ANOMALY, ((u64)domain << 32) | (u32)want, reason);

    if (want == XAB_ISO || want == XAB_FREEZE) {
        xh_revoke_all(domain);          /* 隔离/冻结必须撤销能力 */
        xipc_destroy_domain(domain);    /* 并切断端点 */
    }
    return XOK;
}

xab_level_t xab_state(xdomain_id_t domain)
{
    if (domain >= XCFG_MAX_DOMAINS) return XAB_ISO;
    return (xab_level_t)g_domain_ab[domain];
}
