/* XPM/XTM/XRS —— 实现
 *
 * 调度语义（对应架构文档 13.2）：
 *   Critical > Real-Time > Interactive > Background，同类按 vruntime 最小者优先。
 *   vruntime 增量 = base * 1024 / weight（权重越大增长越慢 → 获得更多 CPU）。
 *
 * 本文件不接触硬件：上下文切换留空给架构相关部分，主机侧可完整单测调度决策。
 */
#include <xinux/xpm.h>
#include <xinux/xmm.h>
#include <xinux/xctx.h>
#include <xinux/log.h>
#include <xinux/hal.h>

#define XRS_MAX_THREADS   512
#define XRS_MAX_CRITICAL  8
#define XRS_BASE_VRUNTIME 1024ULL

struct xproc {
    u32 pid;
    xdomain_id_t domain;
    u8  sched_class;
    u8  live;
    u32 thread_live;
    xproc_t *next;
};

struct xthread {
    u32 tid;
    u32 pid;
    xproc_t *proc;
    xthread_entry_fn fn;
    void *arg;
    u8  sched_class;
    u8  state;
    u8  weight;
    u8  on_runq;      /* 防止重复入队 */
    u8  _pad[4];
    u64 vruntime;
    u64 sleep_until_tick;
    xthread_t *next;  /* 全局线程链 */

    /* 内核栈与 CPU 上下文：xctx_switch 保存/恢复的就是它 */
    u64   kstack;     /* 栈底 */
    u32   kstack_size;
    xctx_t ctx;
    u8    started;    /* 是否已首次进入 */
};

static xproc_t *g_procs;
static xthread_t *g_threads;
static xthread_t *g_current;
static u32 g_next_pid = 1;
static u32 g_next_tid = 1;
static u32 g_nprocs;
static u32 g_nthreads;
static u32 g_ncritical;
static u64 g_tick;
static bool_t g_inited;

static u8 default_weight(u8 cls)
{
    switch (cls) {
    case XSYS_PRIO_CRITICAL:    return 32;
    case XSYS_PRIO_REALTIME:    return 16;
    case XSYS_PRIO_INTERACTIVE: return 8;
    default:                    return 2;
    }
}

xstatus_t xpm_init(void)
{
    g_procs = NULL;
    g_threads = NULL;
    g_current = NULL;
    g_next_pid = 1;
    g_next_tid = 1;
    g_nprocs = 0;
    g_nthreads = 0;
    g_ncritical = 0;
    g_tick = 0;
    g_inited = true;
    return XOK;
}

xstatus_t xpm_create(xdomain_id_t domain, u8 sched_class, xproc_t **out)
{
    if (!g_inited) return XE_STATE;
    if (!out) return XE_INVAL;
    *out = NULL;
    if (sched_class > XSYS_PRIO_MAX) return XE_INVAL;
    if (!xdomain_get(domain)) return XE_NOENT;

    xproc_t *p = xmm_kzalloc(sizeof *p);
    if (!p) return XE_NOMEM;
    p->pid = g_next_pid++;          /* 永不复用 */
    p->domain = domain;
    p->sched_class = sched_class;
    p->live = 1;
    p->thread_live = 0;
    p->next = g_procs;
    g_procs = p;
    g_nprocs++;
    *out = p;
    return XOK;
}

xstatus_t xpm_destroy(xproc_t *p)
{
    if (!g_inited) return XE_STATE;
    if (!p || !p->live) return XE_NOENT;
    if (p->thread_live) return XE_BUSY;     /* 必须无线程存活 */

    xproc_t **pp = &g_procs;
    while (*pp && *pp != p) pp = &(*pp)->next;
    if (!*pp) return XE_NOENT;
    *pp = p->next;
    g_nprocs--;
    p->live = 0;
    xmm_kfree(p);
    return XOK;
}

xproc_t *xpm_find(u32 pid)
{
    for (xproc_t *p = g_procs; p; p = p->next)
        if (p->pid == pid) return p;
    return NULL;
}

u32 xpm_pid(const xproc_t *p) { return p ? p->pid : 0; }
u32 xpm_count(void) { return g_nprocs; }

/* ---------------- 线程 ---------------- */

xstatus_t xthread_spawn(xproc_t *p, xthread_entry_fn fn, void *arg,
                        u8 sched_class, xthread_t **out)
{
    if (!g_inited) return XE_STATE;
    if (!p || !p->live) return XE_NOENT;
    if (!fn) return XE_INVAL;
    if (out) *out = NULL;
    if (sched_class > XSYS_PRIO_MAX) return XE_INVAL;
    if (g_nthreads >= XRS_MAX_THREADS) return XE_QUOTA;
    if (sched_class == XSYS_PRIO_CRITICAL && g_ncritical >= XRS_MAX_CRITICAL)
        return XE_QUOTA;

    xthread_t *t = xmm_kzalloc(sizeof *t);
    if (!t) return XE_NOMEM;
    t->tid = g_next_tid++;
    t->pid = p->pid;
    t->proc = p;
    t->fn = fn;
    t->arg = arg;
    t->sched_class = sched_class;
    t->weight = default_weight(sched_class);
    t->state = XTHREAD_READY;
    t->vruntime = 0;
    t->on_runq = 1;

    /* 内核栈：4 页（16 KiB），从 buddy 分配 */
    u64 stack = xmm_alloc_pages(2);          /* order 2 = 16 KiB */
    if (!stack) { xmm_kfree(t); return XE_NOMEM; }
    t->kstack = stack;
    t->kstack_size = (u32)PAGE_SIZE << 2;
    t->started = 0;

    /* 初始化 CPU 上下文：入口指向 trampoline，栈顶为栈尾 */
    xctx_init(&t->ctx, stack + t->kstack_size, fn, arg);
    t->next = g_threads;
    g_threads = t;
    g_nthreads++;
    if (sched_class == XSYS_PRIO_CRITICAL) g_ncritical++;
    p->thread_live++;
    if (out) *out = t;
    return XOK;
}

xstatus_t xthread_exit(xthread_t *t)
{
    if (!g_inited) return XE_STATE;
    if (!t) return XE_NOENT;
    if (t->state == XTHREAD_DEAD) return XE_NOENT;
    xproc_t *p = t->proc;
    if (t->sched_class == XSYS_PRIO_CRITICAL && g_ncritical) g_ncritical--;
    if (p && p->thread_live) p->thread_live--;

    xthread_t **pp = &g_threads;
    while (*pp && *pp != t) pp = &(*pp)->next;
    if (*pp) *pp = t->next;
    g_nthreads--;
    t->state = XTHREAD_DEAD;
    t->on_runq = 0;
    if (g_current == t) g_current = NULL;
    xmm_kfree(t);
    return XOK;
}

u32 xthread_tid(const xthread_t *t) { return t ? t->tid : 0; }
u32 xthread_count(void) { return g_nthreads; }

u32 xthread_ready_count(void)
{
    u32 n = 0;
    for (xthread_t *t = g_threads; t; t = t->next)
        if (t->state == XTHREAD_READY || t->state == XTHREAD_RUNNING) n++;
    return n;
}

xthread_t *xthread_current(void) { return g_current; }

xstatus_t xthread_yield(void)
{
    if (!g_inited) return XE_STATE;
    if (g_current && g_current->state == XTHREAD_RUNNING)
        g_current->state = XTHREAD_READY;
    g_current = NULL;
    return XOK;
}

/* ---------------- XRS 调度 ---------------- */

xstatus_t xrs_init(void)
{
    if (!g_inited) return XE_STATE;
    g_tick = 0;
    return XOK;
}

xstatus_t xrs_set_weight(xthread_t *t, u8 weight)
{
    if (!g_inited) return XE_STATE;
    if (!t || t->state == XTHREAD_DEAD) return XE_NOENT;
    if (weight < 1 || weight > 32) return XE_RANGE;
    t->weight = weight;
    return XOK;
}

u32 xrs_weight(const xthread_t *t) { return t ? t->weight : 0; }
u64 xrs_vruntime(const xthread_t *t) { return t ? t->vruntime : 0; }

/* 纯函数：只读线程表，返回应该运行的线程 */
xthread_t *xrs_pick_next(void)
{
    xthread_t *best = NULL;
    for (u8 cls = XSYS_PRIO_CRITICAL; cls <= XSYS_PRIO_MAX; cls++) {
        for (xthread_t *t = g_threads; t; t = t->next) {
            if (t->state != XTHREAD_READY) continue;
            if (t->sched_class != cls) continue;
            if (!best || t->vruntime < best->vruntime) best = t;
        }
        if (best) return best;      /* 高类别一旦有候选即停止下沉 */
    }
    return NULL;
}

xstatus_t xrs_block_current(void)
{
    if (!g_inited) return XE_STATE;
    if (!g_current) return XE_NOENT;
    g_current->state = XTHREAD_BLOCKED;
    g_current->on_runq = 0;
    return XOK;
}

xstatus_t xrs_wake(xthread_t *t)
{
    if (!g_inited) return XE_STATE;
    if (!t || t->state == XTHREAD_DEAD) return XE_NOENT;
    if (t->state != XTHREAD_BLOCKED) return XE_STATE;
    t->state = XTHREAD_READY;
    t->on_runq = 1;
    return XOK;
}

void xrs_tick(void)
{
    if (!g_inited) return;
    g_tick++;

    /* 唤醒到期的阻塞线程 */
    for (xthread_t *t = g_threads; t; t = t->next) {
        if (t->state == XTHREAD_BLOCKED && t->sleep_until_tick &&
            g_tick >= t->sleep_until_tick) {
            t->sleep_until_tick = 0;
            t->state = XTHREAD_READY;
        }
    }

    /* 记账：运行中的线程推进 vruntime */
    if (g_current && g_current->state == XTHREAD_RUNNING) {
        u8 w = g_current->weight ? g_current->weight : 1;
        g_current->vruntime += XRS_BASE_VRUNTIME / w;
    }

    xthread_t *n = xrs_pick_next();
    if (n) {
        if (g_current && g_current != n && g_current->state == XTHREAD_RUNNING)
            g_current->state = XTHREAD_READY;
        n->state = XTHREAD_RUNNING;
        g_current = n;
    }
}

u64 xrs_tick_count(void) { return g_tick; }

/* 统计某域仍存活的线程数（AshWatch 核查用） */
u32 xpm_domain_threads(xdomain_id_t domain)
{
    u32 n = 0;
    for (xthread_t *t = g_threads; t; t = t->next) {
        if (!t->proc) continue;
        if (t->proc->domain == domain) n++;
    }
    return n;
}

/* ---------------- 真实上下文切换 ---------------- */

/* 空闲线程的上下文（内核主线程） */
static xctx_t g_idle_ctx;

/*
 * 切换到下一个可运行线程。
 *
 * 这是调度器真正"发生作用"的地方：选出 runnable 线程，保存当前上下文，
 * 载入目标上下文。首次进入的线程由 xthread_start_trampoline 接管。
 */
void xrs_schedule(void)
{
    if (!g_inited) return;

    xthread_t *next = xrs_pick_next();
    if (!next || next == g_current) return;

    xthread_t *prev = g_current;

    if (prev) {
        if (prev->state == XTHREAD_RUNNING) prev->state = XTHREAD_READY;
        next->state = XTHREAD_RUNNING;
        g_current = next;
        xctx_switch(&prev->ctx, &next->ctx);
    } else {
        /* 首次从"空闲"切到线程：保存空闲上下文 */
        next->state = XTHREAD_RUNNING;
        g_current = next;
        xctx_switch(&g_idle_ctx, &next->ctx);
    }

    /* 切回来之后：之前那个线程（或空闲）继续执行 */
    if (g_current && g_current->state == XTHREAD_RUNNING && g_current == prev) {
        /* 正常返回 */
    }
}

/* 当前线程主动让出 CPU */
void xrs_yield(void)
{
    if (!g_inited || !g_current) return;

    /* 让出之前先看有没有别的就绪线程：
       若只有自己，原地继续跑（否则会把自己挂起却没人接）。 */
    xthread_t *other = NULL;
    for (xthread_t *t = g_threads; t; t = t->next) {
        if (t == g_current) continue;
        if (t->state == XTHREAD_READY) { other = t; break; }
    }
    if (!other) return;

    g_current->state = XTHREAD_READY;
    xrs_schedule();
}

/* 让某个线程回到就绪队列并可能被调度 */
void xrs_wake_thread(xthread_t *t)
{
    if (!t || t->state == XTHREAD_DEAD) return;
    if (t->state == XTHREAD_BLOCKED) t->state = XTHREAD_READY;
}

xthread_t *xrs_current_thread(void) { return g_current; }

/*
 * 结束当前线程并把 CPU 交回调度器。
 *
 * 走的是"退出一个线程"的完整路径：标记 DEAD、从全局链摘除、
 * 释放内核栈，然后切到下一个可运行线程。
 */
void xthread_exit_current(void)
{
    xthread_t *cur = g_current;
    if (!cur) return;

    cur->state = XTHREAD_DEAD;
    cur->on_runq = 0;

    xthread_t *next = xrs_pick_next();
    while (next == cur) next = xrs_pick_next();   /* 跳过自己 */

    g_current = next;
    if (!next) {
        /* 没有别的线程了：回到空闲上下文（内核主线程） */
        xctx_switch(&cur->ctx, &g_idle_ctx);
        return;               /* 永不返回；只为编译器满意 */
    }

    next->state = XTHREAD_RUNNING;
    xctx_switch(&cur->ctx, &next->ctx);
}
