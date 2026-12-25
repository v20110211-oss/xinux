#include "xunit.h"
#include <xinux/domains.h>

void test_domain_lifecycle(void)
{
    CASE("域生命周期");
    CHECK_EQ(xdomain_init(), XOK);
    xdomain_t *p = NULL;
    CHECK_EQ(xdomain_create(XDOMAIN_APP, &p), XOK);
    CHECK(p != NULL);
    CHECK_EQ(p->domain_class, XDOMAIN_APP);
    CHECK(xdomain_get(p->id) == p);

    xdomain_t *q = NULL;
    CHECK_EQ(xdomain_create(XDOMAIN_APP, &q), XOK);
    CHECK(q->id != p->id);

    CHECK_EQ(xdomain_destroy(p->id), XOK);
    CHECK(xdomain_get(p->id) == NULL);
    CHECK_EQ(xdomain_create(XDOMAIN_ROOT, &q), XE_PERM);
    CHECK_EQ(xdomain_create(0x7F, &q), XE_INVAL);
    CHECK_EQ(xdomain_create(XDOMAIN_APP, NULL), XE_INVAL);
}

void test_domain_default_deny(void)
{
    CASE("域间默认拒绝");
    xdomain_init();
    xdomain_t *a = NULL, *b = NULL;
    xdomain_create(XDOMAIN_INFRA, &a);
    xdomain_create(XDOMAIN_SANDBOX, &b);
    CHECK(!xdomain_shared(a->id, b->id));
    CHECK(!xdomain_shared(b->id, a->id));
    CHECK(!xdomain_shared(XDOMAIN_SYSTEM, a->id));
}

void test_domain_share_revoke(void)
{
    CASE("共享授权与撤销");
    xdomain_init();
    xdomain_t *a = NULL, *b = NULL;
    xdomain_create(XDOMAIN_INFRA, &a);
    xdomain_create(XDOMAIN_APP, &b);

    CHECK_EQ(xdomain_share(a->id, b->id, true), XOK);
    CHECK(xdomain_shared(a->id, b->id));
    CHECK(xdomain_shared(b->id, a->id));   /* 对称 */

    CHECK_EQ(xdomain_share(a->id, b->id, false), XOK);
    CHECK(!xdomain_shared(a->id, b->id));

    CHECK_EQ(xdomain_share(a->id, a->id, true), XE_INVAL);
    CHECK_EQ(xdomain_share(a->id, 9999, true), XE_RANGE);

    /* 销毁一方后共享位必须被清除（无悬空授权） */
    xdomain_share(a->id, b->id, true);
    CHECK_EQ(xdomain_destroy(b->id), XOK);
    CHECK(!xdomain_shared(a->id, b->id));
    xdomain_t *c = NULL;
    CHECK_EQ(xdomain_create(XDOMAIN_APP, &c), XOK);
    CHECK_EQ(c->id, b->id);              /* 槽位复用 */
    CHECK(!xdomain_shared(a->id, c->id)); /* 新域不得继承旧授权 */
}

void test_domain_destroy(void)
{
    CASE("销毁约束");
    xdomain_init();
    xdomain_t *a = NULL;
    xdomain_create(XDOMAIN_APP, &a);
    CHECK_EQ(xdomain_destroy(XDOMAIN_SYSTEM), XE_PERM);
    a->used_pages = 1;
    CHECK_EQ(xdomain_destroy(a->id), XE_BUSY);   /* 有资源占用时拒绝销毁 */
    a->used_pages = 0;
    CHECK_EQ(xdomain_destroy(a->id), XOK);
    CHECK_EQ(xdomain_destroy(a->id), XE_NOENT);
    CHECK_EQ(xdomain_count(), 1);                 /* 只剩根域 */
}
