/* XPM/XTM —— 线程上下文
 *
 * 上下文结构必须与 asm/x86_64/ctx.S 的 xctx_switch 布局严格一致：
 *   0  rsp   8 rbx  16 rbp  24 r12  32 r13  40 r14  48 r15  56 rip  64 rflags
 */
#ifndef XINUX_XCTX_H
#define XINUX_XCTX_H
#include <xinux/types.h>

typedef struct {
    u64 rsp;
    u64 rbx;
    u64 rbp;
    u64 r12;
    u64 r13;
    u64 r14;
    u64 r15;
    u64 rip;
    u64 rflags;
} xctx_t;

/* 汇编实现 */
void xctx_switch(xctx_t *old_ctx, xctx_t *new_ctx);
void xthread_start_trampoline(void);
void xthread_exit_by_ret(u64 code);

/* C 侧：初始化一个新线程的上下文
 *   stack_top : 内核栈顶（高地址）
 *   entry     : 线程入口
 *   arg       : 传给入口的参数
 * 返回后 ctx 可直接交给 xctx_switch 使用。 */
void xctx_init(xctx_t *ctx, u64 stack_top, void (*entry)(void *), void *arg);

#endif
