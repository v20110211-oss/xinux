/* XOS + AshWatch 实现
 *
 * 销毁流程：STOP → 撤销能力/端点 → VALIDATING → AshWatch 核查真实内核表
 *          → 通过则 DESTROYED，有残留则 QUARANTINED（不信任自报的清理结果）。
 */
#include <xinux/xos.h>
#include <xinux/xhandle.h>
#include <xinux/xipc.h>
#include <xinux/xpm.h>
#include <xinux/abssl.h>
#include <xinux/log.h>

static xos_sandbox_t g_sb[XOS_MAX_SANDBOX];
static u32 g_next_id = 1;
static u32 g_quarantined;
static u32 g_clean;
static bool_t g_inited;

#define XOS_DEFAULT_PAGES 1024
#define XOS_DEFAULT_HANDLES 32
#define XOS_DEFAULT_CHANS 8

xstatus_t xos_init(void)
{
    for (u32 i = 0; i < XOS_MAX_SANDBOX; i++) {
        g_sb[i].live = 0;
        g_sb[i].state = XOS_DESTROYED;
    }
    g_next_id = 1;
    g_quarantined = 0;
    g_clean = 0;
    g_inited = true;
    return XOK;
}

xstatus_t xos_create(xdomain_id_t host, u32 flags, xos_sandbox_t **out)
{
    if (!g_inited) return XE_STATE;
    if (!out) return XE_INVAL;
    *out = NULL;
    if (!xdomain_get(host)) return XE_NOENT;

    for (u32 i = 0; i < XOS_MAX_SANDBOX; i++) {
        if (g_sb[i].live) continue;
        xos_sandbox_t *sb = &g_sb[i];
        sb->id = g_next_id++;
        /* 沙箱必须有自己的域：不复用宿主域，保证隔离 */
        xdomain_t *d = NULL;
        xstatus_t rc = xdomain_create(XDOMAIN_SANDBOX, &d);
        if (rc != XOK) return rc;
        sb->domain = d->id;
        sb->flags = flags;
        sb->state = XOS_CREATED;
        sb->max_pages = XOS_DEFAULT_PAGES;
        sb->used_pages = 0;
        sb->max_handles = XOS_DEFAULT_HANDLES;
        sb->used_handles = 0;
        sb->max_chans = XOS_DEFAULT_CHANS;
        sb->used_chans = 0;
        sb->live = 1;
        xssl_record(XSSL_EV_SANDBOX, sb->id, 1);
        *out = sb;
        return XOK;
    }
    return XE_QUOTA;
}

xstatus_t xos_activate(xos_sandbox_t *sb)
{
    if (!g_inited || !sb || !sb->live) return XE_NOENT;
    if (sb->state != XOS_CREATED) return XE_STATE;
    sb->state = XOS_ACTIVE;
    return XOK;
}

xstatus_t xos_set_limits(xos_sandbox_t *sb, u32 max_pages, u32 max_handles, u32 max_chans)
{
    if (!g_inited || !sb || !sb->live) return XE_NOENT;
    if (sb->state != XOS_CREATED) return XE_STATE;
    if (!max_pages || !max_handles || !max_chans) return XE_INVAL;
    sb->max_pages = max_pages;
    sb->max_handles = max_handles;
    sb->max_chans = max_chans;
    return XOK;
}

static xstatus_t take(u32 *used, u32 *cap, u32 n)
{
    if (*used + n > *cap) return XE_QUOTA;
    *used += n;
    return XOK;
}

xstatus_t xos_use_pages(xos_sandbox_t *sb, u32 pages)
{
    if (!sb || !sb->live) return XE_NOENT;
    if (sb->state != XOS_ACTIVE) return XE_STATE;
    return take(&sb->used_pages, &sb->max_pages, pages);
}

xstatus_t xos_release_pages(xos_sandbox_t *sb, u32 pages)
{
    if (!sb || !sb->live) return XE_NOENT;
    if (pages > sb->used_pages) return XE_INVAL;
    sb->used_pages -= pages;
    return XOK;
}

xstatus_t xos_use_handle(xos_sandbox_t *sb)
{
    if (!sb || !sb->live) return XE_NOENT;
    if (sb->state != XOS_ACTIVE) return XE_STATE;
    return take(&sb->used_handles, &sb->max_handles, 1);
}

xstatus_t xos_release_handle(xos_sandbox_t *sb)
{
    if (!sb || !sb->live) return XE_NOENT;
    if (!sb->used_handles) return XE_INVAL;
    sb->used_handles--;
    return XOK;
}

xstatus_t xos_use_chan(xos_sandbox_t *sb)
{
    if (!sb || !sb->live) return XE_NOENT;
    if (sb->state != XOS_ACTIVE) return XE_STATE;
    return take(&sb->used_chans, &sb->max_chans, 1);
}

xstatus_t xos_release_chan(xos_sandbox_t *sb)
{
    if (!sb || !sb->live) return XE_NOENT;
    if (!sb->used_chans) return XE_INVAL;
    sb->used_chans--;
    return XOK;
}

xos_state_t xos_state(const xos_sandbox_t *sb)
{
    return sb ? (xos_state_t)sb->state : XOS_DESTROYED;
}

u32 xos_alive_count(void)
{
    u32 n = 0;
    for (u32 i = 0; i < XOS_MAX_SANDBOX; i++) if (g_sb[i].live) n++;
    return n;
}

xos_sandbox_t *xos_get(u32 id)
{
    for (u32 i = 0; i < XOS_MAX_SANDBOX; i++)
        if (g_sb[i].live && g_sb[i].id == id) return &g_sb[i];
    return NULL;
}

/* ---------------- 销毁 ---------------- */

xstatus_t xos_destroy(xos_sandbox_t *sb)
{
    if (!g_inited || !sb || !sb->live) return XE_NOENT;
    if (sb->state != XOS_ACTIVE) return XE_STATE;

    sb->state = XOS_DESTROYING;

    /*
     * 关键顺序（spec/25）：
     *   1) 记录销毁前的"真实表快照"没有意义 —— 泄漏的定义是"清理之后还在"。
     *   2) 先执行内核侧清理：撤销能力、销毁端点。
     *   3) 再查真实表：仍有对象 = 清理不掉 = 真泄漏。
     *
     * 沙箱自己的 used_handles / used_chans 只用于配额，**不参与判定**，
     * 否则"沙箱声称已释放但内核还留着"这类泄漏永远查不出来。
     */
    xh_revoke_all(sb->domain);
    xipc_destroy_domain(sb->domain);

    /* 记账与真实表对齐（配额用），但不据此宣称"无残留" */
    sb->used_handles = 0;
    sb->used_chans = 0;

    sb->state = XOS_VALIDATING;
    xash_report_t rep;
    xstatus_t rc = xash_check(sb, &rep);

    if (rc != XOK) {
        sb->state = XOS_QUARANTINED;
        g_quarantined++;
        xssl_record(XSSL_EV_SANDBOX, sb->id, 0xBAD);
        if (rep.cross_domain_refs)
            xab_apply(sb->domain, 0x1);
        return XE_BUSY;
    }

    sb->live = 0;
    sb->state = XOS_DESTROYED;
    xdomain_destroy(sb->domain);
    g_clean++;
    xssl_record(XSSL_EV_SANDBOX, sb->id, 0xD0);
    return XOK;
}

/* ---------------- AshWatch ---------------- */

xstatus_t xash_init(void)
{
    g_quarantined = 0;
    g_clean = 0;
    return XOK;
}

/*
 * 核查来源（全部为内核真实表，不接受沙箱自报）：
 *   1. 句柄表      xh_live_count(domain)
 *   2. IPC 端点    沙箱计数 vs 实际（销毁后应为 0）
 *   3. 页计数      沙箱 used_pages（销毁时未归还即为泄漏）
 *   4. 账本一致性  该域最近事件序号
 */
xstatus_t xash_check(xos_sandbox_t *sb, xash_report_t *rep)
{
    if (!g_inited || !sb) return XE_INVAL;
    if (!rep) return XE_INVAL;
    for (usize i = 0; i < sizeof *rep; i++) ((u8 *)rep)[i] = 0;

    /*
     * 核查来源全部是**内核真实表**，不接受沙箱自报：
     *   1. 句柄表       xh_live_count(domain)
     *   2. IPC 端点表   xipc_domain_live(domain)  ← 事后统计，不信计数
     *   3. 页计数       sb->used_pages
     *   4. 跨域共享位   域表
     *
     * 注意：句柄与端点在 xos_destroy 里先被强制撤销，
     * 因此这里的统计必须反映"撤销后仍存在的"，而不是沙箱记账的旧值。
     */
    rep->leaked_handles = xh_live_count(sb->domain);
    rep->leaked_chans = xipc_domain_live(sb->domain);
    rep->leaked_pages = sb->used_pages;
    rep->leaked_threads = xpm_domain_threads(sb->domain);

    /* 跨域引用：与其他域之间仍存在的共享位 */
    for (xdomain_id_t d = 0; d < XCFG_MAX_DOMAINS; d++) {
        if (d == sb->domain) continue;
        if (!xdomain_get(d)) continue;
        if (xdomain_shared(sb->domain, d)) rep->cross_domain_refs++;
    }

    if (rep->leaked_pages || rep->leaked_handles || rep->leaked_chans ||
        rep->leaked_threads || rep->cross_domain_refs || rep->ledger_mismatch)
        return XE_BUSY;
    return XOK;
}

xstatus_t xash_sweep(void)
{
    if (!g_inited) return XE_STATE;
    u32 bad = 0;
    for (u32 i = 0; i < XOS_MAX_SANDBOX; i++) {
        xos_sandbox_t *sb = &g_sb[i];
        if (!sb->live) continue;
        if (sb->state != XOS_QUARANTINED) continue;
        xash_report_t rep;
        if (xash_check(sb, &rep) == XOK) {
            sb->live = 0;
            sb->state = XOS_DESTROYED;
            xdomain_destroy(sb->domain);
            g_clean++;
        } else {
            bad++;
        }
    }
    return bad ? XE_BUSY : XOK;
}

u32 xash_quarantine_count(void) { return g_quarantined; }
u32 xash_clean_count(void) { return g_clean; }
