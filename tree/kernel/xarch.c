/* XARCH —— 架构信息统一访问 */
#include <xinux/xarch.h>
#include <xinux/log.h>

const xarch_desc_t *xarch_current(void)
{
    return xarch_self();
}

bool_t xarch_has(u32 feature)
{
    const xarch_desc_t *d = xarch_self();
    return d && (d->features & feature) != 0;
}

u32 xarch_page_size(void)
{
    const xarch_desc_t *d = xarch_self();
    if (!d) return 4096;
    return 1u << d->page_shift;
}

void xarch_report(void)
{
    const xarch_desc_t *d = xarch_self();
    if (!d) {
        xwarn("xarch: arch descriptor missing");
        return;
    }
    xprint("xarch: %s (%u-bit, page=%u, max_cpus=%u, features=%x)",
           d->name, (unsigned)d->bits, (unsigned)xarch_page_size(),
           (unsigned)d->max_cpus, (unsigned)d->features);
}
