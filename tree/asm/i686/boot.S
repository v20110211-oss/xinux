/* i686 引导入口（QEMU -kernel / multiboot2）。
 *
 * 进入条件：保护模式，eax=0x36d76289，ebx=multiboot2 info 物理地址。
 * i686 不做长模式切换：沿用 32 位既有的分页（PAE 关闭），恒等映射 0..1GiB。
 */
        .section .text.boot, "ax"
        .code32
        .globl _start
        .type _start, @function
_start:
        cli
        cld
        movl    $boot_stack_top, %esp
        movl    %ebx, %esi

        /* 串口最小初始化，保证 C 侧 console_register 前即可输出 */
        movw    $0x3F8, %dx
        xorl    %eax, %eax
        outb    %al, %dx

        call    build_pagetables
        movl    $page_dir, %eax
        movl    %eax, %cr3
        movl    %cr4, %eax
        andl    $~0x20, %eax             /* 不用 PAE（i686 无 NX 需求场景） */
        movl    %eax, %cr4
        movl    %cr0, %eax
        orl     $0x80010001, %eax        /* PG | WP | PE */
        movl    %eax, %cr0
        lgdt    gdt32_ptr
        ljmp    $0x08, $pm_entry

build_pagetables:
        /* 页目录：4MiB 大页（PSE），覆盖 0..4GiB 的前 1GiB 即够用 */
        movl    $0x83, %eax              /* P | RW | PS */
        movl    $page_dir, %ecx
        movl    $256, %edx               /* 256 * 4MiB = 1GiB */
1:      movl    %eax, (%ecx)
        addl    $0x400000, %eax
        addl    $4, %ecx
        decl    %edx
        jnz     1b
        /* 其余表项清零（已由 .bss 保证），开启 PSE */
        movl    %cr4, %eax
        orl     $0x10, %eax
        movl    %eax, %cr4
        ret

pm_entry:
        movl    $0x10, %eax
        movw    %ax, %ds
        movw    %ax, %es
        movw    %ax, %ss
        movw    %ax, %fs
        movw    %ax, %gs
        movl    $boot_stack_top, %esp
        subl    $8, %esp
        movl    $0, (%esp)               /* xboot_params_t* = NULL */
        call    xinux_main
1:      cli
        hlt
        jmp     1b

        .section .rodata
        .align 8
gdt32:
        .quad   0
        .quad   0x00CF9A000000FFFF       /* 0x08 32 位代码 */
        .quad   0x00CF92000000FFFF       /* 0x10 数据 */
gdt32_ptr:
        .word   gdt32_end - gdt32 - 1
        .long   gdt32
gdt32_end:

        .section .bss
        .align 4096
page_dir:   .space 4096
        .align 16
boot_stack: .space 16384
boot_stack_top:
