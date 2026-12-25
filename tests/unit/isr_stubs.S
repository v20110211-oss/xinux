/* 主机侧测试用的 ISR 桩：真实实现只在 x86_64 的 asm/x86_64/ctx.S 里 */
        .text
.macro STUB n
        .globl xisr\n
xisr\n:
        ret
.endm
        STUB 0
        STUB 1
        STUB 2
        STUB 3
        STUB 4
        STUB 5
        STUB 6
        STUB 7
        STUB 8
        STUB 9
        STUB 10
        STUB 11
        STUB 12
        STUB 128
        STUB 13
        STUB 14
        STUB 15

        .globl xthread_start_trampoline
xthread_start_trampoline:
        ret

        .globl xctx_switch
xctx_switch:
        /* 主机侧不做真实切换：仅让链接通过，语义测试用假实现 */
        ret
