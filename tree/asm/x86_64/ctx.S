/* x86_64 上下文切换与中断入口（Assembly）
 *
 * 提供：
 *   xctx_switch(xthread_ctx_t *old, xthread_ctx_t *new)  —— 协程式切换
 *   xint_entry / xint_entry_noerr                       —— 异常统一入口
 *   xthread_start_trampoline                            —— 新线程首次进入
 *
 * 约定：本文件不碰业务逻辑，只做寄存器保存/恢复与栈切换。
 */
        .text

/* ------------------------------------------------------------------
 * void xctx_switch(xthread_ctx_t *old, xthread_ctx_t *new)
 *   rdi = 保存当前上下文的结构体
 *   rsi = 切过去的结构体
 *
 * 结构体布局（与 kernel/xpm.c 的 xthread_ctx_t 严格一致）：
 *   0  rsp    8  rbx   16 rbp   24 r12
 *   32 r13   40 r14   48 r15   56 rip
 *   64 rflags
 * 保存 Callee-saved + rsp/rip/rflags；System V 下 rax/rcx/rdx/rsi/rdi
 * 由调用者保存，所以这里不处理。
 * ------------------------------------------------------------------ */
        .globl xctx_switch
        .type  xctx_switch, @function
xctx_switch:
        /* 保存旧上下文 */
        movq    %rsp, 0(%rdi)
        movq    %rbx, 8(%rdi)
        movq    %rbp, 16(%rdi)
        movq    %r12, 24(%rdi)
        movq    %r13, 32(%rdi)
        movq    %r14, 40(%rdi)
        movq    %r15, 48(%rdi)
        leaq    1f(%rip), %rax
        movq    %rax, 56(%rdi)          /* 返回地址：下次被切回来时从这里继续 */
        pushfq
        popq    %rax
        movq    %rax, 64(%rdi)

        /* 恢复新上下文 */
        movq    8(%rsi), %rbx
        movq    16(%rsi), %rbp
        movq    24(%rsi), %r12
        movq    32(%rsi), %r13
        movq    40(%rsi), %r14
        movq    48(%rsi), %r15
        movq    0(%rsi), %rsp
        movq    64(%rsi), %rax
        pushq   %rax
        popfq
        movq    56(%rsi), %rax
        jmpq    *%rax
1:      ret
        .size   xctx_switch, . - xctx_switch

/* ------------------------------------------------------------------
 * 新线程入口：第一次被切换进来时执行
 *   栈上（由 xthread_spawn 布置）：
 *     [rsp+0]  = 线程入口函数 entry
 *     [rsp+8]  = 参数 arg
 * 入口函数返回后调用 xthread_exit 结束线程。
 * ------------------------------------------------------------------ */
        .globl xthread_start_trampoline
        .type  xthread_start_trampoline, @function
xthread_start_trampoline:
        movq    (%rsp), %rax            /* entry */
        movq    8(%rsp), %rdi           /* arg */
        addq    $16, %rsp
        andq    $-16, %rsp              /* 16 字节对齐（System V ABI） */
        callq   *%rax
        movq    %rax, %rdi
        callq   xthread_exit_by_ret
        /* xthread_exit_by_ret 不会返回 */
1:      hlt
        jmp     1b
        .size   xthread_start_trampoline, . - xthread_start_trampoline

/* ------------------------------------------------------------------
 * 异常/中断统一入口
 *
 * CPU 推入的帧（无错误码的异常）：
 *   [rsp] rip  [rsp+8] cs  [rsp+16] rflags  [rsp+24] rsp  [rsp+32] ss
 * 有错误码的异常会多推一个 error code。
 *
 * 这里统一成 xint_frame_t 需要的形态后调用 C 的 xint_dispatch。
 * 本阶段只处理"无错误码"与"有错误码"两类，不支持嵌套中断（G3 迭代）。
 * ------------------------------------------------------------------ */
.macro SAVE_GPRS
        pushq   %rax
        pushq   %rbx
        pushq   %rcx
        pushq   %rdx
        pushq   %rsi
        pushq   %rdi
        pushq   %rbp
        pushq   %r8
        pushq   %r9
        pushq   %r10
        pushq   %r11
        pushq   %r12
        pushq   %r13
        pushq   %r14
        pushq   %r15
.endm

.macro RESTORE_GPRS
        popq    %r15
        popq    %r14
        popq    %r13
        popq    %r12
        popq    %r11
        popq    %r10
        popq    %r9
        popq    %r8
        popq    %rbp
        popq    %rdi
        popq    %rsi
        popq    %rdx
        popq    %rcx
        popq    %rbx
        popq    %rax
.endm

        .globl xint_entry_noerr
xint_entry_noerr:
        /*
         * 无错误码路径：栈上是 [vector, rip...]，比 err 路径少一格 error。
         * 这里补 0 到 vector 之下（低地址），得到 [vector, 0, rip...]。
         *
         * 注意：不能再 pop/push 折腾（那样会改变总格数导致 C 侧偏移错位）。
         * 正确顺序：先把 vector 留在原位，直接 push 0 会跑到 vector 上面（低地址），
         * 结果为 [0, vector, rip...] —— 这与 err 路径的 [vector, error, rip...] 差一位。
         * 所以改为：把 vector 移到 0 的下面 → 需要 pop 后再 push，但那样要多压一次。
         *
         * 结论：让两条路径都统一成 [index, vector, error, rip...] 太难，
         * 改为让 C 侧按「路径类型」分别取偏移（见 xint_enter_asm 的 is_noerr 判断）。
         */
        pushq   $0
        jmp     xint_common
        .size   xint_entry_noerr, . - xint_entry_noerr

        .globl xint_entry_err
xint_entry_err:
        /* CPU 已压入 error：栈上已是 [vector, error, rip...]，直接进公共路径 */
        jmp     xint_common

xint_common:
        SAVE_GPRS
        /* 此时栈布局（自低到高）：
         *   r15..rax (15*8) | vector(8) | error(8) | rip | cs | rflags | rsp | ss
         * 参数：rdi = 向量号（由 IDT 桩用 immediate 传入前先压栈） */
        movq    %rsp, %rdi
        callq   xint_enter_asm           /* C 侧：构造 frame 并分发 */
        RESTORE_GPRS
        addq    $16, %rsp                /* 丢弃 vector + error */
        iretq

/* 16 个异常桩：统一把向量号压栈后跳公共路径 */
.macro ISR n, err=0
        .globl  xisr\n
xisr\n:
        pushq   $\n
.if \err
        jmp     xint_entry_err
.else
        jmp     xint_entry_noerr
.endif
.endm

        /* 0x80：int 0x80 软件中断（用户态可用，DPL=3） */
        ISR 128, 0
        ISR 0, 0    /* #DE 除零 */
        ISR 1, 0    /* #DB 调试 */
        ISR 2, 0    /* NMI */
        ISR 3, 0    /* #BP 断点 */
        ISR 4, 0    /* #OF 溢出 */
        ISR 5, 0
        ISR 6, 0    /* #UD 非法指令 */
        ISR 7, 0
        ISR 8, 1    /* #DF 双重错误（有错误码） */
        ISR 9, 0
        ISR 10, 1   /* #TS */
        ISR 11, 1   /* #NP */
        ISR 12, 1   /* #SS */
        ISR 13, 1   /* #GP 通用保护 */
        ISR 14, 1   /* #PF 页错误 */
        ISR 15, 0
