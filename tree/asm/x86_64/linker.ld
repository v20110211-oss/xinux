OUTPUT_FORMAT("elf64-x86-64")
ENTRY(_start)
SECTIONS
{
    . = 0x100000;
    __kernel_start = .;
    .text : ALIGN(4096) {
        __text_start = .;
        /* Multiboot2 头必须位于前 32KiB */
        KEEP(*(.multiboot))
        KEEP(*(.text.boot))
        *(.text .text.*)
        __text_end = .;
    }
    .rodata : ALIGN(4096) {
        *(.rodata .rodata.*)
        __rodata_end = .;
    }
    .data : ALIGN(4096) {
        *(.data .data.*)
        __data_end = .;
    }
    .bss : ALIGN(4096) {
        __bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        __bss_end = .;
    }
    __kernel_end = .;
    /* 保留 PVH 引导 note（QEMU -kernel 需要它），其余 note 丢弃 */
    .note.Xen : { KEEP(*(.note.Xen)) }
    /DISCARD/ : { *(.comment) *(.eh_frame*) *(.note.gnu.property) *(.note.gnu.build-id) }
}
