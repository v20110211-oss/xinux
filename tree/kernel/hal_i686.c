/* XHAL —— i686 实现
 *
 * 目标平台：传统 PC / QEMU q35（8259 未启用，早期只用 COM1 串口）。
 */
#include <xinux/types.h>
#include <xinux/hal.h>
#include <xinux/log.h>
#include <xinux/arch_x86_common.h>

#define XARCH_NAME "i686"

static u64 g_ticks = 0;

void xhal_early_init(const xboot_params_t *bp)
{
    (void)bp;
    serial_init();
    console_register(serial_putc);
}

void xhal_cpu_init(void) { g_ticks = 1; }

u32 xhal_cpu_id(void) { return 0; }
u64 xhal_cpu_count(void) { return 1; }
u64 xhal_ticks(void) { return g_ticks++; }
u64 xhal_cpu_hz(void) { return 0; }

void xhal_irq_init(void) { }
void xhal_irq_enable(void) { __asm__ volatile("sti"); }
void xhal_irq_disable(void) { __asm__ volatile("cli"); }
void xhal_wfi(void) { __asm__ volatile("hlt"); }

void xhal_mmu_init(void) { }
xaddr_t xhal_p2v(xaddr_t pa) { return pa; }
xaddr_t xhal_v2p(xvaddr_t va) { return va; }
void xhal_tlb_flush(void)
{
    u32 cr3;
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    __asm__ volatile("mov %0, %%cr3" : : "r"(cr3) : "memory");
}

__noreturn void xhal_halt(void)
{
    for (;;) __asm__ volatile("cli; hlt");
}

__noreturn void xhal_reboot(void)
{
    int guard = 100000;
    while ((inb(0x64) & 0x02) && guard-- > 0) { }
    outb(0x64, 0xFE);
    xhal_halt();
}

__noreturn void xpanic_halt(void)
{
    xlog_printf(XLOG_FATAL, "系统停机：安全停机状态");
    for (;;) __asm__ volatile("cli; hlt");
}
