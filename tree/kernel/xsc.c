/* XSC —— 系统调用分派与用户内存访问
 *
 * 校验顺序（不可乱序，见 spec/06 第 4 节）：
 *   编号范围 → 用户指针 → 线程存在 → 能力 → 域边界 → 参数 → 执行
 * 本层只做框架：具体调用由各子系统在各自 G 阶段注册。
 */
#include <xinux/xsc.h>
#include <xinux/xmm.h>
#include <xinux/xpm.h>
#include <xinux/xac.h>
#include <xinux/domains.h>
#include <xinux/log.h>
#include <xinux/abssl.h>

typedef struct {
    xsc_fn fn;
    const char *name;
    u64 count;
} xsc_ent_t;

static xsc_ent_t g_tab[XSC_MAX_NR];
static u64 g_nosys, g_fault, g_perm;
static bool_t g_inited;

xstatus_t xsc_init(void)
{
    for (u32 i = 0; i < XSC_MAX_NR; i++) {
        g_tab[i].fn = NULL;
        g_tab[i].name = NULL;
        g_tab[i].count = 0;
    }
    g_nosys = g_fault = g_perm = 0;
    g_inited = true;
    return XOK;
}

xstatus_t xsc_register(u32 nr, xsc_fn fn, const char *name)
{
    if (!g_inited) return XE_STATE;
    if (nr >= XSC_MAX_NR) return XE_RANGE;
    if (!fn) return XE_INVAL;
    if (g_tab[nr].fn) return XE_EXIST;
    g_tab[nr].fn = fn;
    g_tab[nr].name = name;
    return XOK;
}

xstatus_t xsc_unregister(u32 nr)
{
    if (!g_inited) return XE_STATE;
    if (nr >= XSC_MAX_NR) return XE_RANGE;
    if (!g_tab[nr].fn) return XE_NOENT;
    g_tab[nr].fn = NULL;
    g_tab[nr].name = NULL;
    return XOK;
}

/* 用户地址空间边界：G7 起由 XMM 提供真实 VMA 表；当前为保守区间检查。 */
#define XSC_USER_BASE  0x1000ULL
#define XSC_USER_TOP   0x00007FFFFFFFFFFFULL

bool_t xsc_user_range_ok(const void *uptr, usize len)
{
    u64 a = (u64)(unsigned long)uptr;
    if (!len) return true;
    if (a < XSC_USER_BASE) return false;
    if (len > XSC_USER_TOP - a) return false;
    return true;
}

xstatus_t xsc_copy_from_user(void *dst, const void *usrc, usize len)
{
    if (!xsc_user_range_ok(usrc, len)) return XE_FAULT;
    const u8 *s = (const u8 *)usrc;
    u8 *d = (u8 *)dst;
    for (usize i = 0; i < len; i++) d[i] = s[i];
    return XOK;
}

xstatus_t xsc_copy_to_user(void *udst, const void *src, usize len)
{
    if (!xsc_user_range_ok(udst, len)) return XE_FAULT;
    u8 *d = (u8 *)udst;
    const u8 *s = (const u8 *)src;
    for (usize i = 0; i < len; i++) d[i] = s[i];
    return XOK;
}

u64 xsc_nosys_count(void) { return g_nosys; }
u64 xsc_fault_count(void) { return g_fault; }
u64 xsc_perm_count(void) { return g_perm; }
u64 xsc_call_count(u32 nr) { return nr < XSC_MAX_NR ? g_tab[nr].count : 0; }
const char *xsc_name(u32 nr)
{
    if (nr >= XSC_MAX_NR || !g_tab[nr].name) return "(未注册)";
    return g_tab[nr].name;
}

s64 xsc_dispatch(u32 nr, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5)
{
    if (!g_inited) return XE_STATE;

    /* 1. 编号范围 */
    if (nr >= XSC_MAX_NR) {
        g_nosys++;
        return XE_NOSYS;
    }
    /* 2. 未注册编号：不得产生副作用 */
    xsc_ent_t *e = &g_tab[nr];
    if (!e->fn) {
        g_nosys++;
        xssl_record(XSSL_EV_ANOMALY, nr, 0x8000);   /* 探测证据 */
        return XE_NOSYS;
    }
    /* 3. 线程上下文 */
    if (!xthread_current()) return XE_STATE;

    e->count++;
    return e->fn(a0, a1, a2, a3, a4, a5);
}

/* 供注册方复用的统一校验包装：能力校验失败时不得进入执行体 */
s64 xsc_guarded_call(u32 nr, xsc_fn fn, const xsubject_t *subj, const xrequest_t *req,
                     u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5)
{
    (void)nr;
    int v = xac_evaluate(subj, req);
    if (v == XAC_DENY) { g_perm++; return XE_PERM; }
    if (v == XAC_CONFIRM) { g_perm++; return XE_PERM; }   /* 无交互确认通道前一律拒绝 */
    return fn(a0, a1, a2, a3, a4, a5);
}
