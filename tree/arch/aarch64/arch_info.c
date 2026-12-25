/* AArch64 架构描述
 *
 * 注意 page_shift 由平台决定：QEMU virt 默认 4K，但部分 ARM 板是 16K/64K。
 * 这里声明 4K，真实值在 xhal_early_init 里由 ID_AA64MMFR0 校正。
 */
#include <xinux/xarch.h>
#include <xinux/hal.h>

static xarch_desc_t g_desc = {
    .name = "aarch64",
    .bits = 64,
    .page_shift = 12,
    .max_cpus = 256,
    .features = XARCH_F_NX | XARCH_F_IOMMU | XARCH_F_SMP | XARCH_F_HW_RNG,
    .kernel_base = 0x40080000,
    .pool_base = 0x48000000,
    .halt = xhal_halt,
};

const xarch_desc_t *xarch_self(void) { return &g_desc; }

/* 平台校正：把真实页大小写回描述表 */
void xarch_set_page_shift(u32 shift)
{
    if (shift >= 12 && shift <= 16) g_desc.page_shift = shift;
}
