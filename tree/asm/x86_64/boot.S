/* x86_64 引导入口（QEMU -kernel / multiboot2）。
 *
 * 进入条件：保护模式，eax=0x36d76289，ebx=multiboot2 info 物理地址。
 * 离开条件：64 位长模式、恒等映射 0..1GiB（2MiB 大页）、xinux_main(rdi=xboot_params_t*)
 *   —— 当前阶段 bp 传 NULL，G14 的 XBA 引导器接管后再填真实参数。
 */
        .set MB2_MAGIC, 0x36d76289

        .section .text.boot, "ax"
        .code32
        .globl _start
        .type _start, @function
_start:
        cli
        cld
        movl    $boot_stack_top, %esp
        movl    %eax, %edi
        movl    %ebx, %esi
        call    x32_console_init
        call    x32_build_pagetables
        movl    $early_pml4, %eax       /* CR3 必须指向 PML4（不是 PDPT） */
        movl    %eax, %cr3
        movl    %cr4, %eax
        orl     $0x20, %eax              /* PAE */
        movl    %eax, %cr4
        movl    $0xC0000080, %ecx        /* EFER */
        rdmsr
        orl     $0x101, %eax             /* LME | SCE（SCE 让 syscall 指令可用） */
        wrmsr
        movl    %cr0, %eax
        orl     $0x80010001, %eax        /* PG | WP | PE */
        movl    %eax, %cr0
        lgdt    gdt64_ptr
        ljmpl   $0x08, $x64_entry

x32_console_init:
        movw    $0x3F8, %dx
        xorl    %eax, %eax
        outb    %al, %dx                 /* 关闭串口中断，后续由 C 侧完整初始化 */
        ret

/* PD 填 512 项 2MiB 大页：覆盖 0..1GiB 恒等映射。 */
x32_build_pagetables:
        movl    $0x87, %eax              /* P | RW | US | PS（US 让 ring3 可访问） */
        movl    $early_pd, %ecx
        movl    $512, %edx
1:      movl    %eax, (%ecx)
        movl    $0, 4(%ecx)
        addl    $0x200000, %eax
        addl    $8, %ecx
        decl    %edx
        jnz     1b
        movl    $early_pdpt, %eax
        orl     $0x7, %eax              /* P | RW | US */
        movl    %eax, early_pml4
        movl    $0, early_pml4+4
        movl    $early_pd, %eax
        orl     $0x7, %eax              /* P | RW | US */
        movl    %eax, early_pdpt
        movl    $0, early_pdpt+4

        /*
         * 额外映射 LAPIC 页（0xFEE00000）：
         *   IA32_APIC_BASE 默认在 0xFEE00000，不在 0..1GiB 恒等映射里。
         *   不映射就直接访问 = 缺页（实测 CR2=0xFEE000F0）。
         *
         *   0xFEE00000 的 PML4 索引 = 0xFEE00000 >> 39 = 3
         *                  PDPT 索引 = (0xFEE00000 >> 30) & 0x1FF = 0x3FB
         *                  PD   索引 = (0xFEE00000 >> 21) & 0x1FF = 0x1F0
         *   这里用一个独立的 PD 页（early_pd_lapic），只映射那一 2MiB。
         */
        /* 索引（已核算）：PML4=0, PDPT=3, PD=503 */
        movl    $early_pd_lapic, %eax
        orl     $0x7, %eax
        movl    %eax, early_pdpt + (3 * 8)
        movl    $0, early_pdpt + (3 * 8) + 4

        movl    $0xFEE00000, %ecx      /* LAPIC 物理地址 */
        movl    $0x87, %eax            /* P | RW | US | PS */
        orl     %ecx, %eax
        movl    %eax, early_pd_lapic + (503 * 8)
        movl    $0, early_pd_lapic + (503 * 8) + 4

        /*
         * 帧缓冲：QEMU std VGA 的 BAR0 = 0xFD000000。
         * 1024x768@32bpp 需要 3 MiB，但为了覆盖更高分辨率和双缓冲，
         * 这里按 16 MiB 映射（PD 索引 488..495，每项 2 MiB）。
         * 不映射的话第一次写像素就缺页（实测 CR2=0xFD000000）。
         */
        movl    $0xFD000000, %eax
        movl    $early_pd_lapic + (488 * 8), %ecx
        movl    $8, %edx
1:      movl    %eax, %ebx
        orl     $0x87, %ebx            /* P | RW | US | PS */
        movl    %ebx, (%ecx)
        movl    $0, 4(%ecx)
        addl    $0x200000, %eax
        addl    $8, %ecx
        decl    %edx
        jnz     1b
        ret

        .code64
x64_entry:
        movl    $0x10, %eax
        movw    %ax, %ds
        movw    %ax, %es
        movw    %ax, %ss
        movw    %ax, %fs
        movw    %ax, %gs
        movq    $boot_stack_top, %rsp
        xorl    %edi, %edi               /* xboot_params_t* = NULL（G14 前） */
        call    xinux_main
1:      cli
        hlt
        jmp     1b

        /* GDT 放在可写数据段：运行时要改 TSS 描述符的基址（0x28） */
        .section .data
        .align 16
        .globl  gdt64
gdt64:
        .quad   0
        .quad   0x00209A0000000000       /* 0x08 内核代码 DPL0 */
        .quad   0x0000920000000000       /* 0x10 内核数据 DPL0 */
        .quad   0x00CFFA000000FFFF       /* 0x18 用户代码 DPL3 */
        .quad   0x00CFF2000000FFFF       /* 0x20 用户数据 DPL3 */
        .quad   0x0000890000000000       /* 0x28 TSS（低 8 字节，64 位） */
        .quad   0                         /* 0x30 TSS 高 8 字节 */
gdt64_ptr:
        .word   gdt64_end - gdt64 - 1
        .quad   gdt64
gdt64_end:
        .align 16

        .section .bss
        .align 4096
early_pml4: .space 4096
early_pdpt: .space 4096
early_pd:   .space 4096
early_pd_lapic: .space 4096
        .align 16
boot_stack: .space 16384
boot_stack_top:

/* ---------------- TSS ---------------- */
        .section .bss
        .align 16
tss_slot:
        .space  104
        .align 16
tss_available:

        .section .text
        .globl  tss_load
tss_load:
        /* 入口：rdi = TSS 描述符在 GDT 中的选择子（0x28） */
        movq    %rdi, %rax
        ltr     %ax
        ret

        .globl  gdt_load
gdt_load:
        lgdt    (%rdi)
        ret
