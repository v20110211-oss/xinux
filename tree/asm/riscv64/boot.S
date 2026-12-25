/* RISC-V 64 引导入口（QEMU virt，OpenSBI 之后进入 S 态）
 *
 * 进入条件：a0 = hartid，a1 = 设备树物理地址（FDT）
 * 离开条件：栈就绪，跳转 xinux_main
 */
        .section .text.boot, "ax"
        .globl _start
_start:
        bnez    a0, park            /* 只用 hart 0 */

        la      sp, __stack_top

        /* 清 .bss */
        la      t0, __bss_start
        la      t1, __bss_end
1:      bgeu    t0, t1, 2f
        sd      zero, 0(t0)
        addi    t0, t0, 8
        j       1b
2:
        li      a0, 0
        call    xinux_main
park:
        wfi
        j       park

        .section .bss
        .align 12
__stack_bottom:
        .space 16384
        .align 12
__stack_top:
