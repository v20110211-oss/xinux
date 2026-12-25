/* SMP AP 启动入口（x86_64）
 *
 * SIPI 把 AP 送到实模式物理地址 vec*4096（这里 vec=8 → 0x8000）。
 * 这段代码被 BSP 整段拷贝到 0x8000，所以里面的引用都必须是
 * **拷贝后地址**下的绝对地址（不能用符号相对寻址，否则会指回内核原位置）。
 *
 * 流程：实模式 → 保护模式（临时 GDT 在 0x8400）→ 长模式（用 BSP 的页表）
 *       → 跳到 xsmp_ap_entry（C 侧）
 */
        .text
        .code16
        .globl  smp_trampoline
smp_trampoline:
        /* 16 位实模式代码：直接用 .byte 写机器码，避免汇编器对操作数尺寸的误判 */
        .byte 0xfa                    /* cli */
        .byte 0x31, 0xc0              /* xor %ax, %ax */
        .byte 0xba, 0xf8, 0x03        /* mov $0x3F8, %dx */
        .byte 0xb0, 0x31              /* mov $'1', %al */
        .byte 0xee                    /* out %al, %dx */
        .byte 0x8e, 0xd8              /* mov %ax, %ds */
        .byte 0x8e, 0xc0              /* mov %ax, %es */
        .byte 0x8e, 0xd0              /* mov %ax, %ss */
        .byte 0xbc, 0x00, 0x84        /* mov $0x8400, %sp */

        /* lgdt [0x8000 + (smp_gdt_ptr - smp_trampoline)] */
        .byte 0x0f, 0x01, 0x16
        .word 0x8000 + (smp_gdt_ptr - smp_trampoline)

        .byte 0x0f, 0x20, 0xc0        /* mov %cr0, %eax */
        .byte 0x83, 0xc8, 0x01        /* or $1, %eax */
        .byte 0x0f, 0x22, 0xc0        /* mov %eax, %cr0 */

        /*
         * 16 位模式下的远跳转必须用「16 位偏移 + 16 位选择子」形式：
         *   ea <off16> <sel16>
         * 若写成 32 位偏移（.long），CPU 会按 16 位操作数大小读取，
         * 把偏移截断、把选择子读成垃圾 → #GP。
         * 目标地址 0x8021 < 65536，16 位够用。
         */
        .byte 0xea
        .word 0x8000 + (smp_pm - smp_trampoline)
        .word 0x08

        .code32
smp_pm:
        movl    $0x3F8, %edx
        movb    $0x32, %al
        outb    %al, %dx
        movl    $0x10, %eax
        movw    %ax, %ds
        movw    %ax, %es
        movw    %ax, %ss

        /* 用 BSP 的页表：PML4 地址由 BSP 写到 0x8000 偏移处 */
        movl    0x8900, %eax
        movl    %eax, %cr3

        movl    %cr4, %eax
        orl     $0x20, %eax
        movl    %eax, %cr4

        movl    $0xC0000080, %ecx
        rdmsr
        orl     $0x100, %eax
        wrmsr

        movl    %cr0, %eax
        orl     $0x80000001, %eax
        movl    %eax, %cr0
        ljmp    $0x08, $(0x8000 + (smp_lm - smp_trampoline))

        .code64
smp_lm:
        movl    $0x10, %eax
        movw    %ax, %ds
        movw    %ax, %es
        movw    %ax, %ss

        /* 栈顶由 BSP 写到 0x8910 */
        movq    0x8910, %rsp
        callq   xsmp_ap_entry

1:      hlt
        jmp     1b

        .globl  smp_trampoline_end
smp_trampoline_end:

        /* ---------------- 数据（被一起拷到 0x8000 之后） ---------------- */
        /* 把 GDT 放在 trampoline 起始 + 0x800，与 BSP 拷贝的 0x8800 对应
         * 这样 lgdt 的地址 0x8800 才是有效的。 */
        .org    0x800
        .align 16
        .globl  smp_gdt
smp_gdt:
        .quad   0
        .quad   0x00CF9A000000FFFF       /* 0x08：32 位代码段（保护模式用） */
        .quad   0x00CF92000000FFFF       /* 0x10：32 位数据段 */
smp_gdt_end:
        .globl  smp_gdt_end
smp_gdt_ptr:
        .word   smp_gdt_end - smp_gdt - 1
        .quad   0x8800                     /* GDT 被拷到 0x8800 */
        .globl  smp_gdt_ptr_end
smp_gdt_ptr_end:
