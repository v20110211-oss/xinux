/* 单元测试用的 HAL 桩：只提供纯逻辑模块需要的最小接口 */
#include <xinux/types.h>
#include <xinux/hal.h>
#include <xinux/log.h>
#include <stdio.h>

static unsigned g_t;

void xhal_early_init(const xboot_params_t *bp) { (void)bp; }
void xhal_cpu_init(void) { g_t = 1; }
u32  xhal_cpu_id(void) { return 0; }
u64  xhal_cpu_count(void) { return 1; }
u64  xhal_ticks(void) { return g_t++; }
u64  xhal_cpu_hz(void) { return 1000000; }
void xhal_irq_init(void) {}
void xhal_irq_enable(void) {}
void xhal_irq_disable(void) {}
void xhal_wfi(void) {}
void xhal_mmu_init(void) {}
xaddr_t xhal_p2v(xaddr_t pa) { return pa; }
xaddr_t xhal_v2p(xvaddr_t va) { return va; }
void xhal_tlb_flush(void) {}

void xhal_halt(void) { for (;;) { } }
void xhal_reboot(void) { for (;;) { } }
void xpanic_halt(void) { printf("\n[unit] panic\n"); for (;;) { } }
