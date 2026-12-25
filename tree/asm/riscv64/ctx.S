/* RISC-V 64 上下文切换（14 槽：s0-s11 + ra + sp）
 *   0 s0  8 s1  16 s2  24 s3  32 s4  40 s5  48 s6
 *   56 s7 64 s8 72 s9 80 s10 88 s11 96 ra 104 sp
 */
        .text
        .globl xctx_switch
xctx_switch:
        sd      s0,  0(a0)
        sd      s1,  8(a0)
        sd      s2, 16(a0)
        sd      s3, 24(a0)
        sd      s4, 32(a0)
        sd      s5, 40(a0)
        sd      s6, 48(a0)
        sd      s7, 56(a0)
        sd      s8, 64(a0)
        sd      s9, 72(a0)
        sd      s10, 80(a0)
        sd      s11, 88(a0)
        sd      sp, 104(a0)
        la      t0, 1f
        sd      t0, 96(a0)

        ld      s0,  0(a1)
        ld      s1,  8(a1)
        ld      s2, 16(a1)
        ld      s3, 24(a1)
        ld      s4, 32(a1)
        ld      s5, 40(a1)
        ld      s6, 48(a1)
        ld      s7, 56(a1)
        ld      s8, 64(a1)
        ld      s9, 72(a1)
        ld      s10, 80(a1)
        ld      s11, 88(a1)
        ld      sp, 104(a1)
        ld      t0, 96(a1)
        jr      t0
1:      ret

        .globl xthread_start_trampoline
xthread_start_trampoline:
        ld      t0, 0(sp)           /* entry */
        ld      a0, 8(sp)           /* arg */
        addi    sp, sp, 16
        jalr    t0
        li      a0, 0
        call    xthread_exit_by_ret
1:      wfi
        j       1b
