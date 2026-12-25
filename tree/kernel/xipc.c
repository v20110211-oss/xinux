/* XIPC —— 实现
 *
 * 端点 = 单消费者队列；句柄 = (域, 序号) 的窄授权，不代表能力转移。
 * 跨域导出必须经过域共享判定（AB 的默认拒绝在这里同样生效）。
 */
#include <xinux/xipc.h>
#include <xinux/xmm.h>
#include <xinux/log.h>
#include <xinux/abssl.h>

typedef struct {
    u64 tag;
    u32 len;
    u8  data[XIPC_MAX_PAYLOAD];
} xmsg_t;

struct xchan {
    u32  handle;         /* 全局自增句柄号，0 表示无效 */
    xdomain_id_t owner;
    u32  depth;
    u32  head, tail, count;
    u8   live;
    u8   _pad[3];
    xmsg_t *ring;
};

typedef struct {
    u32  handle;
    xdomain_id_t domain;
    xchan_t *chan;       /* NULL 表示已失效 */
    u8   live;
} xhandle_t;

static xchan_t *g_chans[XIPC_MAX_CHANS];
static xhandle_t g_handles[XIPC_MAX_HANDLES];
static u32 g_chan_count;
static u32 g_next_handle = 1;
static bool_t g_inited;

xstatus_t xipc_init(void)
{
    for (u32 i = 0; i < XIPC_MAX_CHANS; i++) g_chans[i] = NULL;
    for (u32 i = 0; i < XIPC_MAX_HANDLES; i++) {
        g_handles[i].live = 0;
        g_handles[i].chan = NULL;
        g_handles[i].handle = 0;
    }
    g_chan_count = 0;
    g_next_handle = 1;
    g_inited = true;
    return XOK;
}

xstatus_t xipc_create(xdomain_id_t owner, u32 depth, xchan_t **out)
{
    if (!g_inited) return XE_STATE;
    if (!out) return XE_INVAL;
    *out = NULL;
    if (depth == 0 || depth > XIPC_MAX_DEPTH) return XE_INVAL;
    if (!xdomain_get(owner)) return XE_NOENT;
    if (g_chan_count >= XIPC_MAX_CHANS) return XE_QUOTA;

    xchan_t *c = xmm_kzalloc(sizeof *c);
    if (!c) return XE_NOMEM;
    c->ring = xmm_kzalloc(sizeof(xmsg_t) * depth);
    if (!c->ring) { xmm_kfree(c); return XE_NOMEM; }

    c->handle = g_next_handle++;
    c->owner = owner;
    c->depth = depth;
    c->head = c->tail = c->count = 0;
    c->live = 1;

    for (u32 i = 0; i < XIPC_MAX_CHANS; i++) {
        if (!g_chans[i]) { g_chans[i] = c; break; }
    }
    g_chan_count++;
    *out = c;
    xssl_record(XSSL_EV_POLICY, 0x4000 | owner, c->handle);
    return XOK;
}

static void invalidate_handles(xchan_t *c)
{
    for (u32 i = 0; i < XIPC_MAX_HANDLES; i++)
        if (g_handles[i].live && g_handles[i].chan == c) {
            g_handles[i].chan = NULL;
            g_handles[i].live = 0;
        }
}

xstatus_t xipc_destroy(xchan_t *c)
{
    if (!g_inited) return XE_STATE;
    if (!c || !c->live) return XE_NOENT;
    c->live = 0;
    invalidate_handles(c);
    for (u32 i = 0; i < XIPC_MAX_CHANS; i++)
        if (g_chans[i] == c) { g_chans[i] = NULL; break; }
    g_chan_count--;
    xmm_kfree(c->ring);
    xmm_kfree(c);
    return XOK;
}

xstatus_t xipc_destroy_domain(xdomain_id_t domain)
{
    if (!g_inited) return XE_STATE;
    u32 n = 0;
    for (u32 i = 0; i < XIPC_MAX_CHANS; i++) {
        xchan_t *c = g_chans[i];
        if (c && c->live && c->owner == domain) {
            xipc_destroy(c);
            n++;
        }
    }
    return n ? XOK : XE_NOENT;
}

xstatus_t xipc_export(xchan_t *c, xdomain_id_t to, u32 *handle_out)
{
    if (!g_inited) return XE_STATE;
    if (!c || !c->live) return XE_NOENT;
    if (!handle_out) return XE_INVAL;
    *handle_out = 0;
    if (!xdomain_get(to)) return XE_NOENT;
    /* 跨域：必须已建立共享授权，否则拒绝（默认拒绝） */
    if (to != c->owner && !xdomain_shared(c->owner, to)) return XE_PERM;

    for (u32 i = 0; i < XIPC_MAX_HANDLES; i++) {
        if (g_handles[i].live) continue;
        g_handles[i].handle = c->handle;
        g_handles[i].domain = to;
        g_handles[i].chan = c;
        g_handles[i].live = 1;
        *handle_out = c->handle;
        xssl_record(XSSL_EV_CAP_GRANT, to, c->handle);
        return XOK;
    }
    return XE_QUOTA;
}

xchan_t *xipc_import(xdomain_id_t from, u32 handle)
{
    if (!g_inited) return NULL;
    for (u32 i = 0; i < XIPC_MAX_HANDLES; i++) {
        if (!g_handles[i].live) continue;
        if (g_handles[i].handle != handle) continue;
        if (g_handles[i].domain != from) continue;
        if (!g_handles[i].chan || !g_handles[i].chan->live) return NULL;
        return g_handles[i].chan;
    }
    return NULL;
}

u32 xipc_pending(const xchan_t *c) { return c ? c->count : 0; }

xstatus_t xipc_send(xchan_t *c, u64 tag, const void *data, u32 len, u32 timeout_ms)
{
    if (!g_inited) return XE_STATE;
    if (!c || !c->live) return XE_NOENT;
    if (len > XIPC_MAX_PAYLOAD) return XE_INVAL;
    if (len && !data) return XE_INVAL;

    if (c->count == c->depth) {
        if (timeout_ms == 0) return XE_AGAIN;
        /* 阻塞模型在 G4 线程上下文实现；此处直接报告超时，不假成功 */
        return XE_TIMEDOUT;
    }

    xmsg_t *m = &c->ring[c->tail];
    m->tag = tag;
    m->len = len;
    const u8 *s = (const u8 *)data;
    for (u32 i = 0; i < len; i++) m->data[i] = s[i];
    c->tail = (c->tail + 1) % c->depth;
    c->count++;
    return XOK;
}

xstatus_t xipc_recv(xchan_t *c, u64 *tag, void *buf, u32 *len, u32 timeout_ms)
{
    if (!g_inited) return XE_STATE;
    if (!c || !c->live) return XE_NOENT;
    if (!tag || !len) return XE_INVAL;

    if (c->count == 0) {
        if (timeout_ms == 0) return XE_AGAIN;
        return XE_TIMEDOUT;
    }

    xmsg_t *m = &c->ring[c->head];
    if (*len < m->len) {
        /* 缓冲区不足：不消费消息，报告所需长度（调用方按需重试） */
        *len = m->len;
        return XE_NOSPC;
    }
    *tag = m->tag;
    if (buf && m->len) {
        u8 *d = (u8 *)buf;
        for (u32 i = 0; i < m->len; i++) d[i] = m->data[i];
    }
    *len = m->len;
    c->head = (c->head + 1) % c->depth;
    c->count--;
    return XOK;
}

/* ---------------- 同步原语 ---------------- */

xstatus_t xlock_init(xmutex_t *m)
{
    if (!m) return XE_INVAL;
    m->locked = 0;
    m->owner = 0;
    return XOK;
}

xstatus_t xlock_lock(xmutex_t *m, u32 token, u32 timeout_ms)
{
    if (!m) return XE_INVAL;
    if (!token) return XE_INVAL;
    if (m->locked) {
        if (m->owner == token) return XE_BUSY;    /* 重复加锁 */
        if (timeout_ms == 0) return XE_AGAIN;
        return XE_TIMEDOUT;                        /* 未接入调度前的保守返回 */
    }
    m->locked = 1;
    m->owner = token;
    return XOK;
}

xstatus_t xlock_unlock(xmutex_t *m, u32 token)
{
    if (!m) return XE_INVAL;
    if (!m->locked) return XE_STATE;
    if (m->owner != token) return XE_PERM;        /* 非持有者解锁 */
    m->locked = 0;
    m->owner = 0;
    return XOK;
}

bool_t xlock_held(const xmutex_t *m) { return m ? (m->locked != 0) : false; }

/* 统计某域仍存活的端点数（AshWatch 用：不信任沙箱自报的计数） */
u32 xipc_domain_live(xdomain_id_t domain)
{
    u32 n = 0;
    for (u32 i = 0; i < XIPC_MAX_CHANS; i++) {
        xchan_t *c = g_chans[i];
        if (c && c->live && c->owner == domain) n++;
    }
    return n;
}
