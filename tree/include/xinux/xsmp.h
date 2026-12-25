/* XSMP —— 多核（SMP）启动与同步
 *
 * 启动流程（x86_64）：
 *   BSP（引导处理器）
 *     → 检测可用逻辑处理器（MP 表 / ACPI MADT）
 *     → 给每个 AP 分配栈与启动信息
 *     → INIT-SIPI-SIPI 序列唤醒 AP
 *     → 等待 AP 报告"已上线"
 *
 * AP 进入后执行 ap_entry（在实模式下跑一段引导代码，切到保护模式，
 * 最后跳进内核 C 代码），然后进入自己的调度循环。
 */
#ifndef XINUX_XSMP_H
#define XINUX_XSMP_H
#include <xinux/types.h>

#define XSMP_MAX_CPUS 32u

typedef struct {
    u32 cpu_id;          /* 逻辑编号（0 = BSP） */
    u32 apic_id;         /* 物理 APIC ID */
    u32 online;          /* 是否已完成启动 */
    u32 ticks;           /* 该核心的调度计数 */
} xsmp_cpu_t;

/* 启动其余处理器；返回成功上线的 AP 数（不含 BSP） */
u32  xsmp_start_ap(void);

/* 当前逻辑处理器编号（BSP=0） */
u32  xsmp_cpu_id(void);

/* 已上线的处理器总数（含 BSP） */
u32  xsmp_online_count(void);

/* 查询某个处理器状态 */
const xsmp_cpu_t *xsmp_cpu(u32 id);

/* 打印多核摘要 */
void xsmp_report(void);

/* 由 AP 启动代码在完成初始化后调用 */
void xsmp_ap_ready(u32 apic_id);

#endif
