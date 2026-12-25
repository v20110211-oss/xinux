/* 主机侧架构描述：让 xarch_* 在测试里也有真实数据 */
#include <xinux/xarch.h>
#include <xinux/hal.h>

static const xarch_desc_t g_host = {
    .name = "host",
    .bits = 64,
    .page_shift = 12,
    .max_cpus = 8,
    .features = XARCH_F_NX,
    .kernel_base = 0,
    .pool_base = 0,
    .halt = xhal_halt,
};

const xarch_desc_t *xarch_self(void) { return &g_host; }
