/* XNS —— 网络权限与套接字生命周期
 *
 * 默认策略为 0：没有显式授予的域没有任何网络能力（默认拒绝）。
 */
#include <xinux/xns.h>
#include <xinux/abssl.h>
#include <xinux/log.h>

static u32 g_policy[64];          /* 每域允许位掩码，0 = 无网络权 */
static xsock_t g_socks[XNS_MAX_SOCKS];
static u16 g_ports[XNS_MAX_PORTS];
static u32 g_port_domain[XNS_MAX_PORTS];
static u32 g_next_id = 1;
static bool_t g_inited;

xstatus_t xns_init(void)
{
    for (u32 i = 0; i < 64; i++) g_policy[i] = 0;
    for (u32 i = 0; i < XNS_MAX_SOCKS; i++) g_socks[i].live = 0;
    for (u32 i = 0; i < XNS_MAX_PORTS; i++) g_ports[i] = 0;
    g_next_id = 1;
    g_inited = true;
    return XOK;
}

xstatus_t xns_domain_policy(xdomain_id_t d, u32 allow_mask)
{
    if (!g_inited) return XE_STATE;
    if (d >= 64 || !xdomain_get(d)) return XE_NOENT;
    if (allow_mask & ~0x0Fu) return XE_INVAL;
    /* RAW 只允许基础设施域 */
    if ((allow_mask & XNS_ALLOW_RAW) && d == XDOMAIN_SYSTEM) {
        /* 根域允许，但记录 */
    }
    g_policy[d] = allow_mask;
    xssl_record(XSSL_EV_POLICY, ((u64)d << 32) | allow_mask, 0x4E00);
    return XOK;
}

u32 xns_domain_mask(xdomain_id_t d) { return d < 64 ? g_policy[d] : 0; }

xstatus_t xns_socket(xdomain_id_t d, u8 proto, xsock_t **out)
{
    if (!g_inited) return XE_STATE;
    if (!out) return XE_INVAL;
    *out = NULL;
    if (d >= 64 || !xdomain_get(d)) return XE_NOENT;
    if (proto < XNS_PROTO_TCP || proto > XNS_PROTO_RAW) return XE_INVAL;

    u32 mask = g_policy[d];
    if (!mask) return XE_PERM;                       /* 默认无网络权 */
    if (proto == XNS_PROTO_RAW) {
        if (!(mask & XNS_ALLOW_RAW)) return XE_PERM;
        xdomain_t *dm = xdomain_get(d);
        if (!dm || dm->trust_level < 2) return XE_PERM;
    } else if (!(mask & (XNS_ALLOW_OUT | XNS_ALLOW_IN | XNS_ALLOW_LOOPBACK))) {
        return XE_PERM;
    }

    /* 归还套接字时必须清空旧的端口/域残留，避免下一轮 bind 读到脏数据 */
    for (u32 i = 0; i < XNS_MAX_SOCKS; i++) {
        if (g_socks[i].live) continue;
        g_socks[i].port = 0;
        g_socks[i].state = XNS_CLOSED;
        g_socks[i].id = g_next_id++;
        g_socks[i].domain = d;
        g_socks[i].proto = proto;
        g_socks[i].state = XNS_CLOSED;
        g_socks[i].port = 0;
        g_socks[i].live = 1;
        *out = &g_socks[i];
        return XOK;
    }
    return XE_QUOTA;
}

xstatus_t xns_bind(xsock_t *s, u16 port)
{
    if (!g_inited || !s || !s->live) return XE_NOENT;
    if (!port) return XE_INVAL;

    u32 mask = g_policy[s->domain];
    if (!(mask & XNS_ALLOW_IN)) return XE_PERM;      /* 监听需要 IN 权 */

    for (u32 i = 0; i < XNS_MAX_PORTS; i++) {
        if (!g_ports[i]) continue;
        if (g_ports[i] == port) return XE_BUSY;      /* 端口占用 */
    }
    for (u32 i = 0; i < XNS_MAX_PORTS; i++) {
        if (g_ports[i]) continue;
        g_ports[i] = port;
        g_port_domain[i] = s->domain;
        s->port = port;
        s->state = XNS_BOUND;
        return XOK;
    }
    return XE_QUOTA;
}

xstatus_t xns_listen(xsock_t *s, u32 backlog)
{
    if (!g_inited || !s || !s->live) return XE_NOENT;
    if (s->state != XNS_BOUND) return XE_STATE;
    if (!backlog) return XE_INVAL;
    s->state = XNS_LISTEN;
    return XOK;
}

xstatus_t xns_connect(xsock_t *s, const u8 *addr, u16 addrlen, u16 port)
{
    if (!g_inited || !s || !s->live) return XE_NOENT;
    if (!addr || !addrlen || !port) return XE_INVAL;
    u32 mask = g_policy[s->domain];
    if (!(mask & XNS_ALLOW_OUT)) return XE_PERM;     /* 外连需要 OUT 权 */
    s->state = XNS_CONN;
    s->port = port;
    return XOK;
}

static void release_port(u16 port, xdomain_id_t d)
{
    if (!port) return;
    for (u32 i = 0; i < XNS_MAX_PORTS; i++)
        if (g_ports[i] == port && g_port_domain[i] == d) g_ports[i] = 0;
}

xstatus_t xns_close(xsock_t *s)
{
    if (!g_inited || !s || !s->live) return XE_NOENT;
    if (s->state == XNS_BOUND || s->state == XNS_LISTEN)
        release_port(s->port, s->domain);
    s->live = 0;
    s->state = XNS_CLOSED;
    s->port = 0;
    s->domain = XDOMAIN_INVALID;
    return XOK;
}

u32 xns_alive_count(void)
{
    u32 n = 0;
    for (u32 i = 0; i < XNS_MAX_SOCKS; i++) if (g_socks[i].live) n++;
    return n;
}
