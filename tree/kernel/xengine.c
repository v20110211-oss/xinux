/* XENGINE —— 浏览器引擎装载与页面生命周期
 *
 * 核心职责不是渲染，而是**守住边界**：
 *   * 引擎版本必须精确匹配；
 *   * 页面必须绑定一个 XOS 沙箱，沙箱销毁后页面立即失效；
 *   * 权限只能由 Browser Core 代为申请，引擎无权自授权。
 */
#include <xinux/xengine.h>
#include <xinux/log.h>
#include <xinux/abssl.h>

struct xengine {
    u32 id;
    u8  isolated;
    u8  live;
};

struct xpage {
    u32 id;
    u32 engine_id;
    u32 sandbox_id;
    u32 width, height;
    u8  live;
    char url[192];
};

#define XPAGE_MAX 32
#define XENGINE_MAX 4

static const xengine_ops_t *g_ops;
static xengine_t g_eng[XENGINE_MAX];
static xpage_t g_pages[XPAGE_MAX];
static u32 g_perm_granted;
static u32 g_next_eng = 1;
static u32 g_next_page = 1;
static bool_t g_loaded;

static void scopy(char *d, u32 cap, const char *s)
{
    u32 i = 0;
    for (; s[i] && i + 1 < cap; i++) d[i] = s[i];
    d[i] = 0;
}

xstatus_t xengine_load(const xengine_ops_t *ops)
{
    if (!ops || !ops->name) return XE_INVAL;
    /* 版本必须精确匹配，不做"尽力兼容" */
    if (ops->api_version != XENGINE_API_VERSION) return XE_INVAL;
    if (g_loaded) return XE_BUSY;

    if (ops->init) {
        xstatus_t rc = ops->init();
        if (rc != XOK) return rc;
    }
    g_ops = ops;
    g_loaded = true;
    for (u32 i = 0; i < XENGINE_MAX; i++) g_eng[i].live = 0;
    for (u32 i = 0; i < XPAGE_MAX; i++) g_pages[i].live = 0;
    g_perm_granted = 0;
    xprint("xengine: loaded engine %s (api v%u)", ops->name, (unsigned)ops->api_version);
    return XOK;
}

xstatus_t xengine_unload(void)
{
    if (!g_loaded) return XE_STATE;
    if (g_ops->shutdown) g_ops->shutdown();
    g_ops = NULL;
    g_loaded = false;
    return XOK;
}

const char *xengine_name(void) { return g_ops ? g_ops->name : "(未装载)"; }

xstatus_t xengine_create_context(xengine_t **out, int isolated)
{
    if (!g_loaded) return XE_STATE;
    if (!out) return XE_INVAL;
    *out = NULL;
    for (u32 i = 0; i < XENGINE_MAX; i++) {
        if (g_eng[i].live) continue;
        xengine_t *e = NULL;
        xstatus_t rc = g_ops->create_context ? g_ops->create_context(&e, isolated) : XOK;
        if (rc != XOK) return rc;
        g_eng[i].live = 1;
        g_eng[i].id = g_next_eng++;
        g_eng[i].isolated = (u8)(isolated ? 1 : 0);
        *out = &g_eng[i];
        return XOK;
    }
    return XE_QUOTA;
}

xstatus_t xengine_create_page(xengine_t *e, xpage_t **out, xos_sandbox_t *sb)
{
    if (!g_loaded) return XE_STATE;
    if (!e || !e->live || !out) return XE_INVAL;
    *out = NULL;
    /* 每个页面必须绑定一个已激活的沙箱 */
    if (!sb || !sb->live || xos_state(sb) != XOS_ACTIVE) return XE_INVAL;

    for (u32 i = 0; i < XPAGE_MAX; i++) {
        if (g_pages[i].live) continue;
        xpage_t *tmp = NULL;
        if (g_ops->create_page && g_ops->create_page(e, &tmp) != XOK) return XE_NOMEM;
        g_pages[i].id = g_next_page++;
        g_pages[i].engine_id = e->id;
        g_pages[i].sandbox_id = sb->id;
        g_pages[i].live = 1;
        g_pages[i].url[0] = 0;
        *out = &g_pages[i];
        return XOK;
    }
    return XE_QUOTA;
}

static bool_t page_alive(xpage_t *p)
{
    if (!p || !p->live) return 0;
    xos_sandbox_t *sb = xos_get(p->sandbox_id);
    if (!sb || !sb->live) return 0;              /* 沙箱已销毁 → 页面失效 */
    return 1;
}

xstatus_t xengine_navigate(xpage_t *p, const char *url)
{
    if (!g_loaded) return XE_STATE;
    if (!page_alive(p)) return XE_NOENT;
    if (!url || !url[0]) return XE_INVAL;
    scopy(p->url, sizeof p->url, url);
    if (g_ops->navigate) return g_ops->navigate(p, url);
    return XOK;
}

xstatus_t xengine_reload(xpage_t *p)
{
    if (!g_loaded) return XE_STATE;
    if (!page_alive(p)) return XE_NOENT;
    if (g_ops->reload) return g_ops->reload(p);
    return XOK;
}

xstatus_t xengine_set_viewport(xpage_t *p, u32 w, u32 h)
{
    if (!g_loaded) return XE_STATE;
    if (!page_alive(p)) return XE_NOENT;
    if (!w || !h || w > 16384 || h > 16384) return XE_RANGE;
    p->width = w;
    p->height = h;
    if (g_ops->set_viewport) return g_ops->set_viewport(p, w, h);
    return XOK;
}

xstatus_t xengine_submit_input(xpage_t *p, u32 kind, u64 a, u64 b)
{
    if (!g_loaded) return XE_STATE;
    if (!page_alive(p)) return XE_NOENT;
    if (kind > XINPUT_TEXT) return XE_INVAL;
    if (g_ops->submit_input) return g_ops->submit_input(p, kind, a, b);
    return XOK;
}

xstatus_t xengine_run_script(xpage_t *p, const char *js, char *out, u32 cap)
{
    if (!g_loaded) return XE_STATE;
    if (!page_alive(p)) return XE_NOENT;
    if (!js) return XE_INVAL;
    /* 脚本永远在页面沙箱内执行，不获得系统接口 */
    if (!g_ops->run_script) return XE_NOSYS;
    return g_ops->run_script(p, js, out, cap);
}

xstatus_t xbrowser_request_permission(xpage_t *p, u32 perm)
{
    if (!page_alive(p)) return XE_NOENT;
    if (!perm || (perm & ~XPERM_MASK)) return XE_INVAL;
    /* 授权记录在 Browser Core，引擎不得缓存或自行授予 */
    g_perm_granted |= perm;
    xssl_record(XSSL_EV_POLICY, 0x7000 | perm, p->id);
    return XOK;
}

xstatus_t xbrowser_permission_state(u32 perm, u32 *granted)
{
    if (!granted) return XE_INVAL;
    *granted = g_perm_granted & perm;
    return XOK;
}

void xengine_notify_sandbox_destroyed(u32 sandbox_id)
{
    for (u32 i = 0; i < XPAGE_MAX; i++) {
        if (!g_pages[i].live) continue;
        if (g_pages[i].sandbox_id != sandbox_id) continue;
        if (g_ops && g_ops->detach) g_ops->detach(&g_pages[i]);
        g_pages[i].live = 0;
    }
}

u32 xengine_live_pages(void)
{
    u32 n = 0;
    for (u32 i = 0; i < XPAGE_MAX; i++) if (g_pages[i].live) n++;
    return n;
}
