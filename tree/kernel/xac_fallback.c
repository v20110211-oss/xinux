/* XAC 判定的 C 实现。
 *
 * 与 tree/rust/xac_core 的 Rust 实现语义等价；两者共用 tests/unit/test_xac.c，
 * 任一侧改动必须同时更新另一侧。内核链接时优先使用 Rust 版本。
 */
#include <xinux/xac.h>
#include <xinux/domains.h>

#ifndef XINUX_HAVE_RUST_XAC

int xac_evaluate(const xsubject_t *s, const xrequest_t *r)
{
    if (!s || !r) return XAC_DENY;

    if (s->label.domain_id != r->object_label.domain_id && !r->domain_shared)
        return XAC_DENY;

    if (s->label.level < r->object_label.level) return XAC_DENY;
    if (s->label.level < r->required_trust) return XAC_DENY;

    for (usize i = 0; i < s->cap_len; i++) {
        const xcap_t *c = &s->caps[i];
        if (c->revoked) continue;
        if (c->kind != r->kind || c->object != r->object) continue;
        if ((c->ops & r->ops) != r->ops) continue;
        if ((r->ops & XAC_OP_ADMIN) && s->label.domain_class != XDOMAIN_ROOT)
            return XAC_CONFIRM;
        return XAC_ALLOW;
    }
    return XAC_DENY;
}

int xac_derive_cap(const xcap_t *p, const xcap_t *c)
{
    if (!p || !c) return -1;
    if (p->revoked || c->revoked) return -1;
    if (p->kind != c->kind || p->object != c->object) return -1;
    if (c->ops & ~p->ops) return -1;
    return 0;
}

#endif /* XINUX_HAVE_RUST_XAC */

int xac_check(xdomain_id_t subj_domain, const xsubject_t *s, const xrequest_t *r)
{
    if (!s || !r) return XAC_DENY;
    xrequest_t rr = *r;
    if (subj_domain != r->object_label.domain_id)
        rr.domain_shared = xdomain_shared(subj_domain, r->object_label.domain_id) ? 1u : 0u;
    return xac_evaluate(s, &rr);
}
