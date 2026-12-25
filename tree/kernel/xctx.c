/* XPM —— 线程上下文初始化（C 侧）
 *
 * 与 asm/x86_64/ctx.S 的 xthread_start_trampoline 配合：
 * 在栈上压入 [entry][arg]，把 rip 指向 trampoline。
 */
#include <xinux/xctx.h>
#include <xinux/log.h>

extern void xthread_start_trampoline(void);

void xctx_init(xctx_t *ctx, u64 stack_top, void (*entry)(void *), void *arg)
{
    if (!ctx) return;

    /* 16 字节对齐（System V ABI），再为两个返回地址槽留出空间 */
    u64 sp = stack_top & ~15ULL;
    u64 *p;

    /* [sp+0] = entry, [sp+8] = arg（trampoline 从 rsp 读这两个） */
    p = (u64 *)(sp - 16);
    p[0] = (u64)(unsigned long)entry;
    p[1] = (u64)(unsigned long)arg;

    /* ctx->rsp 指向 trampoline 的"返回地址位置"：
     * xctx_switch 用 jmp 到 rip，因此 rsp 必须是 trampoline 自己的栈顶 */
    ctx->rsp = (u64)(unsigned long)p;
    ctx->rip = (u64)(unsigned long)&xthread_start_trampoline;
    ctx->rflags = 0x202;     /* IF=1，允许中断 */
    ctx->rbx = 0;
    ctx->rbp = 0;
    ctx->r12 = 0;
    ctx->r13 = 0;
    ctx->r14 = 0;
    ctx->r15 = 0;
}

/* 线程入口返回后进入这里：把返回值当作退出码，结束当前线程 */
/*
 * 线程入口函数返回后进入这里（由 asm 的 trampoline 调用）。
 *
 * 正确行为：结束当前线程并把 CPU 交还给调度器，
 * 而不是像以前那样直接停机——那会让内核线程一退出整个系统就死。
 */
void xthread_exit_by_ret(u64 code)
{
    (void)code;

    /* 结束当前线程并切回下一个可运行线程；不会再返回 */
    extern void xthread_exit_current(void);
    xthread_exit_current();

    /* 兜底：如果连退出都没处理成，说明调度器状态坏了 */
    extern __noreturn void xpanic_halt(void);
    xpanic_halt();
}

/* 编译器支撑函数：littlefs 用到 64 位 popcount（__builtin_popcountll）
 * GCC 在没有 libgcc 的场景会生成对 __popcountdi2 的调用。 */
unsigned __popcountdi2(unsigned long x)
{
    unsigned c = 0;
    while (x) { x &= x - 1; c++; }
    return c;
}
