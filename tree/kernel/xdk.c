/* XDK —— 驱动框架实现
 *
 * 加载是"尽力而为"：单个驱动 probe/bind 失败必须被隔离，内核继续启动
 * （对应架构原则 1.2.4「可降级运行」）。
 */
#include <xinux/xdk.h>
#include <xinux/log.h>
#include <xinux/abssl.h>

enum { ST_REGISTERED = 0, ST_BOUND = 1, ST_FAILED = 2, ST_DEGRADED = 3 };

static xdk_driver_t g_drv[XDK_MAX_DRIVERS];
static u8 g_used[XDK_MAX_DRIVERS];
static char g_last_err[XDK_ERR_LEN];
static bool_t g_inited;

static int seq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static void set_err(xdk_driver_t *d, xstatus_t rc, const char *msg)
{
    d->err = (u32)(-rc);
    u32 i = 0;
    for (; msg[i] && i + 1 < XDK_ERR_LEN; i++) d->err_msg[i] = msg[i];
    d->err_msg[i] = 0;
    u32 k = 0;
    for (; d->err_msg[k] && k + 1 < XDK_ERR_LEN; k++) g_last_err[k] = d->err_msg[k];
    g_last_err[k] = 0;
}

xstatus_t xdk_init(void)
{
    for (u32 i = 0; i < XDK_MAX_DRIVERS; i++) {
        g_used[i] = 0;
        g_drv[i].ops = NULL;
        g_drv[i].state = 0;
        g_drv[i].err = 0;
        g_drv[i].err_msg[0] = 0;
    }
    g_last_err[0] = 0;
    g_inited = true;
    return XOK;
}

xstatus_t xdk_register(const xdk_ops_t *ops, xdk_driver_t **out)
{
    if (!g_inited) return XE_STATE;
    if (out) *out = NULL;
    if (!ops || !ops->name || !ops->bind) return XE_INVAL;

    /* 版本必须精确匹配：不做兼容猜测 */
    if (ops->api_version != XDK_API_VERSION) {
        u32 i = 0;
        for (; ops->name[i] && i + 1 < XDK_ERR_LEN; i++) g_last_err[i] = ops->name[i];
        g_last_err[i] = 0;
        return XE_INVAL;
    }

    for (u32 i = 0; i < XDK_MAX_DRIVERS; i++) {
        if (!g_used[i]) continue;
        if (g_drv[i].ops && !seq(g_drv[i].ops->name, ops->name)) return XE_EXIST;
    }
    for (u32 i = 0; i < XDK_MAX_DRIVERS; i++) {
        if (g_used[i]) continue;
        g_used[i] = 1;
        g_drv[i].ops = ops;
        g_drv[i].state = ST_REGISTERED;
        g_drv[i].err = 0;
        g_drv[i].err_msg[0] = 0;
        if (out) *out = &g_drv[i];
        return XOK;
    }
    return XE_QUOTA;
}

xstatus_t xdk_unregister(xdk_driver_t *d)
{
    if (!g_inited) return XE_STATE;
    if (!d) return XE_NOENT;
    if (d->state == ST_BOUND) return XE_BUSY;      /* 必须先 unbind */
    for (u32 i = 0; i < XDK_MAX_DRIVERS; i++) {
        if (!g_used[i] || &g_drv[i] != d) continue;
        g_used[i] = 0;
        g_drv[i].ops = NULL;
        return XOK;
    }
    return XE_NOENT;
}

xstatus_t xdk_load_all(void)
{
    if (!g_inited) return XE_STATE;
    u32 ok = 0, bad = 0;

    for (u32 i = 0; i < XDK_MAX_DRIVERS; i++) {
        if (!g_used[i]) continue;
        xdk_driver_t *d = &g_drv[i];
        if (d->state == ST_BOUND) { ok++; continue; }

        xstatus_t rc = XOK;
        if (d->ops->probe) {
            rc = d->ops->probe(d);
            if (rc != XOK) {
                d->state = ST_FAILED;
                set_err(d, rc, "probe 失败");
                bad++;
                xssl_record(XSSL_EV_RESOURCE, i, 0xD1);
                continue;                       /* 隔离：继续下一个驱动 */
            }
        }
        rc = d->ops->bind(d);
        if (rc != XOK) {
            d->state = ST_FAILED;
            set_err(d, rc, "bind 失败");
            bad++;
            xssl_record(XSSL_EV_RESOURCE, i, 0xD2);
            continue;
        }
        d->state = ST_BOUND;
        ok++;
    }
    xprint("xdk: %u bound, %u failed", ok, bad);
    return XOK;                                  /* 部分失败不算整体失败 */
}

u32 xdk_bound_count(void)
{
    u32 n = 0;
    for (u32 i = 0; i < XDK_MAX_DRIVERS; i++)
        if (g_used[i] && g_drv[i].state == ST_BOUND) n++;
    return n;
}

u32 xdk_failed_count(void)
{
    u32 n = 0;
    for (u32 i = 0; i < XDK_MAX_DRIVERS; i++)
        if (g_used[i] && g_drv[i].state == ST_FAILED) n++;
    return n;
}

u32 xdk_count(void)
{
    u32 n = 0;
    for (u32 i = 0; i < XDK_MAX_DRIVERS; i++) if (g_used[i]) n++;
    return n;
}

const char *xdk_last_error(void) { return g_last_err; }

const char *xdk_name(u32 idx)
{
    if (idx >= XDK_MAX_DRIVERS || !g_used[idx]) return "(无)";
    return g_drv[idx].ops ? g_drv[idx].ops->name : "(空)";
}

xdk_driver_t *xdk_find(const char *name)
{
    for (u32 i = 0; i < XDK_MAX_DRIVERS; i++) {
        if (!g_used[i] || !g_drv[i].ops) continue;
        if (!seq(g_drv[i].ops->name, name)) return &g_drv[i];
    }
    return NULL;
}

u32 xdk_state(u32 idx)
{
    if (idx >= XDK_MAX_DRIVERS || !g_used[idx]) return 0;
    return g_drv[idx].state;
}
