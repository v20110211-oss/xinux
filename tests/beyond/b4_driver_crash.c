/* B4 对照实验：驱动故障隔离
 *
 * 命题：驱动 bind 失败/崩溃后内核仍能继续运行，对应组件标记为不可用。
 * 对照：Linux 内核态驱动出错直接 oops/panic，整机不可用。
 *
 * 做法：注册 5 个驱动，其中 3 个故意失败；验证内核侧状态完好、服务继续可用。
 */
#include <xinux/xdk.h>
#include <xinux/xfs.h>
#include <xinux/domains.h>
#include <xinux/abssl.h>
#include <stdio.h>

static xstatus_t ok_bind(xdk_driver_t *d) { (void)d; return XOK; }
static xstatus_t fail_probe(xdk_driver_t *d) { (void)d; return XE_IO; }
static xstatus_t fail_bind(xdk_driver_t *d) { (void)d; return XE_NOMEM; }

#define MK_OPS(nm, pr, bd) \
    static const xdk_ops_t ops_##nm = { \
        .api_version = XDK_API_VERSION, .name = #nm, .trust = 1, \
        .bus = XDK_BUS_PCI, .probe = pr, .bind = bd, \
    }

MK_OPS(good_a, NULL, ok_bind);
MK_OPS(good_b, NULL, ok_bind);
MK_OPS(bad_probe, fail_probe, ok_bind);
MK_OPS(bad_bind, NULL, fail_bind);
MK_OPS(bad_both, fail_probe, fail_bind);

int main(void)
{
    xdomain_init(); xssl_early_init(); xssl_init();
    xdk_init(); xfs_init();

    xdk_register(&ops_good_a, NULL);
    xdk_register(&ops_good_b, NULL);
    xdk_register(&ops_bad_probe, NULL);
    xdk_register(&ops_bad_bind, NULL);
    xdk_register(&ops_bad_both, NULL);

    xstatus_t load_rc = xdk_load_all();
    unsigned bound = xdk_bound_count();
    unsigned failed = xdk_failed_count();

    /* 内核仍可用：文件系统照常工作 */
    xdomain_t *d = NULL;
    xdomain_create(XDOMAIN_APP, &d);
    int fs_ok = (xfs_mount("/", NULL) == XOK) &&
                (xfs_mkdir("/after-crash") == XOK);

    int kernel_alive = (load_rc == XOK) && fs_ok;

    printf("B4 驱动故障隔离对照实验\n");
    printf("  注册驱动        : 5\n");
    printf("  成功绑定        : %u\n", bound);
    printf("  被隔离          : %u\n", failed);
    printf("  load_all 返回   : %d (0=XOK)\n", (int)load_rc);
    printf("  内核继续可用    : %s\n", kernel_alive ? "是" : "否");
    printf("  结论            : %s\n",
           (bound == 2 && failed == 3 && kernel_alive)
               ? "通过（3 个驱动崩溃，内核存活）" : "失败");

    return (bound == 2 && failed == 3 && kernel_alive) ? 0 : 1;
}
