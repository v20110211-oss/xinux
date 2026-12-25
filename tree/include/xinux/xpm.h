/* XPM/XTM/XRS —— 进程、线程与调度（冻结接口，见 spec/05） */
#ifndef XINUX_XPM_H
#define XINUX_XPM_H
#include <xinux/types.h>
#include <xinux/error.h>
#include <xinux/domains.h>
#include <xinux/xconfig.h>

#define XSYS_PRIO_CRITICAL     0
#define XSYS_PRIO_REALTIME     1
#define XSYS_PRIO_INTERACTIVE  2
#define XSYS_PRIO_BACKGROUND   3

#define XSYS_PRIO_MIN  XSYS_PRIO_CRITICAL
#define XSYS_PRIO_MAX  XSYS_PRIO_BACKGROUND

typedef struct xproc    xproc_t;
typedef struct xthread  xthread_t;
typedef void (*xthread_entry_fn)(void *);

typedef enum {
    XTHREAD_NEW = 0,
    XTHREAD_READY,
    XTHREAD_RUNNING,
    XTHREAD_BLOCKED,
    XTHREAD_DEAD,
} xthread_state_t;

/* ---- 进程 ---- */
xstatus_t xpm_init(void);
xstatus_t xpm_create(xdomain_id_t domain, u8 sched_class, xproc_t **out);
xstatus_t xpm_destroy(xproc_t *p);
xproc_t  *xpm_find(u32 pid);
u32       xpm_pid(const xproc_t *p);
u32       xpm_count(void);

/* ---- 线程 ---- */
xstatus_t xthread_spawn(xproc_t *p, xthread_entry_fn fn, void *arg,
                        u8 sched_class, xthread_t **out);
xstatus_t xthread_exit(xthread_t *t);
xstatus_t xthread_yield(void);
xthread_t *xthread_current(void);
u32       xthread_tid(const xthread_t *t);
u32       xthread_count(void);
u32       xthread_ready_count(void);

/* ---- 调度（XRS） ---- */
xstatus_t xrs_init(void);
void      xrs_tick(void);
xthread_t *xrs_pick_next(void);
xstatus_t xrs_set_weight(xthread_t *t, u8 weight);
u32       xrs_weight(const xthread_t *t);
u64       xrs_vruntime(const xthread_t *t);
xstatus_t xrs_block_current(void);
xstatus_t xrs_wake(xthread_t *t);

#endif

/* 调度器内部计数（测试与诊断） */
u64 xrs_tick_count(void);

/* 某域仍存活的线程数（AshWatch 核查用） */
u32       xpm_domain_threads(xdomain_id_t domain);

/* 调度器运行入口：选出下一个线程并切换上下文 */
void      xrs_schedule(void);
void      xrs_yield(void);
void      xrs_wake_thread(xthread_t *t);
xthread_t *xrs_current_thread(void);
