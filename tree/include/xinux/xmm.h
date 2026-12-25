/* XMM 对外头文件（冻结接口，见 spec/03） */
#ifndef XINUX_XMM_H
#define XINUX_XMM_H
#include <xinux/types.h>
#include <xinux/boot.h>
#include <xinux/domains.h>
#include <xinux/error.h>

#define XMM_MAX_ORDER   10          /* 单块最大 4 MiB */
#define XMM_MAX_DOMAIN_PAGES 8192
#ifndef XMM_POOL_PAGES_DEFAULT
#define XMM_POOL_PAGES_DEFAULT (16384)   /* 64 MiB 初始页池 */
#endif

xstatus_t xmm_init(const xboot_params_t *bp);
bool_t    xmm_ready(void);

xaddr_t   xmm_alloc_pages(u32 order);
xstatus_t xmm_free_pages(xaddr_t pa, u32 order);
u64       xmm_free_page_count(void);
u64       xmm_total_page_count(void);
u64       xmm_used_page_count(void);

void     *xmm_kmalloc(usize size);
void     *xmm_kzalloc(usize size);
xstatus_t xmm_kfree(void *p);
u64       xmm_heap_used(void);

xaddr_t   xmm_alloc_user_pages(xdomain_id_t domain, u32 order);
xstatus_t xmm_free_user_pages(xdomain_id_t domain, xaddr_t pa, u32 order);

/* buddy 交叉校验：各级链块大小之和应等于空闲页数（spec/24 §3） */
u64 xmm_buddy_counted_pages(void);

/* 域配额设置（0 表示不限；XRS 在 G4 调用） */
xstatus_t xmm_set_domain_quota(xdomain_id_t domain, u64 pages);

#endif
