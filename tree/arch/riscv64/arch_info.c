/* RISC-V 64 架构描述（RV64GC，Sv39 分页）
 *
 * 状态：架构描述已就位，引导与 HAL 待实现（spec/26 批次 2）。
 * 保留文件的目的：让"支持哪些架构"成为可编译、可查询的事实，
 * 而不是文档里的空头承诺。
 */
#include <xinux/xarch.h>
#include <xinux/hal.h>

static const xarch_desc_t g_desc = {
    .name = "riscv64",
    .bits = 64,
    .page_shift = 12,        /* Sv39 支持 4K/2M/1G */
    .max_cpus = 128,
    .features = XARCH_F_SMP | XARCH_F_NX,
    .kernel_base = 0x80200000,
    .pool_base = 0x90000000,
    .halt = xhal_halt,
};

const xarch_desc_t *xarch_self(void) { return &g_desc; }
