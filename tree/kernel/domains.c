#include <xinux/types.h>
#include <xinux/domains.h>
#include <xinux/abssl.h>
#include <xinux/log.h>

/* A/B 对称共享位图：bits[a][b] 表示已授权共享。默认全 0 = 默认拒绝。 */
static u64 g_share[XCFG_MAX_DOMAINS];   /* 每位域一行 */
static xdomain_t g_dom[XCFG_MAX_DOMAINS];
static bool_t g_inited = false;

xstatus_t xdomain_init(void)
{
    for (usize i = 0; i < XCFG_MAX_DOMAINS; i++) {
        g_dom[i].id = (xdomain_id_t)i;
        g_dom[i].domain_class = 0xFF;
        g_dom[i].live = 0;
        g_dom[i].trust_level = 0;
        g_dom[i].quota_pages = 0;
        g_dom[i].used_pages = 0;
        g_share[i] = 0;
    }
    /* 根域永久存在 */
    g_dom[XDOMAIN_SYSTEM].domain_class = (u8)XDOMAIN_ROOT;
    g_dom[XDOMAIN_SYSTEM].live = 1;
    g_dom[XDOMAIN_SYSTEM].trust_level = 3;
    g_dom[XDOMAIN_SYSTEM].quota_pages = ~0ULL;
    g_inited = true;
    xssl_record(XSSL_EV_BOOT, 0, 0);
    return XOK;
}

static bool_t valid_class(u8 c)
{
    return c == XDOMAIN_ROOT || c == XDOMAIN_INFRA || c == XDOMAIN_APP || c == XDOMAIN_SANDBOX;
}

xstatus_t xdomain_create(u8 domain_class, xdomain_t **out)
{
    if (!g_inited) return XE_STATE;
    if (!out) return XE_INVAL;
    *out = NULL;
    if (!valid_class(domain_class)) return XE_INVAL;
    if (domain_class == XDOMAIN_ROOT) return XE_PERM;   /* 根域不可动态创建 */

    for (usize i = 1; i < XCFG_MAX_DOMAINS; i++) {
        if (g_dom[i].live) continue;
        g_dom[i].id = (xdomain_id_t)i;
        g_dom[i].domain_class = domain_class;
        g_dom[i].live = 1;
        g_dom[i].trust_level = (domain_class == XDOMAIN_INFRA) ? 2 : 1;
        g_dom[i].quota_pages = 0;
        g_dom[i].used_pages = 0;
        g_share[i] = 0;
        for (usize j = 0; j < XCFG_MAX_DOMAINS; j++) g_share[j] &= ~(1ULL << i);
        xssl_record(XSSL_EV_DOMAIN_CREATE, i, domain_class);
        *out = &g_dom[i];
        return XOK;
    }
    return XE_QUOTA;
}

xstatus_t xdomain_destroy(xdomain_id_t id)
{
    if (!g_inited) return XE_STATE;
    if (id == XDOMAIN_SYSTEM || id >= XCFG_MAX_DOMAINS) return XE_PERM;
    if (!g_dom[id].live) return XE_NOENT;
    /* 尚有资源占用时不得销毁，防止悬空引用 */
    if (g_dom[id].used_pages != 0) return XE_BUSY;
    g_dom[id].live = 0;
    g_dom[id].domain_class = 0xFF;
    g_share[id] = 0;
    for (usize j = 0; j < XCFG_MAX_DOMAINS; j++) g_share[j] &= ~(1ULL << id);
    xssl_record(XSSL_EV_DOMAIN_DEL, id, 0);
    return XOK;
}

xdomain_t *xdomain_get(xdomain_id_t id)
{
    if (!g_inited || id >= XCFG_MAX_DOMAINS || !g_dom[id].live) return NULL;
    return &g_dom[id];
}

xstatus_t xdomain_share(xdomain_id_t a, xdomain_id_t b, bool_t allow)
{
    if (!g_inited) return XE_STATE;
    if (a >= XCFG_MAX_DOMAINS || b >= XCFG_MAX_DOMAINS) return XE_RANGE;
    if (a == b) return XE_INVAL;
    if (!g_dom[a].live || !g_dom[b].live) return XE_NOENT;
    if (allow) {
        g_share[a] |= (1ULL << b);
        g_share[b] |= (1ULL << a);
    } else {
        g_share[a] &= ~(1ULL << b);
        g_share[b] &= ~(1ULL << a);
    }
    xssl_record(XSSL_EV_POLICY, ((u64)a << 32) | b, allow ? 1 : 0);
    return XOK;
}

bool_t xdomain_shared(xdomain_id_t a, xdomain_id_t b)
{
    if (!g_inited || a >= XCFG_MAX_DOMAINS || b >= XCFG_MAX_DOMAINS) return false;
    return (g_share[a] >> b) & 1ULL;
}

u32 xdomain_count(void)
{
    u32 n = 0;
    for (usize i = 0; i < XCFG_MAX_DOMAINS; i++) if (g_dom[i].live) n++;
    return n;
}

