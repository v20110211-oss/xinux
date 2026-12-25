/* XIC —— 中断控制器通用逻辑
 *
 * 各架构通过 xic_arch_* 钩子提供底层操作；本文件负责：
 *   * 统一编号 → 架构编号的映射
 *   * 使能位图与计数
 *   * 越界与未使能保护
 */
#include <xinux/xic.h>
#include <xinux/log.h>
#include <xinux/abssl.h>

#define XIC_MAX_IRQ 256

/* 架构提供 */
xstatus_t   xic_arch_init(void);
xstatus_t   xic_arch_enable(u32 hw_irq, bool_t on);
xstatus_t   xic_arch_ack(u32 hw_irq);
u32         xic_arch_pending(void);
const char *xic_arch_name(void);

/* 逻辑编号 → 硬件编号（目前 1:1；x86 PIC 重映射后保持连续） */
#define XIC_TO_HW(irq) ((u32)(irq))

static u8 g_enabled[XIC_MAX_IRQ / 8];
static u32 g_count;
static bool_t g_inited;

static bool_t get_bit(u32 i) { return (g_enabled[i / 8] >> (i % 8)) & 1u; }
static void set_bit(u32 i, int on)
{
    if (on) g_enabled[i / 8] |= (u8)(1u << (i % 8));
    else    g_enabled[i / 8] &= (u8)~(1u << (i % 8));
}

xstatus_t xic_init(void)
{
    for (u32 i = 0; i < sizeof g_enabled; i++) g_enabled[i] = 0;
    g_count = 0;
    xstatus_t rc = xic_arch_init();
    if (rc != XOK) {
        xwarn("xic: arch controller init failed (%d)", rc);
        return rc;
    }
    g_inited = true;
    xprint("xic: %s ready", xic_arch_name());
    return XOK;
}

xstatus_t xic_enable(u32 irq)
{
    if (!g_inited) return XE_STATE;
    if (irq >= XIC_MAX_IRQ) return XE_RANGE;
    xstatus_t rc = xic_arch_enable(XIC_TO_HW(irq), true);
    if (rc == XOK) set_bit(irq, 1);
    return rc;
}

xstatus_t xic_disable(u32 irq)
{
    if (!g_inited) return XE_STATE;
    if (irq >= XIC_MAX_IRQ) return XE_RANGE;
    xstatus_t rc = xic_arch_enable(XIC_TO_HW(irq), false);
    if (rc == XOK) set_bit(irq, 0);
    return rc;
}

/* 应答：必须在业务处理完之后调用（spec/27 §7.2） */
xstatus_t xic_ack(u32 irq)
{
    if (!g_inited) return XE_STATE;
    if (irq >= XIC_MAX_IRQ) return XE_RANGE;
    if (!get_bit(irq)) {
        /* 未使能的中断竟被应答：属于控制器或分发逻辑的缺陷，记账 */
        xssl_record(XSSL_EV_ANOMALY, 0x1C0 | irq, 0);
        return XE_STATE;
    }
    g_count++;
    return xic_arch_ack(XIC_TO_HW(irq));
}

u32 xic_pending(void)
{
    if (!g_inited) return XIC_NO_IRQ;
    return xic_arch_pending();
}

u32 xic_count(void) { return g_count; }

bool_t xic_is_enabled(u32 irq)
{
    if (irq >= XIC_MAX_IRQ) return false;
    return get_bit(irq);
}

const char *xic_backend_name(void) { return xic_arch_name(); }
