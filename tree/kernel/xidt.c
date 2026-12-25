/* XIDT —— 中断描述符表实现 */
#include <xinux/xidt.h>
#include <xinux/log.h>

/* 来自 asm/x86_64/ctx.S 的异常桩 */
extern void xisr0(void);
extern void xisr1(void);
extern void xisr2(void);
extern void xisr3(void);
extern void xisr4(void);
extern void xisr5(void);
extern void xisr6(void);
extern void xisr7(void);
extern void xisr8(void);
extern void xisr9(void);
extern void xisr10(void);
extern void xisr11(void);
extern void xisr12(void);
extern void xisr13(void);
extern void xisr14(void);
extern void xisr15(void);

static xidt_gate_t g_idt[XIDT_ENTRIES] __attribute__((aligned(16)));
static xidt_ptr_t g_idtp;
static u32 g_registered;

/* 内核代码段选择子（与 boot.S 的 GDT 一致：0x08） */
#define KERNEL_CS 0x08

/* 类型：存在 + DPL + 64 位中断门 (0xE) */
#define GATE_INTERRUPT 0x8E

xstatus_t xidt_set(u32 vector, void (*handler)(void), u8 dpl, u8 ist)
{
    if (vector >= XIDT_ENTRIES) return XE_RANGE;
    if (!handler) return XE_INVAL;

    u64 addr = (u64)(unsigned long)handler;
    xidt_gate_t *g = &g_idt[vector];
    g->off_low = (u16)(addr & 0xFFFF);
    g->selector = KERNEL_CS;
    g->ist = (u8)(ist & 0x7);
    g->type_attr = (u8)(GATE_INTERRUPT | ((dpl & 0x3) << 5));
    g->off_mid = (u16)((addr >> 16) & 0xFFFF);
    g->off_high = (u32)((addr >> 32) & 0xFFFFFFFF);
    g->zero = 0;
    return XOK;
}

xstatus_t xidt_init(void)
{
    /* 全表先填成"不存在"，避免未处理向量被误当成有效入口 */
    for (u32 i = 0; i < XIDT_ENTRIES; i++) {
        xidt_gate_t *g = &g_idt[i];
        g->off_low = 0;
        g->selector = 0;
        g->ist = 0;
        g->type_attr = 0;
        g->off_mid = 0;
        g->off_high = 0;
        g->zero = 0;
    }
    g_registered = 0;

    /* 0..15：CPU 异常，DPL=0（内核态才能触发；#BP/#OF 以后可放开给用户态） */
    void (*const stubs[16])(void) = {
        xisr0, xisr1, xisr2, xisr3, xisr4, xisr5, xisr6, xisr7,
        xisr8, xisr9, xisr10, xisr11, xisr12, xisr13, xisr14, xisr15
    };
    for (u32 i = 0; i < 16; i++) {
        xstatus_t rc = xidt_set(i, stubs[i], (i == 3 || i == 4) ? 3 : 0, 0);
        if (rc != XOK) return rc;
        g_registered++;
    }

    g_idtp.limit = (u16)(sizeof(g_idt) - 1);
    g_idtp.base = (u64)(unsigned long)g_idt;

#if !defined(XINUX_HOST_TEST)
    __asm__ volatile("lidt %0" :: "m"(g_idtp));
#endif
    xprint("xidt: %u exception vectors loaded", (unsigned)g_registered);
    return XOK;
}

u32 xidt_count(void) { return g_registered; }

/* 给 int 0x80 安装用户态可用的门（DPL=3），用于软件中断形式的系统调用 */
extern void xisr128(void);
xstatus_t xidt_set_user_gate(u32 vec)
{
    if (vec >= XIDT_ENTRIES) return XE_INVAL;
    xidt_gate_t *g = &g_idt[vec];
    u64 addr = (u64)(unsigned long)xisr128;
    g->off_low  = (u16)(addr & 0xFFFF);
    g->selector = 0x08;
    g->ist      = 0;
    g->type_attr = 0xEE;          /* P=1, DPL=3, type=0xE（64 位中断门） */
    g->off_mid  = (u16)((addr >> 16) & 0xFFFF);
    g->off_high = (u32)(addr >> 32);
    g->zero     = 0;
    return XOK;
}
