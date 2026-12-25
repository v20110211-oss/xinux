/* B1 对照实验：句柄世代号 vs 文件描述符 ABA
 *
 * 命题：槽位复用时，旧句柄必须永久失效（命中率 0）。
 * 对照：Linux fd 复用小整数，close 后 reopen 会拿到同一个 fd 编号，
 *       持有旧 fd 的代码会误操作到新资源（真实 CVE 类别）。
 *
 * 本程序用 Xinux 的 XHANDLE 做 10^5 次 grant/revoke/复用，统计旧句柄命中次数。
 * 期望：hits == 0。
 */
#include <xinux/xhandle.h>
#include <xinux/domains.h>
#include <xinux/abssl.h>
#include <stdio.h>

#define ROUNDS 100000

int main(void)
{
    xdomain_init();
    xssl_early_init();
    xssl_init();
    xh_init();

    xdomain_t *d = NULL;
    if (xdomain_create(XDOMAIN_APP, &d) != XOK) {
        printf("B1: 域创建失败\n");
        return 1;
    }

    xcap_t cap = { .kind = XAC_KIND_READ, .object = 0x42, .ops = XAC_OP_READ, .revoked = 0 };

    xhandle_t prev = XH_INVALID;
    unsigned stale_hits = 0, stale_checked = 0, grants = 0;
    xcap_t got;

    for (int i = 0; i < ROUNDS; i++) {
        xhandle_t h;
        if (xh_grant(d->id, &cap, &h) != XOK) continue;
        grants++;

        /* 上一轮的句柄（同槽位、旧世代）必须查不到 */
        if (prev.idx != 0xFFFFFFFFu) {
            stale_checked++;
            if (xh_lookup(d->id, prev, &got) != XE_NOENT) stale_hits++;
        }

        if (xh_revoke(h) != XOK) continue;
        prev = h;
    }

    printf("B1 句柄 ABA 对照实验\n");
    printf("  grant 次数      : %u\n", grants);
    printf("  旧句柄检查次数  : %u\n", stale_checked);
    printf("  旧句柄命中次数  : %u\n", stale_hits);
    printf("  结论            : %s\n", stale_hits == 0 ? "通过（旧句柄 100% 失效）"
                                                        : "失败（存在 ABA）");
    return stale_hits == 0 ? 0 : 1;
}
