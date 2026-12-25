/* XIPC —— 进程间通信与同步原语（冻结接口，见 spec/07） */
#ifndef XINUX_XIPC_H
#define XINUX_XIPC_H
#include <xinux/types.h>
#include <xinux/error.h>
#include <xinux/domains.h>

#define XIPC_MAX_PAYLOAD 1024
#define XIPC_MAX_DEPTH   64
#define XIPC_MAX_CHANS   256
#define XIPC_MAX_HANDLES 128
#define XIPC_WAIT_FOREVER 0xFFFFFFFFu
#define XIPC_MAX_DOMAINS_ 64

typedef struct xchan xchan_t;

xstatus_t xipc_init(void);
xstatus_t xipc_create(xdomain_id_t owner, u32 depth, xchan_t **out);
xstatus_t xipc_destroy(xchan_t *c);
xstatus_t xipc_export(xchan_t *c, xdomain_id_t to, u32 *handle_out);
xchan_t  *xipc_import(xdomain_id_t from, u32 handle);
xstatus_t xipc_send(xchan_t *c, u64 tag, const void *data, u32 len, u32 timeout_ms);
xstatus_t xipc_recv(xchan_t *c, u64 *tag, void *buf, u32 *len, u32 timeout_ms);
u32       xipc_pending(const xchan_t *c);
xstatus_t xipc_destroy_domain(xdomain_id_t domain);

/* 同步原语 */
typedef struct { u32 locked; u32 owner; } xmutex_t;
xstatus_t xlock_init(xmutex_t *m);
xstatus_t xlock_lock(xmutex_t *m, u32 token, u32 timeout_ms);
xstatus_t xlock_unlock(xmutex_t *m, u32 token);
bool_t    xlock_held(const xmutex_t *m);

#endif

/* 某域仍存活的端点数（AshWatch 核查用） */
u32       xipc_domain_live(xdomain_id_t domain);
