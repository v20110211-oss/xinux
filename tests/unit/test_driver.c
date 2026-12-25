/* 驱动框架与 virtio-blk 注册测试（主机侧，不发真实硬件请求） */
#include "xunit.h"
#include <xinux/xdk.h>
#include <xinux/xfs.h>
#include <xinux/xhandle.h>
#include <xinux/xipc.h>
#include <xinux/domains.h>
#include <xinux/abssl.h>

xstatus_t virtio_blk_init(void);

void test_driver_virtio(void)
{
    CASE("virtio-blk 注册与失败隔离");
    xdomain_init();
    xssl_early_init();
    xssl_init();
    xh_init();
    xipc_init();
    xdk_init();
    xfs_init();

    CHECK_EQ(virtio_blk_init(), XOK);
    CHECK_EQ(xdk_count(), 1);
    CHECK_EQ(virtio_blk_init(), XE_EXIST);    /* 同名驱动不得重复注册 */

    /* 主机侧没有真实 PCI 设备：probe 必须失败，但整体装载仍返回成功 */
    CHECK_EQ(xdk_load_all(), XOK);
    CHECK_EQ(xdk_bound_count(), 0);
    CHECK_EQ(xdk_failed_count(), 1);

    /* 失败原因必须可诊断（不得静默） */
    CHECK(xdk_last_error()[0] != 0);

    /* 未绑定的驱动允许注销 */
    extern xdk_driver_t *xdk_find(const char *name);
    xdk_driver_t *d = xdk_find("virtio-blk");
    CHECK(d != NULL);
    CHECK_EQ(xdk_unregister(d), XOK);
    CHECK_EQ(xdk_count(), 0);
}
