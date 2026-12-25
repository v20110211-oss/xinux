#ifndef XINUX_DOMAINS_H
#define XINUX_DOMAINS_H
#include <xinux/types.h>
#include <xinux/xconfig.h>
#include <xinux/error.h>

typedef u16 xdomain_id_t;
#define XDOMAIN_SYSTEM  0u
#define XDOMAIN_INVALID 0xFFFFu

typedef enum {
    XDOMAIN_ROOT   = 0,   /* 根域：启动期唯一特权域，不可动态创建 */
    XDOMAIN_INFRA  = 1,
    XDOMAIN_APP    = 2,
    XDOMAIN_SANDBOX= 3,
} xdomain_class_t;

typedef struct xdomain {
    xdomain_id_t    id;
    u8              domain_class;
    u8              live;
    u8              trust_level;
    u8              _pad;
    u64             quota_pages;
    u64             used_pages;
} xdomain_t;

xstatus_t   xdomain_init(void);
xstatus_t   xdomain_create(u8 domain_class, xdomain_t **out);
xstatus_t   xdomain_destroy(xdomain_id_t id);
xdomain_t  *xdomain_get(xdomain_id_t id);
/* A→B 默认拒绝；表内对称位表示已授权共享域 */
xstatus_t   xdomain_share(xdomain_id_t a, xdomain_id_t b, bool_t allow);
bool_t      xdomain_shared(xdomain_id_t a, xdomain_id_t b);
u32         xdomain_count(void);
#endif
