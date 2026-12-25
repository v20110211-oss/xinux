/* XINT —— 异常、中断与定时器（冻结接口，见 spec/04） */
#ifndef XINUX_XINT_H
#define XINUX_XINT_H
#include <xinux/types.h>
#include <xinux/error.h>

#define XINT_MAX        256

#define XINT_SYSCALL    0x00    /* 同步异常槽位 0：系统调用入口（G5） */
#define XINT_PAGE_FAULT 0x0E    /* 与 x86 #PF 编号对齐，便于日志对照 */
#define XINT_DIV_ZERO   0x00    /* 架构同步异常，编号由 XINT_SYNC_BASE 区分 */
#define XINT_TIMER      32

#define XINT_UNHANDLED_IDX 0xFFF

/* xtimer_tick 由架构中断入口调用，属于 xint 内部 API */
void xtimer_tick(void);

typedef struct {
    u64 vector;
    u64 error;
    u64 pc;
    u64 sp;
    u64 arg;
} xint_frame_t;

typedef void (*xint_handler_fn)(xint_frame_t *f, void *ctx);

xstatus_t xint_init(void);
xstatus_t xint_register(u32 vector, xint_handler_fn fn, void *ctx);
xstatus_t xint_unregister(u32 vector);
u64       xint_count(u32 vector);
u64       xint_unhandled(void);

/* 统一入口：架构汇编捕获到异常/中断后调用 */
void      xint_dispatch(xint_frame_t *f);

/* 定时器 */
xstatus_t xtimer_init(u32 hz);
u64       xtimer_ticks(void);
u64       xtimer_hz(void);
u64       xtimer_now_ns(void);

#endif
