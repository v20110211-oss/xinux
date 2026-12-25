/* x86_64 架构描述 */
#include <xinux/xarch.h>
#include <xinux/hal.h>

static const xarch_desc_t g_desc = {
    .name = "x86_64",
    .bits = 64,
    .page_shift = 12,
    .max_cpus = 256,
    .features = XARCH_F_NX | XARCH_F_SMEP | XARCH_F_IOMMU | XARCH_F_SMP,
    .kernel_base = 0x100000,
    .pool_base = 0x200000,
    .halt = xhal_halt,
};

const xarch_desc_t *xarch_self(void) { return &g_desc; }
