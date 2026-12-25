/* XIC —— 中断控制器统一抽象（spec/27）
 *
 * 内核主体只看到这些函数；底下是 PIC / GIC / PLIC 由架构实现决定。
 */
#ifndef XINUX_XIC_H
#define XINUX_XIC_H
#include <xinux/types.h>
#include <xinux/error.h>

#define XIC_NO_IRQ   0xFFFFu
#define XIC_TIMER_IRQ 32u          /* 统一编号：定时器 */

xstatus_t xic_init(void);
xstatus_t xic_enable(u32 irq);
xstatus_t xic_disable(u32 irq);
xstatus_t xic_ack(u32 irq);
u32       xic_pending(void);
u32       xic_count(void);
bool_t    xic_is_enabled(u32 irq);
const char *xic_backend_name(void);

#endif
