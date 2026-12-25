/* XCPU —— 运行时 CPU 检测
 *
 * 架构描述 xarch_desc_t 给的是编译期静态信息（名字、位宽、页大小），
 * 这里做的是**运行时**检测：厂商、型号、特性、拓扑。
 *
 * 拓扑信息是多核调度的前提：知道有几个逻辑处理器、怎么分组，
 * 才能决定启动哪些 AP、给每个核心分多少活。
 */
#ifndef XINUX_XCPU_H
#define XINUX_XCPU_H
#include <xinux/types.h>

/* CPU 特性位（由 CPUID 检测，未支持则为 0） */
#define XCPU_F_MMX        (1u << 0)
#define XCPU_F_SSE        (1u << 1)
#define XCPU_F_SSE2       (1u << 2)
#define XCPU_F_SSE3       (1u << 3)
#define XCPU_F_SSSE3      (1u << 4)
#define XCPU_F_SSE41      (1u << 5)
#define XCPU_F_SSE42      (1u << 6)
#define XCPU_F_AVX        (1u << 7)
#define XCPU_F_AVX2       (1u << 8)
#define XCPU_F_POPCNT     (1u << 9)
#define XCPU_F_TSC_DEADLINE (1u << 10)
#define XCPU_F_X2APIC     (1u << 11)
#define XCPU_F_HYPERVISOR (1u << 12)
#define XCPU_F_BMI1       (1u << 13)
#define XCPU_F_BMI2       (1u << 14)

typedef struct {
    char   vendor[13];      /* 12 字节厂商串 + NUL */
    char   brand[49];       /* 品牌串（品牌索引 0） */
    u32    family;
    u32    model;
    u32    stepping;
    u32    max_leaf;        /* CPUID 最大基础叶 */
    u32    features;        /* XCPU_F_* */
    u32    logical_per_pkg; /* 每封装逻辑处理器数 */
    u32    cores_per_pkg;   /* 每封装物理核数 */
    u32    smt_width;       /* 每核线程数 */
    u32    mp_present;      /* MP 表（APIC 枚举）是否可用 */
} xcpu_info_t;

/* 检测当前 CPU，结果写入 out；返回 0 成功 */
int  xcpu_detect(xcpu_info_t *out);

/* 探测可用的逻辑处理器数（MP 表 / ACPI MADT / 回退 1） */
u32  xcpu_count_logical(u32 *out_apic_ids, u32 max_ids);

/* 打印一行摘要 */
void xcpu_report(void);

#endif
