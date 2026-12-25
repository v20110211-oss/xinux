/* XARCH —— 架构注册表（spec/26）
 *
 * 每个架构提供一份 xarch_desc_t，内核通过 xarch_current() 查询，
 * 而不是到处写 #ifdef XARCH_*。
 */
#ifndef XINUX_XARCH_H
#define XINUX_XARCH_H
#include <xinux/types.h>
#include <xinux/boot.h>

/* 架构特性位 */
#define XARCH_F_SMP         (1u << 0)
#define XARCH_F_NX          (1u << 1)
#define XARCH_F_SMEP        (1u << 2)
#define XARCH_F_IOMMU       (1u << 3)
#define XARCH_F_HW_RNG      (1u << 4)
#define XARCH_F_BIG_ENDIAN  (1u << 5)

typedef struct {
    const char *name;
    u32   bits;
    u32   page_shift;
    u32   max_cpus;
    u32   features;
    u64   kernel_base;
    u64   pool_base;
    void (*halt)(void);
} xarch_desc_t;

/* 由每个 arch/<name>/arch_info.c 提供 */
const xarch_desc_t *xarch_self(void);

/* 内核内统一访问点 */
const xarch_desc_t *xarch_current(void);
bool_t xarch_has(u32 feature);
u32    xarch_page_size(void);

#endif

/* 启动时打印架构摘要 */
void xarch_report(void);

/* AArch64：平台可根据 ID_AA64MMFR0 校正页大小 */
void xarch_set_page_shift(u32 shift);
