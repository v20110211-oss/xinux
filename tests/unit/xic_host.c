/* 主机侧 XIC 架构桩：模拟 16 个中断源，用于验证 xic.c 的通用逻辑 */
#include <xinux/xic.h>

static u16 g_en;
static u32 g_acked;
static u32 g_pending_irq = XIC_NO_IRQ;

xstatus_t xic_arch_init(void) { g_en = 0; g_acked = 0; g_pending_irq = XIC_NO_IRQ; return XOK; }

xstatus_t xic_arch_enable(u32 hw_irq, bool_t on)
{
    if (hw_irq > 15) return XE_RANGE;
    if (on) g_en |= (u16)(1u << hw_irq);
    else    g_en &= (u16)~(1u << hw_irq);
    return XOK;
}

xstatus_t xic_arch_ack(u32 hw_irq)
{
    if (hw_irq > 15) return XE_RANGE;
    g_acked++;
    g_pending_irq = XIC_NO_IRQ;
    return XOK;
}

u32 xic_arch_pending(void) { return g_pending_irq; }

const char *xic_arch_name(void) { return "host-mock"; }

/* 测试用：模拟一次中断到达 */
void xic_host_raise(u32 irq) { g_pending_irq = irq; }
