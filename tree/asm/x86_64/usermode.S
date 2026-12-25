/* x86_64 用户态切换与 syscall 入口
 *
 * 进入 ring3：构造 iretq 帧（SS/RSP/RFLAGS/CS/RIP），然后把 DPL3 的代码段
 * 与数据段装进 CS/DS/ES/SS。
 *
 * syscall：用 MSR 配置 STAR/LSTAR/FMASK，进入内核后跳到 syscall_entry。
 */
        .bss
        .align 8
        .globl lstar_readback
lstar_readback:
        .space 8

        .text
        .globl  usermode_enter
usermode_enter:
        /* rdi = 用户代码地址 */
        movq    %rdi, %rax

        /* 用户栈：用当前栈顶往下一段（与内核栈区分开） */
        movq    %rsp, %rdx
        subq    $0x1000, %rdx

        /* 构造 iretq 帧：SS, RSP, RFLAGS, CS, RIP */
        pushq   $0x23            /* SS：用户数据段 DPL3 */
        pushq   %rdx             /* RSP */
        pushq   $0x202           /* RFLAGS：IF=1, 保留位 */
        pushq   $0x1B            /* CS：用户代码段 DPL3 */
        pushq   %rax             /* RIP */
        iretq

        .globl  syscall_entry
syscall_entry:
        /*
         * 重要：syscall 指令**不会切换栈**，此时 RSP 仍是用户栈。
         * 必须先用 swapgs 拿到内核指针，再把 RSP 换成内核栈，
         * 然后才能 push —— 否则 push 会写到用户栈（或垃圾地址）上。
         *
         * 内核通过 GS 基址提供每 CPU 的栈顶（在 gs_base 结构里）。
         */
        swapgs
        movq    %rsp, %r13              /* 保存用户栈指针 */
        movq    g_kernel_stack_top(%rip), %rsp   /* 切到内核栈 */

        /* 保存用户寄存器。
         * 特别注意 RCX 与 R11：syscall 把 RIP 存进 RCX、RFLAGS 存进 R11，
         * 而 sysretq 又从这两个寄存器取值返回用户态。
         * 它们是 caller-saved，调用 C 函数必然被破坏 —— 必须先存起来。 */
        pushq   %rcx                    /* 返回 RIP */
        pushq   %r11                    /* 返回 RFLAGS */
        pushq   %rax
        pushq   %rdi
        pushq   %rsi
        pushq   %rdx
        pushq   %r13                    /* 用户栈指针 */

        /* xsc_dispatch(u32 nr, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5)
         * rdi=rax(号) rsi=用户 rax 参数(argv 起点) —— 这里先传编号与 0 参数。
         * 调用者保存寄存器已在上面压栈，调用结束后原样恢复。 */
        movq    %rax, %rdi         /* nr */
        xorq    %rsi, %rsi
        xorq    %rdx, %rdx
        xorq    %rcx, %rcx
        xorq    %r8,  %r8
        xorq    %r9,  %r9
        callq   xsc_dispatch

        popq    %r13                    /* 恢复用户栈指针 */
        popq    %rdx
        popq    %rsi
        popq    %rdi
        popq    %rax
        popq    %r11                    /* 恢复 RFLAGS（sysretq 用） */
        popq    %rcx                    /* 恢复 RIP（sysretq 用） */
        movq    %r13, %rsp              /* 回到用户栈 */
        swapgs
        sysretq

/* 配置 MSR：STAR/LSTAR/FMASK，使 syscall 指令能进内核 */
        .globl  usermode_init_syscall
usermode_init_syscall:
        /* STAR: 0xC0000081 */
        movl    $0xC0000081, %ecx
        rdmsr
        /* STAR 布局：
         *   bits 47:32 = SYSCALL 目标 CS（内核代码段）= 0x08
         *   bits 63:48 = SYSRET 目标 CS - 16（用户代码段 = 0x18，减 16 = 0x08）
         * 两个选择子都填 0x08：
         *   内核 CS=0x08 → 内核 SS = CS+8 = 0x10（数据段）
         *   用户 CS = 0x18（用户代码），用户 SS = 0x20（用户数据）
         */
        movl    $0x00000008, %eax
        movl    $0x00080000, %edx
        wrmsr

        /* LSTAR: 0xC0000082 = syscall_entry 的完整 64 位地址
         * 注意：必须先用 64 位寄存器取地址再拆高/低 32 位；
         * 直接 movl + shrq 会把高位算成 0，导致 syscall 跳到截断地址。
         */
        movl    $0xC0000082, %ecx
        movabsq $syscall_entry, %rax
        movq    %rax, %rdx
        shrq    $32, %rdx
        wrmsr

        /* FMASK: 0xC0000084 = 进入时清除的标志位（IF|DF） */
        movl    $0xC0000084, %ecx
        movl    $0x300, %eax
        xorl    %edx, %edx
        wrmsr

        /* 读回 LSTAR 验证（调试） */
        movl    $0xC0000082, %ecx
        rdmsr
        movl    %eax, lstar_readback(%rip)
        movl    %edx, lstar_readback+4(%rip)
        ret

/*
 * kthread_return_to_kernel(u64 rip, u64 rsp)
 *
 * 从 ring0 的异常上下文直接跳回内核代码（仍在 ring0）：
 * 只构造 iretq 的三项帧（rip, cs, rflags），不涉及特权级切换。
 * 调用后 CPU 停在新的 rip/rsp 上，调用者（异常处理路径）不再返回。
 */
        .globl  kthread_return_to_kernel
kthread_return_to_kernel:
        /* rdi = 目标 rip，rsi = 目标 rsp */
        movq    %rsi, %rsp
        pushq   $0x202          /* RFLAGS */
        pushq   $0x08           /* CS：内核代码段 */
        pushq   %rdi            /* RIP */
        iretq
