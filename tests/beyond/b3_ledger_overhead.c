/* B3 对照实验：状态账本的开销与可配置性
 *
 * 命题：安全状态记录默认开启，且开销可控（不是"要么全记要么不记"）。
 * 对照：Linux auditd 需显式启动，未启动时无能力授权记录。
 *
 * 测量：写 N 条记录的耗时与字节数；并验证链校验可用。
 */
#include <xinux/abssl.h>
#include <xinux/xl10n.h>
#include <xinux/hal.h>
#include <stdio.h>
#include <time.h>

int main(void)
{
    xssl_early_init();
    xssl_init();

    const unsigned N = 2000;
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    for (unsigned i = 0; i < N; i++)
        (void)xssl_record(XSSL_EV_CAP_GRANT, i, 0x1);

    clock_gettime(CLOCK_MONOTONIC, &t1);

    double us = (double)(t1.tv_sec - t0.tv_sec) * 1e6 +
                (double)(t1.tv_nsec - t0.tv_nsec) / 1e3;

    int chain_ok = (xssl_verify(0, xssl_seq() - 1) == XOK);
    int tamper_detected = 0;
    {
        /* 模拟篡改：直接改一条记录，验证校验能发现 */
        const xssl_rec_t *r = xssl_at(N / 2);
        if (r) {
            xssl_rec_t *w = (xssl_rec_t *)r;
            w->arg1 ^= 0xFF;
            tamper_detected = (xssl_verify(0, xssl_seq() - 1) != XOK);
            w->arg1 ^= 0xFF;   /* 复原 */
        }
    }

    printf("B3 状态账本开销与可配置性\n");
    printf("  记录条数        : %u\n", N);
    printf("  总耗时          : %.1f us\n", us);
    printf("  单条耗时        : %.2f us\n", us / N);
    printf("  单条字节        : %u\n", (unsigned)sizeof(xssl_rec_t));
    printf("  链校验          : %s\n", chain_ok ? "通过" : "失败");
    printf("  篡改检测        : %s\n", tamper_detected ? "通过（能发现位翻转）" : "失败");
    printf("  结论            : %s\n",
           (chain_ok && tamper_detected) ? "通过" : "失败");

    return (chain_ok && tamper_detected) ? 0 : 1;
}
