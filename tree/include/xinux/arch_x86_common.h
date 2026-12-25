/* x86 系列（i686 / x86_64）共享的端口与串口原语 */
#ifndef XINUX_ARCH_X86_COMMON_H
#define XINUX_ARCH_X86_COMMON_H
#include <xinux/types.h>

__always_inline void outb(u16 port, u8 v) { __asm__ volatile("outb %0,%1" :: "a"(v), "Nd"(port)); }
__always_inline u8  inb(u16 port) { u8 v; __asm__ volatile("inb %1,%0" : "=a"(v) : "Nd"(port)); return v; }
__always_inline void outw(u16 port, u16 v) { __asm__ volatile("outw %0,%1" :: "a"(v), "Nd"(port)); }
__always_inline u16 inw(u16 port) { u16 v; __asm__ volatile("inw %1,%0" : "=a"(v) : "Nd"(port)); return v; }
__always_inline void outl(u16 port, u32 v) { __asm__ volatile("outl %0,%1" :: "a"(v), "Nd"(port)); }
__always_inline u32 inl(u16 port) { u32 v; __asm__ volatile("inl %1,%0" : "=a"(v) : "Nd"(port)); return v; }
__always_inline void io_wait(void) { outb(0x80, 0); }

#define COM1 0x3F8

__always_inline void serial_init(void)
{
    outb(COM1 + 1, 0x00);   /* 关闭中断 */
    outb(COM1 + 3, 0x80);   /* DLAB */
    outb(COM1 + 0, 0x01);   /* divisor 1 => 115200 */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);   /* 8N1 */
    outb(COM1 + 2, 0xC7);   /* FIFO */
    outb(COM1 + 4, 0x0B);   /* IRQs, RTS/DSR */
}

/* 发射一个字节：不含换行处理（与 serial_putc 分开，避免 always_inline 递归） */
__always_inline void serial_raw(char ch)
{
    int guard = 100000;
    while (!(inb(COM1 + 5) & 0x20) && guard-- > 0) { }
    outb(COM1, (u8)ch);
}

__always_inline void serial_putc(char c)
{
    if (c == '\n') serial_raw('\r');
    serial_raw(c);
}
#endif
