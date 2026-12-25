#include "xunit.h"
#include <xac_c.inc>

static xcap_t mk(u32 kind, u64 obj, u32 ops)
{
    xcap_t c; c.kind = kind; c.object = obj; c.ops = ops; c.revoked = 0; return c;
}

void test_xac_matrix(void)
{
    CASE("XAC 判定矩阵");
    xcap_t caps[2] = { mk(KIND_READ, 0xAA, OP_READ | OP_WRITE), mk(KIND_READ, 0xBB, OP_READ) };
    xsubject_t s;
    s.label.level = 2; s.label.domain_class = 2; s.label.domain_id = 5; s.label.tag_bits = 0;
    s.caps = caps; s.cap_len = 2;

    xrequest_t r = { .object = 0xAA, .kind = KIND_READ, .ops = OP_READ,
                     .object_label = { .level = 1, .domain_class = 2, .domain_id = 5, .tag_bits = 0 },
                     .domain_shared = 1, .required_trust = 1 };

    CHECK_EQ(xac_evaluate(&s, &r), XAC_ALLOW);

    r.ops = OP_WRITE;
    CHECK_EQ(xac_evaluate(&s, &r), XAC_ALLOW);

    r.object = 0xBB;         /* 只有 OP_READ */
    r.ops = OP_WRITE;
    CHECK_EQ(xac_evaluate(&s, &r), XAC_DENY);

    r.object = 0xCC;         /* 无任何能力 */
    r.ops = OP_READ;
    CHECK_EQ(xac_evaluate(&s, &r), XAC_DENY);

    r.object = 0xAA; r.ops = OP_READ;
    r.object_label.level = 3;   /* 客体更敏感 */
    CHECK_EQ(xac_evaluate(&s, &r), XAC_DENY);

    r.object_label.level = 1;
    r.required_trust = 3;       /* 信任等级不足 */
    CHECK_EQ(xac_evaluate(&s, &r), XAC_DENY);

    r.required_trust = 1;
    r.object_label.domain_id = 6;   /* 跨域未共享 */
    r.domain_shared = 0;
    CHECK_EQ(xac_evaluate(&s, &r), XAC_DENY);
    r.domain_shared = 1;
    CHECK_EQ(xac_evaluate(&s, &r), XAC_ALLOW);

    r.object_label.domain_id = 5;
    caps[0].revoked = 1;
    CHECK_EQ(xac_evaluate(&s, &r), XAC_DENY);
    caps[0].revoked = 0;

    /* 空能力表与 NULL 参数 */
    s.cap_len = 0;
    CHECK_EQ(xac_evaluate(&s, &r), XAC_DENY);
    s.cap_len = 2;
    CHECK_EQ(xac_evaluate(NULL, &r), XAC_DENY);
    CHECK_EQ(xac_evaluate(&s, NULL), XAC_DENY);
}

void test_xac_derive(void)
{
    CASE("能力派生约束");
    xcap_t parent = mk(KIND_READ, 0x10, OP_READ | OP_WRITE);
    xcap_t child = mk(KIND_READ, 0x10, OP_READ);
    CHECK_EQ(xac_derive_cap(&parent, &child), 0);

    child.ops = OP_READ | 8u;      /* 超出父集合 */
    CHECK_EQ(xac_derive_cap(&parent, &child), -1);

    child = mk(KIND_READ, 0x11, OP_READ);   /* 换对象 */
    CHECK_EQ(xac_derive_cap(&parent, &child), -1);

    child = mk(KIND_WRITE, 0x10, OP_READ);  /* 换种类 */
    CHECK_EQ(xac_derive_cap(&parent, &child), -1);

    child = mk(KIND_READ, 0x10, OP_READ);
    parent.revoked = 1;
    CHECK_EQ(xac_derive_cap(&parent, &child), -1);

    CHECK_EQ(xac_derive_cap(NULL, &child), -1);
}
