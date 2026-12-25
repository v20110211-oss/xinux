/* i686 架构描述 */
#include <xinux/xarch.h>
#include <xinux/hal.h>

static const xarch_desc_t g_desc = {
    .name = "i686",
    .bits = 32,
    .page_shift = 12,
    .max_cpus = 32,
    .features = XARCH_F_NX | XARCH_F_SMP,
    .kernel_base = 0x100000,
    .pool_base = 0x200000,
    .halt = xhal_halt,
};

const xarch_desc_t *xarch_self(void) { return &g_desc; }
