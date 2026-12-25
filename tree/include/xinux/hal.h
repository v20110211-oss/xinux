/* XHAL：架构相关的唯一出口。上层绝不允许直接写 CPU 指令或端口。 */
#ifndef XINUX_HAL_H
#define XINUX_HAL_H
#include <xinux/types.h>
#include <xinux/boot.h>

void xhal_early_init(const xboot_params_t *bp);   /* 串口/调试输出必须先就绪 */
void xhal_cpu_init(void);
u32  xhal_cpu_id(void);
u64  xhal_cpu_count(void);
u64  xhal_ticks(void);            /* 单调递增（频率实现定义） */
u64  xhal_cpu_hz(void);

/* 中断 */
void xhal_irq_init(void);
void xhal_irq_enable(void);
void xhal_irq_disable(void);
void xhal_wfi(void);

/* MMU */
void xhal_mmu_init(void);
xaddr_t xhal_p2v(xaddr_t pa);
xaddr_t xhal_v2p(xvaddr_t va);
void xhal_tlb_flush(void);

/* 停止 */
__noreturn void xhal_halt(void);
__noreturn void xhal_reboot(void);

#endif
