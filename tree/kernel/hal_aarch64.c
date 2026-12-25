/* XHAL —— AArch64 实现
 *
 * 目标平台：QEMU virt / ARMv8 通用平台（PL011 串口 @0x09000000）。
 * 所有硬件地址集中在本文件顶部，换平台只改这里。
 */
#include <xinux/types.h>
#include <xinux/hal.h>
#include <xinux/log.h>
#include <xinux/xconfig.h>

#define XARCH_NAME "aarch64"

#define PL011_BASE   0x09000000UL
#define PL011_DR     (*(volatile u32 *)(PL011_BASE + 0x00))
#define PL011_FR     (*(volatile u32 *)(PL011_BASE + 0x18))
#define PL011_IBRD   (*(volatile u32 *)(PL011_BASE + 0x24))
#define PL011_FBRD   (*(volatile u32 *)(PL011_BASE + 0x28))
#define PL011_LCRH   (*(volatile u32 *)(PL011_BASE + 0x2C))
#define PL011_CR     (*(volatile u32 *)(PL011_BASE + 0x30))
#define PL011_IMSC   (*(volatile u32 *)(PL011_BASE + 0x38))
#define PL011_ICR    (*(volatile u32 *)(PL011_BASE + 0x44))

#define FR_TXFF  (1u << 5)

static u64 g_cntfrq = 0;

static void pl011_init(void)
{
    PL011_CR = 0;
    PL011_IMSC = 0;
    PL011_ICR = 0x7FF;
    PL011_IBRD = 13;                    /* 24MHz/(16*115200) ≈ 13.02 */
    PL011_FBRD = 1;
    PL011_LCRH = (3u << 5);             /* 8N1 + FIFO */
    PL011_CR = (1u << 0) | (1u << 8) | (1u << 9);
}

static void pl011_putc(char c)
{
    if (c == '\n') pl011_putc('\r');
    int guard = 200000;
    while ((PL011_FR & FR_TXFF) && guard-- > 0) { }
    PL011_DR = (u32)(u8)c;
}

void xhal_early_init(const xboot_params_t *bp)
{
    (void)bp;
    pl011_init();
    console_register(pl011_putc);
}

static u64 read_cntfrq(void)
{
    u64 v;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(v));
    return v;
}

static u64 read_cntpct(void)
{
    u64 v;
    __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(v));
    return v;
}

void xhal_cpu_init(void)
{
    g_cntfrq = read_cntfrq();
    if (!g_cntfrq) g_cntfrq = 62500000ULL;
}

u32 xhal_cpu_id(void)
{
    u64 mpidr;
    __asm__ volatile("mrs %0, mpidr_el1" : "=r"(mpidr));
    return (u32)(mpidr & 0xFFu);
}

u64 xhal_cpu_count(void) { return 1; }

u64 xhal_ticks(void)
{
    u64 hz = g_cntfrq ? g_cntfrq : read_cntfrq();
    if (!hz) return 0;
    u64 per_us = hz / 1000000ULL;
    if (!per_us) per_us = 1;
    return read_cntpct() / per_us;
}

u64 xhal_cpu_hz(void) { return g_cntfrq; }

void xhal_irq_init(void) { }
void xhal_irq_enable(void) { __asm__ volatile("msr daifclr, #0xf"); }
void xhal_irq_disable(void) { __asm__ volatile("msr daifset, #0xf"); }
void xhal_wfi(void) { __asm__ volatile("wfi"); }

void xhal_mmu_init(void) { }
xaddr_t xhal_p2v(xaddr_t pa) { return pa; }
xaddr_t xhal_v2p(xvaddr_t va) { return va; }

void xhal_tlb_flush(void)
{
    __asm__ volatile("dsb ishst; tlbi vmalle1; dsb ish; isb");
}

__noreturn void xhal_halt(void)
{
    for (;;) __asm__ volatile("wfi");
}

__noreturn void xhal_reboot(void)
{
    /* PSCI SYSTEM_RESET（QEMU virt 支持） */
    register u64 x0 __asm__("x0") = 0x84000009ULL;
    __asm__ volatile("hvc #0" : : "r"(x0) : "memory");
    xhal_halt();
}

__noreturn void xpanic_halt(void)
{
    xlog_printf(XLOG_FATAL, "系统停机：安全停机状态");
    for (;;) __asm__ volatile("wfi");
}
