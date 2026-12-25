/* XINT —— 异常/中断分发与定时器实现 */
#include <xinux/xint.h>
#include <xinux/hal.h>
#include <xinux/log.h>
#include <xinux/abssl.h>
#include <xinux/types.h>

typedef struct {
    xint_handler_fn fn;
    void *ctx;
    u64   count;
    u8    in_progress;
} xint_slot_t;

static xint_slot_t g_slots[XINT_MAX];
static u64 g_unhandled;
static bool_t g_inited;
static u64 g_timer_ticks;
static u32 g_timer_hz;

xstatus_t xint_init(void)
{
    for (u32 i = 0; i < XINT_MAX; i++) {
        g_slots[i].fn = NULL;
        g_slots[i].ctx = NULL;
        g_slots[i].count = 0;
        g_slots[i].in_progress = 0;
    }
    g_unhandled = 0;
    g_timer_ticks = 0;
    g_timer_hz = 0;
    g_inited = true;
    return XOK;
}

xstatus_t xint_register(u32 vector, xint_handler_fn fn, void *ctx)
{
    if (!g_inited) return XE_STATE;
    if (!fn) return XE_INVAL;
    if (vector >= XINT_MAX) return XE_RANGE;
    if (g_slots[vector].fn) return XE_EXIST;
    g_slots[vector].fn = fn;
    g_slots[vector].ctx = ctx;
    g_slots[vector].count = 0;
    return XOK;
}

/*
 * 清除某向量的 in_progress 标志。
 *
 * 用于 handler 里"永不返回"的路径（例如用户程序退出后直接切回内核）：
 * 那条路径上 xint_dispatch 里的 `s->in_progress = 0` 永远执行不到，
 * 标志残留会让**后续同一向量的中断被当成重入而丢弃**（实测第二次
 * int 0x80 就因此完全没有触发 handler）。
 */
void xint_clear_in_progress(u32 vector)
{
    if (vector < XINT_MAX) g_slots[vector].in_progress = 0;
}

xstatus_t xint_unregister(u32 vector)
{
    if (!g_inited) return XE_STATE;
    if (vector >= XINT_MAX) return XE_RANGE;
    if (!g_slots[vector].fn) return XE_NOENT;
    g_slots[vector].fn = NULL;
    g_slots[vector].ctx = NULL;
    return XOK;
}

u64 xint_count(u32 vector)
{
    if (vector >= XINT_MAX) return 0;
    return g_slots[vector].count;
}

u64 xint_unhandled(void) { return g_unhandled; }

void xint_dispatch(xint_frame_t *f)
{
    if (!f) return;
    u64 vec = f->vector;



    if (vec >= XINT_MAX) {
        g_unhandled++;
        xssl_record(XSSL_EV_ANOMALY, vec, 0);
        return;
    }
    xint_slot_t *s = &g_slots[vec];
    if (!s->fn) {
        g_unhandled++;
        /* 未注册向量不得静默丢弃：记录证据，交 AB 分级（G8）判定 */
        xssl_record(XSSL_EV_ANOMALY, vec, 1);
        return;
    }
    if (s->in_progress) {
        /* 同一向量重入：属于内核缺陷，记录但不递归 */
        g_unhandled++;
        xssl_record(XSSL_EV_ANOMALY, vec, 2);
        return;
    }
    s->in_progress = 1;
    s->count++;
    s->fn(f, s->ctx);
    s->in_progress = 0;
}

/* ---------------- 定时器 ---------------- */

xstatus_t xtimer_init(u32 hz)
{
    if (!hz) return XE_INVAL;
    if (g_timer_hz && g_timer_hz != hz) return XE_STATE;   /* 运行期不可变 */
    g_timer_hz = hz;
    g_timer_ticks = 0;
    return XOK;
}

u64 xtimer_ticks(void) { return g_timer_ticks; }
u64 xtimer_hz(void) { return g_timer_hz; }

void xtimer_tick(void) { g_timer_ticks++; }


u64 xtimer_now_ns(void)
{
    if (!g_timer_hz) return 0;
    return g_timer_ticks * (1000000000ULL / g_timer_hz);
}
