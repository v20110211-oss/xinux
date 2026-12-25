/* XHAL —— RISC-V 64 实现
 *
 * 目标：QEMU virt。串口走 SBI legacy putchar，不直接碰 16550 寄存器，
 * 这样换到真实板卡只需换 SBI 实现。
 */
#include <xinux/types.h>
#include <xinux/hal.h>
#include <xinux/log.h>
#include <xinux/xconfig.h>

#define XARCH_NAME "riscv64"

#define SBI_CONSOLE_PUTCHAR 0x01
#define SBI_SRST            0x53525354

static long sbi_ecall(long eid, long a0, long a1, long a2)
{
    register long _a0 __asm__("a0") = a0;
    register long _a1 __asm__("a1") = a1;
    register long _a2 __asm__("a2") = a2;
    register long _a7 __asm__("a7") = eid;
    __asm__ volatile("ecall"
                     : "+r"(_a0), "+r"(_a1), "+r"(_a2), "+r"(_a7)
                     :
                     : "memory");
    return _a0;
}

static void sbi_putc(char c)
{
    if (c == '\n') (void)sbi_ecall(SBI_CONSOLE_PUTCHAR, '\r', 0, 0);
    (void)sbi_ecall(SBI_CONSOLE_PUTCHAR, (long)(unsigned char)c, 0, 0);
}

void xhal_early_init(const xboot_params_t *bp)
{
    (void)bp;
    console_register(sbi_putc);
}

static const u64 g_timebase = 10000000ULL;   /* QEMU virt 默认 10 MHz */

static u64 read_time(void)
{
    u64 v;
    __asm__ volatile("rdtime %0" : "=r"(v));
    return v;
}

void xhal_cpu_init(void) { }

u32 xhal_cpu_id(void)
{
    u64 v;
    __asm__ volatile("csrr %0, mhartid" : "=r"(v));
    return (u32)v;
}

u64 xhal_cpu_count(void) { return 1; }
u64 xhal_ticks(void) { return read_time() / (g_timebase / 1000000ULL); }
u64 xhal_cpu_hz(void) { return g_timebase; }

void xhal_irq_init(void) { }
void xhal_irq_enable(void) { __asm__ volatile("csrsi sstatus, 2"); }
void xhal_irq_disable(void) { __asm__ volatile("csrci sstatus, 2"); }
void xhal_wfi(void) { __asm__ volatile("wfi"); }

void xhal_mmu_init(void) { }
xaddr_t xhal_p2v(xaddr_t pa) { return pa; }
xaddr_t xhal_v2p(xvaddr_t va) { return va; }
void xhal_tlb_flush(void) { __asm__ volatile("sfence.vma zero, zero"); }

__noreturn void xhal_halt(void)
{
    (void)sbi_ecall(SBI_SRST, 0, 0, 0);      /* 正常关机 */
    for (;;) __asm__ volatile("wfi");
}

__noreturn void xhal_reboot(void)
{
    (void)sbi_ecall(SBI_SRST, 1, 0, 0);      /* 重启 */
    xhal_halt();
}

__noreturn void xpanic_halt(void)
{
    xlog_printf(XLOG_FATAL, "系统停机：安全停机状态");
    for (;;) __asm__ volatile("wfi");
}
