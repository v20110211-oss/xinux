/* AArch64 上下文切换与异常入口
 *
 * xctx_t 布局（19 个 64 位槽，全部通用寄存器 + SP + PC + PSTATE）：
 *   0 x19  8 x20  16 x21  24 x22  32 x23  40 x24  48 x25  56 x26
 *   64 x27 72 x28 80 x29(fp) 88 x30(lr) 96 sp 104 pc 112 pstate
 */
        .text

        .globl xctx_switch
        .type  xctx_switch, %function
xctx_switch:
        /* x0 = old, x1 = new */
        mov     x2, sp
        stp     x19, x20, [x0, #0]
        stp     x21, x22, [x0, #16]
        stp     x23, x24, [x0, #32]
        stp     x25, x26, [x0, #48]
        stp     x27, x28, [x0, #64]
        stp     x29, x30, [x0, #80]
        str     x2,       [x0, #96]
        adr     x3, 1f
        str     x3,       [x0, #104]
        mrs     x4, spsr_el1
        str     x4,       [x0, #112]

        ldp     x19, x20, [x1, #0]
        ldp     x21, x22, [x1, #16]
        ldp     x23, x24, [x1, #32]
        ldp     x25, x26, [x1, #48]
        ldp     x27, x28, [x1, #64]
        ldp     x29, x30, [x1, #80]
        ldr     x2,       [x1, #96]
        mov     sp, x2
        ldr     x3,       [x1, #104]
        ldr     x4,       [x1, #112]
        msr     spsr_el1, x4
        br      x3
1:      ret
        .size   xctx_switch, . - xctx_switch

        .globl xthread_start_trampoline
xthread_start_trampoline:
        ldp     x0, x1, [sp], #16       /* entry, arg */
        blr     x0
        mov     x0, xzr
        bl      xthread_exit_by_ret
1:      wfe
        b       1b

/* 同步异常入口（svc / 缺页 / 未定义指令都从这里进） */
        .globl xint_entry_sync
xint_entry_sync:
        /* 保存现场到栈，交给 C 构造 frame */
        sub     sp, sp, #(32 * 8)
        stp     x0, x1,   [sp, #0]
        stp     x2, x3,   [sp, #16]
        stp     x4, x5,   [sp, #32]
        stp     x6, x7,   [sp, #48]
        stp     x8, x9,   [sp, #64]
        stp     x10, x11, [sp, #80]
        stp     x12, x13, [sp, #96]
        stp     x14, x15, [sp, #112]
        stp     x16, x17, [sp, #128]
        stp     x18, x19, [sp, #144]
        stp     x20, x21, [sp, #160]
        stp     x22, x23, [sp, #176]
        stp     x24, x25, [sp, #192]
        stp     x26, x27, [sp, #208]
        stp     x28, x29, [sp, #224]
        mrs     x0, esr_el1
        mrs     x1, elr_el1
        mrs     x2, far_el1
        mov     x3, sp
        bl      xint_enter_aarch64

        ldp     x0, x1,   [sp, #0]
        ldp     x2, x3,   [sp, #16]
        ldp     x4, x5,   [sp, #32]
        ldp     x6, x7,   [sp, #48]
        ldp     x8, x9,   [sp, #64]
        ldp     x10, x11, [sp, #80]
        ldp     x12, x13, [sp, #96]
        ldp     x14, x15, [sp, #112]
        ldp     x16, x17, [sp, #128]
        ldp     x18, x19, [sp, #144]
        ldp     x20, x21, [sp, #160]
        ldp     x22, x23, [sp, #176]
        ldp     x24, x25, [sp, #192]
        ldp     x26, x27, [sp, #208]
        ldp     x28, x29, [sp, #224]
        add     sp, sp, #(32 * 8)
        eret
