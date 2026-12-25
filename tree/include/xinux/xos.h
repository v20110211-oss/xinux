/* XOS / AshWatch —— 一次性沙箱与烟头看门狗（冻结接口，见 spec/15） */
#ifndef XINUX_XOS_H
#define XINUX_XOS_H
#include <xinux/types.h>
#include <xinux/error.h>
#include <xinux/domains.h>

#define XOS_MAX_SANDBOX 16

#define XOS_FLAG_NET       0x01
#define XOS_FLAG_FS_VIEW   0x02
#define XOS_FLAG_DEVICE    0x04
#define XOS_FLAG_IPC_EXPORT 0x08

typedef enum {
    XOS_CREATED = 0,
    XOS_ACTIVE,
    XOS_VALIDATING,
    XOS_DESTROYING,
    XOS_DESTROYED,
    XOS_QUARANTINED,
} xos_state_t;

typedef struct xos_sandbox {
    u32 id;
    xdomain_id_t domain;
    u32 flags;
    u32 state;
    u32 max_pages, used_pages;
    u32 max_handles, used_handles;
    u32 max_chans, used_chans;
    u8  live;
    u8  _pad[3];
} xos_sandbox_t;

xstatus_t   xos_init(void);
xstatus_t   xos_create(xdomain_id_t host, u32 flags, xos_sandbox_t **out);
xstatus_t   xos_activate(xos_sandbox_t *sb);
xstatus_t   xos_destroy(xos_sandbox_t *sb);
xos_state_t xos_state(const xos_sandbox_t *sb);
u32         xos_alive_count(void);
xstatus_t   xos_set_limits(xos_sandbox_t *sb, u32 max_pages, u32 max_handles, u32 max_chans);
xstatus_t   xos_use_pages(xos_sandbox_t *sb, u32 pages);
xstatus_t   xos_release_pages(xos_sandbox_t *sb, u32 pages);
xstatus_t   xos_use_handle(xos_sandbox_t *sb);
xstatus_t   xos_release_handle(xos_sandbox_t *sb);
xstatus_t   xos_use_chan(xos_sandbox_t *sb);
xstatus_t   xos_release_chan(xos_sandbox_t *sb);
xos_sandbox_t *xos_get(u32 id);

typedef struct {
    u32 leaked_pages;
    u32 leaked_handles;
    u32 leaked_chans;
    u32 leaked_threads;
    u32 cross_domain_refs;
    u32 ledger_mismatch;
} xash_report_t;

xstatus_t xash_init(void);
xstatus_t xash_check(xos_sandbox_t *sb, xash_report_t *rep);
xstatus_t xash_sweep(void);
u32       xash_quarantine_count(void);
u32       xash_clean_count(void);

#endif
