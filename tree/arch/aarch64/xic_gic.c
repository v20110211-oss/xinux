/* XIC —— GICv2 实现（QEMU virt 默认布局）
 *
 * distributor @0x08000000，CPU 接口 @0x08010000。
 * 关键：入口读 GICC_IAR，结束必须把**同一个值**写回 GICC_EOIR，
 * 否则中断不会重新触发。
 */
#include <xinux/xic.h>
#include <xinux/log.h>

#define GICD_BASE 0x08000000UL
#define GICC_BASE 0x08010000UL

#define GICD_CTLR       (*(volatile u32 *)(GICD_BASE + 0x000))
#define GICD_ISENABLER  ((volatile u32 *)(GICD_BASE + 0x100))
#define GICD_ICENABLER  ((volatile u32 *)(GICD_BASE + 0x180))
#define GICD_IPRIORITYR ((volatile u8  *)(GICD_BASE + 0x400))

#define GICC_CTLR  (*(volatile u32 *)(GICC_BASE + 0x00))
#define GICC_PMR   (*(volatile u32 *)(GICC_BASE + 0x04))
#define GICC_IAR   (*(volatile u32 *)(GICC_BASE + 0x0C))
#define GICC_EOIR  (*(volatile u32 *)(GICC_BASE + 0x10))

#define GIC_SPI_BASE 32        /* 共享外设中断起始号 */
#define GIC_LAST_IAR 1023      /* 伪中断 */

static u32 g_last_iar = GIC_LAST_IAR;

xstatus_t xic_arch_init(void)
{
    GICD_CTLR = 0;                 /* 先关，避免配置期间投递 */
    GICC_CTLR = 0;

    /* 所有 SPI 优先级设为中等（0xA0），0 表示最高 */
    for (u32 i = GIC_SPI_BASE; i < GIC_SPI_BASE + 128; i++)
        GICD_IPRIORITYR[i] = 0xA0;

    GICC_PMR = 0xF0;               /* 允许所有优先级 */
    GICD_CTLR = 1;
    GICC_CTLR = 1;
    return XOK;
}

xstatus_t xic_arch_enable(u32 hw_irq, bool_t on)
{
    if (hw_irq >= 1020) return XE_RANGE;
    u32 reg = hw_irq / 32;
    u32 bit = 1u << (hw_irq % 32);

    if (on) {
        GICD_IPRIORITYR[hw_irq] = 0xA0;
        GICD_ISENABLER[reg] = bit;
    } else {
        GICD_ICENABLER[reg] = bit;
    }
    return XOK;
}

xstatus_t xic_arch_ack(u32 hw_irq)
{
    /* 写回 IAR 里的完整值（含 CPU ID 字段），不是裸的中断号 */
    GICC_EOIR = g_last_iar ? g_last_iar : hw_irq;
    return XOK;
}

u32 xic_arch_pending(void)
{
    u32 iar = GICC_IAR;
    u32 id = iar & 0x3FF;
    if (id >= GIC_LAST_IAR) return XIC_NO_IRQ;
    g_last_iar = iar;
    return id;
}

const char *xic_arch_name(void) { return "GICv2"; }
