/* i686 上下文切换与中断入口（Assembly）
 *
 * 与 x86_64 版本的区别：
 *   * 只有 32 位寄存器（无 r8-r15）
 *   * 用 pusha/popa 保存调用者寄存器，切换只保存 callee-saved
 *   * 字符串传参走栈（cdecl），不是寄存器
 */
        .text

/* void xctx_switch(xctx_t *old, xctx_t *new)
 * 结构体布局（与 include/xinux/xctx.h 的 32 位版本一致）：
 *   0 esp  4 ebx  8 ebp  12 esi  16 edi  20 eip  24 eflags
 */
        .globl xctx_switch
        .type  xctx_switch, @function
xctx_switch:
        movl    4(%esp), %eax           /* old */
        movl    8(%esp), %edx           /* new */

        movl    %esp, 0(%eax)
        movl    %ebx, 4(%eax)
        movl    %ebp, 8(%eax)
        movl    %esi, 12(%eax)
        movl    %edi, 16(%eax)
        movl    $1f, 20(%eax)
        pushfl
        popl    %ecx
        movl    %ecx, 24(%eax)

        movl    4(%edx), %ebx
        movl    8(%edx), %ebp
        movl    12(%edx), %esi
        movl    16(%edx), %edi
        movl    0(%edx), %esp
        movl    24(%edx), %ecx
        pushl   %ecx
        popfl
        movl    20(%edx), %eax
        jmp     *%eax
1:      ret
        .size   xctx_switch, . - xctx_switch

        .globl xthread_start_trampoline
xthread_start_trampoline:
        movl    (%esp), %eax            /* entry */
        movl    4(%esp), %ecx           /* arg */
        addl    $8, %esp
        andl    $-16, %esp
        pushl   %ecx
        call    *%eax
        addl    $4, %esp
        pushl   %eax
        call    xthread_exit_by_ret
1:      hlt
        jmp     1b

/* 异常入口：统一压向量号后进 C */
        .globl xint_entry_noerr
xint_entry_noerr:
        pushl   $0
        jmp     xint_common
        .globl xint_entry_err
xint_entry_err:
        jmp     xint_common

xint_common:
        pushal
        movl    %esp, %eax
        pushl   %eax
        call    xint_enter_asm
        addl    $4, %esp
        popal
        addl    $8, %esp
        iret

.macro ISR n, err=0
        .globl  xisr\n
xisr\n:
        pushl   $\n
.if \err
        jmp     xint_entry_err
.else
        jmp     xint_entry_noerr
.endif
.endm
        ISR 0,0
        ISR 1,0
        ISR 2,0
        ISR 3,0
        ISR 4,0
        ISR 5,0
        ISR 6,0
        ISR 7,0
        ISR 8,1
        ISR 9,0
        ISR 10,1
        ISR 11,1
        ISR 12,1
        ISR 13,1
        ISR 14,1
        ISR 15,0
