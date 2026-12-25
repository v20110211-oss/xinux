/* XIC —— 8259 PIC 实现（x86_64 与 i686 共用）
 *
 * 关键：必须重映射向量。
 * PC 上 PIC 默认向量 0x08-0x0F 与 CPU 异常（#DE=0, #DF=8, ...）重叠，
 * 不重映射时定时器中断会被当成异常处理，直接崩溃。
 */
#include <xinux/xic.h>
#include <xinux/arch_x86_common.h>
#include <xinux/log.h>

#define PIC1_CMD  0x20
#define PIC1_DATA 0x21
#define PIC2_CMD  0xA0
#define PIC2_DATA 0xA1

#define PIC_ICW1_INIT 0x11
#define PIC_ICW4_8086 0x01

#define PIC_OFFSET_MASTER 0x20
#define PIC_OFFSET_SLAVE  0x28

static u16 g_mask = 0xFFFF;   /* 1 = 屏蔽 */

static void pic_remap(void)
{
    outb(PIC1_CMD, PIC_ICW1_INIT); io_wait();
    outb(PIC2_CMD, PIC_ICW1_INIT); io_wait();

    outb(PIC1_DATA, PIC_OFFSET_MASTER); io_wait();
    outb(PIC2_DATA, PIC_OFFSET_SLAVE);  io_wait();

    outb(PIC1_DATA, 0x04); io_wait();   /* 从片挂在主片 IRQ2 */
    outb(PIC2_DATA, 0x02); io_wait();

    outb(PIC1_DATA, PIC_ICW4_8086); io_wait();
    outb(PIC2_DATA, PIC_ICW4_8086); io_wait();

    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);
}

static void pic_apply_mask(void)
{
    outb(PIC1_DATA, (u8)(g_mask & 0xFF));
    outb(PIC2_DATA, (u8)((g_mask >> 8) & 0xFF));
}

xstatus_t xic_arch_init(void)
{
    g_mask = 0xFFFF;
    pic_remap();
    pic_apply_mask();
    return XOK;
}

xstatus_t xic_arch_enable(u32 hw_irq, bool_t on)
{
    if (hw_irq > 15) return XE_RANGE;

    if (on) {
        g_mask &= (u16)~(1u << hw_irq);
        if (hw_irq >= 8) g_mask &= (u16)~(1u << 2);   /* 级联线 */
    } else {
        g_mask |= (u16)(1u << hw_irq);
    }
    pic_apply_mask();
    return XOK;
}

xstatus_t xic_arch_ack(u32 hw_irq)
{
    if (hw_irq > 15) return XE_RANGE;
    if (hw_irq >= 8) outb(PIC2_CMD, 0x20);
    outb(PIC1_CMD, 0x20);
    return XOK;
}

u32 xic_arch_pending(void)
{
    outb(PIC1_CMD, 0x0B);
    u8 isr = inb(PIC1_CMD);
    for (u32 i = 0; i < 8; i++)
        if (isr & (1u << i)) return i;

    outb(PIC2_CMD, 0x0B);
    u8 isr2 = inb(PIC2_CMD);
    for (u32 i = 0; i < 8; i++)
        if (isr2 & (1u << i)) return 8 + i;
    return XIC_NO_IRQ;
}

const char *xic_arch_name(void) { return "8259 PIC"; }
