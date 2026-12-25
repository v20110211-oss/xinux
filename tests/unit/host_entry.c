/* 主机侧整体联调入口：把内核启动链跑在宿主进程里
 * 只重定向 HAL 与几个必须在硬件上执行的接口，其余全部使用内核同一份代码。
 */
#include <xinux/types.h>
#include <xinux/hal.h>
#include <xinux/log.h>
#include <xinux/boot.h>
#include <stdio.h>
#include <stdlib.h>

void xinux_main(const xboot_params_t *bp);

static void host_putc(char c) { fputc(c, stdout); }
static unsigned g_ticks;
static int g_halted;

void xhal_early_init(const xboot_params_t *bp) { (void)bp; console_register(host_putc); }
void xhal_cpu_init(void) { g_ticks = 1; }
u32  xhal_cpu_id(void) { return 0; }
u64  xhal_cpu_count(void) { return 1; }
u64  xhal_ticks(void) { return g_ticks++; }
u64  xhal_cpu_hz(void) { return 1000000; }
void xhal_irq_init(void) {}
void xhal_irq_enable(void) {}
void xhal_irq_disable(void) {}
void xhal_wfi(void) {}
void xhal_mmu_init(void) {}
xaddr_t xhal_p2v(xaddr_t pa) { return pa; }
xaddr_t xhal_v2p(xvaddr_t va) { return va; }
void xhal_tlb_flush(void) {}

void xhal_halt(void) { g_halted = 1; exit(0); }
void xhal_reboot(void) { g_halted = 1; exit(0); }

void xpanic_halt(void)
{
    fprintf(stderr, "\n[host] 内核进入安全停机（xpanic）\n");
    exit(1);
}

int main(void)
{
    printf("=== Xinux 主机侧整体联调 ===\n");
    xinux_main(NULL);
    printf("=== 启动链返回（预期只经 xhal_halt 退出）===\n");
    return 0;
}
