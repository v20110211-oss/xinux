/* B5 对照实验：沙箱残留检出
 *
 * 命题：沙箱销毁后由可信内核表核查残留，检出率 100%，不依赖沙箱自报。
 * 对照：Linux 容器退出后的残留 fd / 挂载常需人工排查，无内置检测。
 *
 * 做法：构造 3 类残留（页 / 句柄 / 端点），验证 AshWatch 全部检出。
 */
#include <xinux/xos.h>
#include <xinux/xhandle.h>
#include <xinux/xipc.h>
#include <xinux/domains.h>
#include <xinux/abssl.h>
#include <stdio.h>

static unsigned leaks_detected, leaks_total;

static void try_leak(const char *what, void (*leak)(xos_sandbox_t *))
{
    xos_sandbox_t *sb = NULL;
    if (xos_create(XDOMAIN_SYSTEM, XOS_FLAG_FS_VIEW, &sb) != XOK) return;
    xos_activate(sb);

    leak(sb);
    leaks_total++;

    xstatus_t rc = xos_destroy(sb);
    xash_report_t rep;
    xash_check(sb, &rep);

    int detected = (rc == XE_BUSY) || (xos_state(sb) == XOS_QUARANTINED);
    if (detected) leaks_detected++;

    printf("  %-18s -> %s\n", what, detected ? "检出并隔离" : "未检出（失败）");
}

static void leak_page(xos_sandbox_t *sb) { (void)xos_use_pages(sb, 4); }
static void leak_handle(xos_sandbox_t *sb) { (void)xos_use_handle(sb); }
static void leak_chan(xos_sandbox_t *sb) { (void)xos_use_chan(sb); }
static void leak_none(xos_sandbox_t *sb) { (void)sb; }

int main(void)
{
    xdomain_init(); xssl_early_init(); xssl_init();
    xh_init(); xipc_init(); xos_init();

    printf("B5 沙箱残留检出对照实验\n");
    try_leak("泄漏页", leak_page);
    try_leak("泄漏句柄", leak_handle);
    try_leak("泄漏端点", leak_chan);

    /* 干净沙箱不得误报 */
    {
        xos_sandbox_t *sb = NULL;
        xos_create(XDOMAIN_SYSTEM, XOS_FLAG_FS_VIEW, &sb);
        xos_activate(sb);
        xstatus_t rc = xos_destroy(sb);
        int clean_ok = (rc == XOK) && (xos_state(sb) == XOS_DESTROYED);
        printf("  %-18s -> %s\n", "干净沙箱", clean_ok ? "正常销毁（无误报）" : "误报（失败）");
        if (!clean_ok) return 1;
    }

    printf("  检出率          : %u/%u\n", leaks_detected, leaks_total);
    printf("  结论            : %s\n",
           leaks_detected == leaks_total ? "通过（残留 100% 检出）" : "失败");
    return leaks_detected == leaks_total ? 0 : 1;
}
