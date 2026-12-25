/* XIC —— RISC-V PLIC 实现（QEMU virt）
 *
 * PLIC 基址 0x0C000000，上下文 0 = hart0 的 S 态。
 * 关键：claim 之后必须 complete，否则该源永远不再触发。
 */
#include <xinux/xic.h>
#include <xinux/log.h>

#define PLIC_BASE      0x0C000000UL
#define PLIC_PRIORITY  ((volatile u32 *)(PLIC_BASE + 0x0000))
#define PLIC_PENDING   ((volatile u32 *)(PLIC_BASE + 0x1000))

#define PLIC_CTX       1                      /* hart0 S 态 */
#define PLIC_ENABLE    ((volatile u32 *)(PLIC_BASE + 0x2000 + 0x80 * PLIC_CTX))
#define PLIC_THRESHOLD (*(volatile u32 *)(PLIC_BASE + 0x200000 + 0x1000 * PLIC_CTX))
#define PLIC_CLAIM     (*(volatile u32 *)(PLIC_BASE + 0x200000 + 0x1000 * PLIC_CTX + 4))

static u32 g_last_claim;

xstatus_t xic_arch_init(void)
{
    /* 全部源先禁用（优先级 0） */
    for (u32 i = 1; i < 64; i++) PLIC_PRIORITY[i] = 0;
    PLIC_THRESHOLD = 0;
    g_last_claim = 0;
    return XOK;
}

xstatus_t xic_arch_enable(u32 hw_irq, bool_t on)
{
    if (hw_irq == 0 || hw_irq >= 1024) return XE_RANGE;
    u32 reg = hw_irq / 32;
    u32 bit = 1u << (hw_irq % 32);

    if (on) {
        PLIC_PRIORITY[hw_irq] = 1;
        PLIC_ENABLE[reg] |= bit;
    } else {
        PLIC_ENABLE[reg] &= ~bit;
        PLIC_PRIORITY[hw_irq] = 0;
    }
    return XOK;
}

xstatus_t xic_arch_ack(u32 hw_irq)
{
    (void)hw_irq;
    if (g_last_claim) {
        PLIC_CLAIM = g_last_claim;   /* complete */
        g_last_claim = 0;
    }
    return XOK;
}

u32 xic_arch_pending(void)
{
    u32 irq = PLIC_CLAIM;            /* claim */
    if (irq == 0) return XIC_NO_IRQ;
    g_last_claim = irq;
    return irq;
}

const char *xic_arch_name(void) { return "PLIC"; }
