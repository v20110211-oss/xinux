/* aarch64 引导入口（QEMU -M virt -kernel，等效 Linux Image 启动协议）。
 *
 * 进入条件：MMU 关闭，x0 = 设备树(DTB)物理地址，代码按 2MiB 对齐装载于 0x40080000。
 * 离开条件：MMU 开启（TTBR0，恒等映射 0..1GiB，2MiB 块），栈就绪，xinux_main(x0=NULL)。
 *
 * 说明：本阶段不解析 DTB；G14 的 XBA 引导器接管后由 C 侧完成设备树解析。
 */
        .set    KERNEL_BASE, 0x40080000
        .set    PTE_TABLE,   0x701              /* 有效|块|AF|Inner|Normal|RW */
        .set    PTE_DEVICE,  0x405              /* 有效|块|AF|AttrIndx=1(Device) */

        .section .text.boot, "ax"
        .globl _start
_start:
        /* 只有 CPU0 继续（PS 置位者） */
        mrs     x1, mpidr_el1
        and     x1, x1, #0xFF
        cbnz    x1, park

        /* 先关 MMU、关缓存 */
        mrs     x1, sctlr_el1
        bic     x1, x1, #(1 << 0)           /* M */
        bic     x1, x1, #(1 << 2)           /* C */
        bic     x1, x1, #(1 << 12)          /* I */
        msr     sctlr_el1, x1
        isb

        ldr     x2, =__stack_top
        mov     sp, x2

        /* EL2/EL3 降到 EL1（有无均安全） */
        mrs     x3, CurrentEL
        lsr     x3, x3, #2
        cmp     x3, #2
        b.eq    from_el2
        cmp     x3, #3
        b.eq    from_el3
        b       el1_ready

from_el2:
        mov     x4, #(1 << 31)              /* HCR_EL2.RW = 1 */
        msr     hcr_el2, x4
        mov     x4, #0x3c5                  /* EL1h, DAIF 全屏蔽 */
        msr     spsr_el2, x4
        adr     x4, el1_ready
        msr     elr_el2, x4
        eret

from_el3:
        mov     x4, #(1 << 31)
        msr     scr_el3, x4
        mov     x4, #0x3c5
        msr     spsr_el3, x4
        adr     x4, el1_ready
        msr     elr_el3, x4
        eret

el1_ready:
        msr     daifset, #0xf

        /* 建立 2MiB 块映射：0..1GiB 恒等，MT_NORMAL */
        ldr     x5, =l1_table
        mov     x6, #0                      /* i */
        mov     x7, #0                      /* 物理地址 */
map_loop:
        cmp     x6, #512
        b.eq    map_done
        lsl     x8, x7, #21
        orr     x8, x8, #PTE_TABLE
        str     x8, [x5, x6, lsl #3]
        add     x7, x7, #1
        add     x6, x6, #1
        b       map_loop
map_done:
        /* 前 2MiB 改为设备内存属性（串口 PL011） */
        mov     x8, #PTE_DEVICE
        str     x8, [x5]

        /* MAIR：Attr0=Normal WB, Attr1=Device-nGnRnE */
        mov     x9, #0xFF
        msr     mair_el1, x9
        /* TCR：T0SZ=25(512GiB), 内层可缓存, 4K 粒度, 不启用 TTBR1 走表 */
        ldr     x10, =((25) | (1 << 8) | (1 << 10) | (3 << 12) | (1 << 14) | \
                       (1 << 23) | (1 << 26))
        msr     tcr_el1, x10
        isb

        ldr     x5, =l1_table
        msr     ttbr0_el1, x5
        tlbi    vmalle1
        dsb     sy
        isb

        mrs     x1, sctlr_el1
        orr     x1, x1, #(1 << 0)           /* M */
        orr     x1, x1, #(1 << 2)           /* C */
        orr     x1, x1, #(1 << 12)          /* I */
        msr     sctlr_el1, x1
        isb

        /* 清 .bss */
        ldr     x2, =__bss_start
        ldr     x3, =__bss_end
bss_loop:
        cmp     x2, x3
        b.hs    bss_done
        str     xzr, [x2], #8
        b       bss_loop
bss_done:
        ldr     x2, =__stack_top
        mov     sp, x2
        mov     x0, #0                      /* xboot_params_t* = NULL */
        bl      xinux_main
park:
        wfe
        b       park

        .section .bss
        .align 12
l1_table:   .space 4096
        .align 12
__stack_bottom:
        .space 16384
        .align 12
__stack_top:
