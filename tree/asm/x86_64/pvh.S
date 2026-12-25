/* Xen PVH 引导头（也用于 QEMU -kernel 直接引导 ELF）
 *
 * QEMU 在 -kernel 模式下，对未压缩的 ELF 内核要求存在 PT_NOTE 的
 * XEN_ELFNOTE_PHYS32_ENTRY（type=18），否则报
 * "Error loading uncompressed kernel without PVH ELF Note"。
 *
 * 放置要求：必须在 ELF 前 8KiB 内、4 字节对齐（Xen 规范的 PVH note 放置建议）。
 */
        .section .note.Xen, "a", @note
        .align 4
        .long   4                 /* namesz "Xen\0" */
        .long   4                 /* descsz：一个 4 字节入口地址 */
        .long   18                /* XEN_ELFNOTE_PHYS32_ENTRY */
        .asciz  "Xen"
        .align 4
        .long   _start            /* 32 位物理入口 */
