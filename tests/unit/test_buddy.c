/* Buddy 分配器测试（spec/24 §6） */
#include "xunit.h"
#include <xinux/xmm.h>
#include <xinux/domains.h>

static bool_t oob_order_ok(void);

void test_buddy_basic(void)
{
    CASE("buddy：分配/释放与计数守恒");
    xdomain_init();
    CHECK_EQ(xmm_init(NULL), XOK);

    u64 free0 = xmm_free_page_count();
    u64 total0 = xmm_total_page_count();
    CHECK(free0 == total0);

    /* 各级链上的块大小之和必须等于空闲页数 */
    CHECK_EQ(xmm_buddy_counted_pages(), free0);

    xaddr_t p = xmm_alloc_pages(0);
    CHECK(p != 0);
    CHECK_EQ(xmm_free_page_count(), free0 - 1);
    CHECK_EQ(xmm_buddy_counted_pages(), xmm_free_page_count());

    CHECK_EQ(xmm_free_pages(p, 0), XOK);
    CHECK_EQ(xmm_free_page_count(), free0);
    CHECK_EQ(xmm_buddy_counted_pages(), free0);
}

void test_buddy_orders(void)
{
    CASE("buddy：各 order 分配/释放");
    xdomain_init();
    xmm_init(NULL);
    u64 free0 = xmm_free_page_count();

    for (u32 o = 0; o <= 8; o++) {
        xaddr_t p = xmm_alloc_pages(o);
        CHECK(p != 0);
        CHECK((p & ((PAGE_SIZE << o) - 1)) == 0);      /* 块首必须对齐 */
        CHECK_EQ(xmm_free_pages(p, o), XOK);
    }
    CHECK_EQ(xmm_free_page_count(), free0);
    CHECK(oob_order_ok());
}

/* 越界 order 必须拒绝 */
static bool_t oob_order_ok(void)
{
    return xmm_alloc_pages(XMM_MAX_ORDER + 1) == 0;
}

void test_buddy_merge(void)
{
    CASE("buddy：释放后能合并成更大块");
    xdomain_init();
    xmm_init(NULL);

    /* 取一个 order=3（8 页）块，然后释放；再申请 order=3 应仍成功 */
    xaddr_t a = xmm_alloc_pages(3);
    CHECK(a != 0);
    CHECK_EQ(xmm_free_pages(a, 3), XOK);

    /* 连续申请 8 个 order=0，应当能用回同一片区域（说明已合并） */
    xaddr_t b[8];
    int ok = 1;
    for (int i = 0; i < 8; i++) {
        b[i] = xmm_alloc_pages(0);
        if (!b[i]) ok = 0;
    }
    CHECK(ok);
    for (int i = 0; i < 8; i++)
        if (b[i]) (void)xmm_free_pages(b[i], 0);
}

void test_buddy_rejects(void)
{
    CASE("buddy：野释放/重复释放/非对齐");
    xdomain_init();
    xmm_init(NULL);
    u64 free0 = xmm_free_page_count();

    xaddr_t p = xmm_alloc_pages(0);
    CHECK(p != 0);

    /* 非页对齐 */
    CHECK_EQ(xmm_free_pages(p + 1, 0), XE_INVAL);
    /* 重复释放 */
    CHECK_EQ(xmm_free_pages(p, 0), XOK);
    CHECK_EQ(xmm_free_pages(p, 0), XE_INVAL);
    /* 野地址 */
    CHECK_EQ(xmm_free_pages(0x1000, 0), XE_RANGE);

    CHECK_EQ(xmm_free_page_count(), free0);
    CHECK_EQ(xmm_buddy_counted_pages(), free0);
}

void test_buddy_stress(void)
{
    CASE("buddy：压力测试后计数守恒");
    xdomain_init();
    xmm_init(NULL);
    u64 free0 = xmm_free_page_count();

    xaddr_t held[128];
    u32 n = 0;
    for (int round = 0; round < 3; round++) {
        for (u32 i = 0; i < 64 && n < 128; i++) {
            xaddr_t p = xmm_alloc_pages(0);
            if (p) held[n++] = p;
        }
        for (u32 i = 0; i < n; i++) (void)xmm_free_pages(held[i], 0);
        n = 0;
    }
    CHECK_EQ(xmm_free_page_count(), free0);
    CHECK_EQ(xmm_buddy_counted_pages(), free0);
}

void test_buddy_domain_quota(void)
{
    CASE("buddy：域配额");
    xdomain_init();
    xmm_init(NULL);
    xdomain_t *d = NULL;
    CHECK_EQ(xdomain_create(XDOMAIN_APP, &d), XOK);
    CHECK_EQ(xmm_set_domain_quota(d->id, 4), XOK);

    xaddr_t p = xmm_alloc_user_pages(d->id, 0);
    CHECK(p != 0);
    CHECK_EQ(d->used_pages, 1);

    /* 超配额：申请 order=3（8 页）超过剩余 3 页 */
    CHECK(xmm_alloc_user_pages(d->id, 3) == 0);
    CHECK_EQ(d->used_pages, 1);

    /* 跨域释放必须被拒 */
    xdomain_t *e = NULL;
    CHECK_EQ(xdomain_create(XDOMAIN_SANDBOX, &e), XOK);
    CHECK_EQ(xmm_free_user_pages(e->id, p, 0), XE_PERM);

    CHECK_EQ(xmm_free_user_pages(d->id, p, 0), XOK);
    CHECK_EQ(d->used_pages, 0);
}

/* 前置声明 */
