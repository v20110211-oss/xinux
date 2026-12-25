/* XIDT —— x86_64 中断描述符表（IDT）
 *
 * 把 asm/x86_64/ctx.S 里的 16 个异常桩注册进 IDT，使 #PF/#GP/#UD 等
 * 真正能进到 C 侧 xint_dispatch，而不是三重故障重启。
 *
 * 本阶段只挂异常（0..31），外部中断（APIC/PIC）留到 G3 第二阶段。
 */
#ifndef XINUX_XIDT_H
#define XINUX_XIDT_H
#include <xinux/types.h>
#include <xinux/error.h>

/* 需要 256 项：即使只填充前 32 项，也要给硬件一个完整的表 */
#define XIDT_ENTRIES 256

typedef struct {
    u16 off_low;
    u16 selector;
    u8  ist;
    u8  type_attr;
    u16 off_mid;
    u32 off_high;
    u32 zero;
} __attribute__((packed)) xidt_gate_t;

typedef struct {
    u16 limit;
    u64 base;
} __attribute__((packed)) xidt_ptr_t;

xstatus_t xidt_init(void);
/* 注册一个向量：handler 为汇编桩地址 */
xstatus_t xidt_set(u32 vector, void (*handler)(void), u8 dpl, u8 ist);
u32       xidt_count(void);

#endif
