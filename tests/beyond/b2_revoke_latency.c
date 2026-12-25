/* B2 对照实验：撤销的即时性
 *
 * 命题：能力被撤销后，下一次访问立即失败，不需要进程配合、不需要额外系统调用。
 * 对照：Linux 下已打开的 fd 在内核侧权限变更后仍可继续用（惰性回收），
 *       撤销要靠进程自己 close。
 *
 * 测量：撤销前访问成功 → 撤销后同一句柄访问失败，中间无任何额外调用。
 */
#include <xinux/xhandle.h>
#include <xinux/xac.h>
#include <xinux/domains.h>
#include <xinux/abssl.h>
#include <stdio.h>

int main(void)
{
    xdomain_init(); xssl_early_init(); xssl_init(); xh_init();

    xdomain_t *d = NULL;
    xdomain_create(XDOMAIN_APP, &d);

    xcap_t cap = { .kind = XAC_KIND_READ, .object = 0x100, .ops = XAC_OP_READ, .revoked = 0 };
    xhandle_t h;
    xcap_t got;

    unsigned trials = 1000;
    unsigned before_ok = 0, after_blocked = 0;

    for (unsigned i = 0; i < trials; i++) {
        if (xh_grant(d->id, &cap, &h) != XOK) continue;

        /* 撤销前：必须可查 */
        if (xh_lookup(d->id, h, &got) == XOK) before_ok++;

        xh_revoke(h);

        /* 撤销后：下一次访问必须立刻失败（0 延迟、0 额外调用） */
        if (xh_lookup(d->id, h, &got) == XE_NOENT) after_blocked++;
    }

    printf("B2 撤销即时性对照实验\n");
    printf("  轮次            : %u\n", trials);
    printf("  撤销前可访问    : %u\n", before_ok);
    printf("  撤销后立即拒绝  : %u\n", after_blocked);
    printf("  结论            : %s\n",
           (before_ok == trials && after_blocked == trials)
               ? "通过（撤销 100% 立即生效）" : "失败");

    return (before_ok == trials && after_blocked == trials) ? 0 : 1;
}
