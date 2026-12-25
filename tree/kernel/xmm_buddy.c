/* XMM —— buddy（伙伴）物理页分配器
 *
 * 替换原先的位图线性扫描实现，接口不变（spec/24）。
 *
 * 核心：空闲块按 order 分级，每级一条双向链表；释放时与伙伴合并。
 * 伙伴地址 = addr ^ (PAGE_SIZE << order)。
 */
#include <xinux/xmm.h>
#include <xinux/hal.h>
#include <xinux/log.h>

/* 空闲块头：放在块首 32 字节（块本身一定 >= 4KiB） */
typedef struct xfree {
    struct xfree *next;
    struct xfree *prev;
    u32 order;
    u32 in_list;          /* 防重复入链 */
    u32 tag;              /* 调试用：0xB10C 表示是合法空闲块 */
    u32 _pad;
} xfree_t;

#define XFREE_TAG 0xB10C0000u

typedef struct {
    xfree_t *head;
    u64      count;       /* 该级空闲块数 */
} xfree_area_t;

static xfree_area_t g_free_area[XMM_MAX_ORDER + 1];

#ifdef XINUX_HOST_TEST
#define XMM_POOL_PAGES (4096)
static char g_pool_area[XMM_POOL_PAGES * PAGE_SIZE] __attribute__((aligned(PAGE_SIZE)));
#define POOL_BASE ((xaddr_t)(unsigned long)g_pool_area)
static u64 g_pool_pages = XMM_POOL_PAGES;
#else
static xaddr_t g_pool_base;
static u64     g_pool_pages;
#define POOL_BASE g_pool_base
#endif

static u64 g_total_pages;
static u64 g_free_pages;
static bool_t g_inited;

/* 域归属表：每页一个域 id（0xFF = 未分配） */
static u8 *g_owner;
#ifdef XINUX_HOST_TEST
static u8 g_owner_storage[XMM_POOL_PAGES];
#else
/* 内核：域归属表跟随页池一起放置 */
#endif

/* ---------------- 链表操作 ---------------- */

static void list_push(u32 order, xfree_t *blk)
{
    xfree_area_t *a = &g_free_area[order];
    blk->order = order;
    blk->in_list = 1;
    blk->tag = XFREE_TAG;
    blk->prev = NULL;
    blk->next = a->head;
    if (a->head) a->head->prev = blk;
    a->head = blk;
    a->count++;
}

static void list_remove(u32 order, xfree_t *blk)
{
    xfree_area_t *a = &g_free_area[order];
    if (blk->prev) blk->prev->next = blk->next;
    else a->head = blk->next;
    if (blk->next) blk->next->prev = blk->prev;
    blk->next = NULL;
    blk->prev = NULL;
    blk->in_list = 0;
    if (a->count) a->count--;
}

/* ---------------- 初始化 ---------------- */

xstatus_t xmm_init(const xboot_params_t *bp)
{
    (void)bp;
    for (u32 i = 0; i <= XMM_MAX_ORDER; i++) {
        g_free_area[i].head = NULL;
        g_free_area[i].count = 0;
    }

#ifdef XINUX_HOST_TEST
    g_pool_pages = XMM_POOL_PAGES;
    g_owner = g_owner_storage;
#else
    /*
     * 早期启动路径：PVH 直接引导时没有引导器提供内存图（xboot_params_t 为 NULL）。
     * 这时使用固定的安全区：从内核镜像结束之后 2MiB 对齐处开始。
     * 这是 QEMU 默认 256MiB 内存里的安全区间，不覆盖内核与启动信息。
     */
    if (!bp || !bp->heap_hint) {
        extern char __kernel_end[];
        xaddr_t kend = (xaddr_t)(unsigned long)__kernel_end;
        xaddr_t base = ALIGN_UP(kend + MiB(2), MiB(2));
        xwarn("xmm: no boot memory map, using fallback pool @%llx", (unsigned long long)base);
        g_pool_base = base;
        g_pool_pages = XMM_POOL_PAGES_DEFAULT;
        g_owner = (u8 *)(g_pool_base + g_pool_pages * PAGE_SIZE);
    } else {
        g_pool_base = ALIGN_UP(bp->heap_hint, MiB(2));
        g_pool_pages = XMM_POOL_PAGES_DEFAULT;
        /* 域归属表紧跟页池之后 */
        g_owner = (u8 *)(g_pool_base + g_pool_pages * PAGE_SIZE);
    }
#endif

    for (u64 i = 0; i < g_pool_pages; i++) g_owner[i] = 0xFF;

    g_total_pages = g_pool_pages;
    g_free_pages = 0;

    /* 把整个池按最大能整除的 order 切成块挂链 */
    xaddr_t base = POOL_BASE;
    u64 remain = g_pool_pages;
    while (remain) {
        u32 order = 0;
        while ((1ULL << (order + 1)) <= remain && order + 1 <= XMM_MAX_ORDER) order++;
        /* 对块首地址按块大小对齐 */
        while (order > 0 && (base & ((PAGE_SIZE << order) - 1))) order--;

        xfree_t *blk = (xfree_t *)(unsigned long)base;
        list_push(order, blk);
        g_free_pages += (1ULL << order);

        base += PAGE_SIZE << order;
        remain -= (1ULL << order);
    }

    g_inited = true;
    xprint("xmm: buddy pool %llu pages (%llu KiB)",
           (unsigned long long)g_total_pages,
           (unsigned long long)(g_total_pages * PAGE_SIZE / 1024));
    return XOK;
}

bool_t xmm_ready(void) { return g_inited; }

/* ---------------- 分配 ---------------- */

static xaddr_t take_block(u32 want_order)
{
    for (u32 o = want_order; o <= XMM_MAX_ORDER; o++) {
        if (!g_free_area[o].head) continue;

        xfree_t *blk = g_free_area[o].head;
        list_remove(o, blk);
        xaddr_t addr = (xaddr_t)(unsigned long)blk;

        /* 逐级二分下放，把另一半挂到低一级 */
        while (o > want_order) {
            o--;
            xaddr_t buddy = addr + (PAGE_SIZE << o);
            list_push(o, (xfree_t *)(unsigned long)buddy);
            g_free_pages += 0;   /* 仍在空闲池内，总数不变 */
        }
        /* 整体从空闲池扣除 */
        g_free_pages -= (PAGE_SIZE << want_order) / PAGE_SIZE;
        return addr;
    }
    return 0;
}

xaddr_t xmm_alloc_pages(u32 order)
{
    if (!g_inited) return 0;
    if (order > XMM_MAX_ORDER) return 0;
    u64 need = 1ULL << order;
    if (g_free_pages < need) return 0;
    return take_block(order);
}

/* ---------------- 释放与合并 ---------------- */

xstatus_t xmm_free_pages(xaddr_t pa, u32 order)
{
    if (!g_inited) return XE_STATE;
    if (order > XMM_MAX_ORDER) return XE_RANGE;
    if (pa & (PAGE_SIZE - 1)) return XE_INVAL;              /* 非页对齐 */
    if (pa < POOL_BASE) return XE_RANGE;

    u64 off_pages = (pa - POOL_BASE) / PAGE_SIZE;
    u64 cnt = 1ULL << order;
    if (off_pages + cnt > g_pool_pages) return XE_RANGE;
    if (pa & ((PAGE_SIZE << order) - 1)) return XE_INVAL;   /* 块首必须按块大小对齐 */

    xfree_t *blk = (xfree_t *)(unsigned long)pa;
    /* 已经在空闲链上 = 重复释放 */
    if (blk->tag == XFREE_TAG && blk->in_list) return XE_INVAL;

    g_free_pages += cnt;

    /* 与伙伴合并 */
    u32 o = order;
    xaddr_t addr = pa;
    while (o < XMM_MAX_ORDER) {
        xaddr_t buddy_addr = addr ^ (PAGE_SIZE << o);
        if (buddy_addr < POOL_BASE) break;
        u64 boff = (buddy_addr - POOL_BASE) / PAGE_SIZE;
        if (boff + (1ULL << o) > g_pool_pages) break;

        xfree_t *buddy = (xfree_t *)(unsigned long)buddy_addr;
        if (buddy->tag != XFREE_TAG || !buddy->in_list || buddy->order != o) break;

        list_remove(o, buddy);
        if (buddy_addr < addr) addr = buddy_addr;
        o++;
    }

    list_push(o, (xfree_t *)(unsigned long)addr);
    return XOK;
}

u64 xmm_free_page_count(void) { return g_free_pages; }
u64 xmm_total_page_count(void) { return g_total_pages; }
u64 xmm_used_page_count(void) { return g_total_pages - g_free_pages; }

/* ---------------- 带域标签的用户页 ---------------- */

xaddr_t xmm_alloc_user_pages(xdomain_id_t domain, u32 order)
{
    if (!g_inited) return 0;
    xdomain_t *d = xdomain_get(domain);
    if (!d) return 0;

    u64 need = 1ULL << order;
    if (d->quota_pages && d->used_pages + need > d->quota_pages) return 0;

    xaddr_t pa = xmm_alloc_pages(order);
    if (!pa) return 0;

    u64 off = (pa - POOL_BASE) / PAGE_SIZE;
    for (u64 i = 0; i < need; i++) g_owner[off + i] = (u8)domain;
    d->used_pages += need;
    return pa;
}

xstatus_t xmm_free_user_pages(xdomain_id_t domain, xaddr_t pa, u32 order)
{
    if (!g_inited) return XE_STATE;
    if (pa < POOL_BASE) return XE_RANGE;
    u64 off = (pa - POOL_BASE) / PAGE_SIZE;
    u64 need = 1ULL << order;
    if (off + need > g_pool_pages) return XE_RANGE;

    xdomain_t *d = xdomain_get(domain);
    if (!d) return XE_NOENT;

    for (u64 i = 0; i < need; i++)
        if (g_owner[off + i] != (u8)domain) return XE_PERM;

    xstatus_t rc = xmm_free_pages(pa, order);
    if (rc != XOK) return rc;

    for (u64 i = 0; i < need; i++) g_owner[off + i] = 0xFF;
    d->used_pages -= need;
    return XOK;
}

xstatus_t xmm_set_domain_quota(xdomain_id_t domain, u64 pages)
{
    xdomain_t *d = xdomain_get(domain);
    if (!d) return XE_NOENT;
    if (pages && pages < d->used_pages) return XE_BUSY;
    d->quota_pages = pages;
    return XOK;
}

/* 交叉校验：各级链上的块数 × 大小 必须等于空闲页数（spec/24 §3.3） */
u64 xmm_buddy_counted_pages(void)
{
    u64 sum = 0;
    for (u32 o = 0; o <= XMM_MAX_ORDER; o++){
        for (xfree_t *b = g_free_area[o].head; b; b = b->next)
            sum += 1ULL << o;
    }
    return sum;
}

/* 内核堆块头 */
typedef struct xheap_hdr {
    usize size;            /* 含头部的总长度 */
    usize free;            /* 1 = 空闲 */
    struct xheap_hdr *next;
    struct xheap_hdr *prev;
    u32 canary;
} xheap_hdr_t;

#define HEAP_CANARY 0x48454150u   /* "HEAP" */
static u64 g_heap_bytes;

/* ------------------------------------------------------------------ */
/* 内核堆                                                             */
/* ------------------------------------------------------------------ */

#define KHEAP_SIZE (1024 * 1024)
static char g_kheap[KHEAP_SIZE] __attribute__((aligned(16)));
static xheap_hdr_t *g_heap_head = NULL;
static bool_t g_heap_inited = false;

static void heap_init_once(void)
{
    if (g_heap_inited) return;
    g_heap_head = (xheap_hdr_t *)g_kheap;
    g_heap_head->size = KHEAP_SIZE;
    g_heap_head->free = 1;
    g_heap_head->next = NULL;
    g_heap_head->prev = NULL;
    g_heap_head->canary = HEAP_CANARY;
    g_heap_inited = true;
}

static void heap_coalesce(xheap_hdr_t *h)
{
    if (h->next && h->next->free) {
        h->size += h->next->size;
        h->next = h->next->next;
        if (h->next) h->next->prev = h;
    }
    if (h->prev && h->prev->free) {
        h->prev->size += h->size;
        h->prev->next = h->next;
        if (h->next) h->next->prev = h->prev;
    }
}

void *xmm_kmalloc(usize size)
{
    heap_init_once();
    if (size == 0) return NULL;
    usize need = ALIGN_UP(size + sizeof(xheap_hdr_t), 16);

    for (xheap_hdr_t *h = g_heap_head; h; h = h->next) {
        if (!h->free || h->size < need) continue;
        if (h->size >= need + sizeof(xheap_hdr_t) + 16) {
            xheap_hdr_t *split = (xheap_hdr_t *)((char *)h + need);
            split->size = h->size - need;
            split->free = 1;
            split->canary = HEAP_CANARY;
            split->next = h->next;
            split->prev = h;
            if (h->next) h->next->prev = split;
            h->next = split;
            h->size = need;
        }
        h->free = 0;
        g_heap_bytes += h->size;
        return (char *)h + sizeof(xheap_hdr_t);
    }
    return NULL;
}

void *xmm_kzalloc(usize size)
{
    void *p = xmm_kmalloc(size);
    if (!p) return NULL;
    u8 *b = (u8 *)p;
    for (usize i = 0; i < size; i++) b[i] = 0;
    return p;
}

xstatus_t xmm_kfree(void *ptr)
{
    if (!ptr) return XOK;
    heap_init_once();
    char *p = (char *)ptr;
    if (p < g_kheap || p >= g_kheap + KHEAP_SIZE) return XE_INVAL;

    xheap_hdr_t *h = (xheap_hdr_t *)(p - sizeof(xheap_hdr_t));
    if (h->canary != HEAP_CANARY) return XE_INVAL;
    if (h->free) return XE_INVAL;   /* 重复释放 */
    h->free = 1;
    g_heap_bytes -= h->size;
    heap_coalesce(h);
    return XOK;
}

u64 xmm_heap_used(void) { return g_heap_bytes; }
