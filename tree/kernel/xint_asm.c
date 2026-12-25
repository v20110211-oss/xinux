/* XINT —— 汇编中断入口与 C 分发之间的桥
 *
 * xint_enter_asm(u64 *sp)：sp 指向 SAVE_GPRS 之后的栈顶，布局为
 *   [0..14]  r15,r14,r13,r12,r11,r10,r9,r8,rbp,rdi,rsi,rdx,rcx,rbx,rax
 *   [15]     vector
 *   [16]     error code
 *   [17]     rip
 *   [18]     cs
 *   [19]     rflags
 *   [20]     rsp
 *   [21]     ss
 */
#include <xinux/xint.h>
#if !defined(XINUX_HOST_TEST)
#include <xinux/arch_x86_common.h>
#endif
#include <xinux/log.h>
#include <xinux/hal.h>

#ifdef XINUX_HOST_TEST
/* 主机侧：ISR 桩与分发由 tests/unit/isr_stubs.S 提供 */
void xint_dispatch(xint_frame_t *f);
#endif

/*
 * 注意：f 是**副本**。处理函数改 pc 必须写回 sp[17]（真实的 iretq 帧），
 * 否则改了也白改——iretq 会回到旧的 pc，导致异常无限重放。
 */
void xint_enter_asm(u64 *sp)
{
    /*
     * 栈布局（自低地址到高地址）：
     *   sp[0..14] = SAVE_GPRS 的 15 个寄存器（r15 最后压入，故最低）
     *   sp[15]    = xint_entry_noerr 补的 0（只有当走 noerr 路径才存在）
     *   sp[16]    = 桩 pushq 的向量号
     *   sp[17]    = CPU 推的 rip
     *   sp[18]    = CPU 推的 cs
     *   sp[19]    = CPU 推的 rflags
     *   sp[20]    = CPU 推的 rsp（仅跨特权级时存在）
     *   sp[21]    = CPU 推的 ss（仅跨特权级时存在）
     *
     * 注意：pushq 先后决定地址——先压的（vector）在高地址，后压的（error）在低地址。
     * 之前把 vector/error 的偏移写反了（sp[15] 当 vector），导致 0x80 永远分派不到。
     */
    /*
     * 两条入口路径的栈布局差一格（这是实测出来的，不是猜的）：
     *   err   路径：sp[15]=vector, sp[16]=error,  sp[17]=rip
     *   noerr 路径：sp[15]=0(补),   sp[16]=vector, sp[17]=rip
     * 所以先判 sp[15] 是否为 0 且 sp[16] 是合法向量号，据此选偏移。
     */
    int is_noerr = (sp[15] == 0 && sp[16] < 256);
    xint_frame_t f;
    if (is_noerr) {
        f.error  = sp[15];
        f.vector = sp[16];
    } else {
        f.vector = sp[15];
        f.error  = sp[16];
    }
    f.pc     = sp[17];
    f.sp     = sp[20];
    f.arg    = sp[19];      /* rflags */


    /* 早期异常（#PF/#GP/#UD）没有处理器时直接停机并打印，方便定位 */
    if (f.vector == 14) {
        u64 cr2 = 0;
#if !defined(XINUX_HOST_TEST)
        __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
#endif
        xerr("page fault: pc=%llx addr=%llx err=%llx",
             (unsigned long long)f.pc, (unsigned long long)cr2,
             (unsigned long long)f.error);
    } else if (f.vector == 13 || f.vector == 6) {
        xerr("exception %llu: pc=%llx err=%llx",
             (unsigned long long)f.vector, (unsigned long long)f.pc,
             (unsigned long long)f.error);
    }

#if !defined(XINUX_HOST_TEST)
    {
        extern volatile u64 g_user_syscall_nr;
        g_user_syscall_nr = sp[14];  /* SAVE_GPRS 的 rax（syscall 号） */
    }
#endif

    xint_dispatch(&f);

    /*
     * 写回真实 iretq 帧的 rip（sp[17]）。
     *
     * 注意不能改 sp[18]（cs）：从 ring3 经中断门进来时 CPL 已自动为 0，
     * iretq 会按帧里的 cs 恢复 CPL。若强行把 cs 写成内核段 0x08，
     * iretq 会因 DPL 不匹配触发 #GP（实测 err=0x20 无限循环）。
     * 需要返回用户态时，保持原 cs（0x1b）即可。
     */
    sp[17] = f.pc;

}
