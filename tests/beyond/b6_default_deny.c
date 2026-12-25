/* B6 对照实验：默认拒绝矩阵
 *
 * 命题：未显式授予的能力一律拒绝，且这一点可被直接断言（不是"配置对了才对"）。
 * 对照：Linux 默认策略分散在 socket 权限/SELinux/seccomp，组合行为难推理。
 *
 * 做法：新建域后立即尝试 6 类操作，全部必须拒绝；逐项授予后逐项放行。
 */
#include <xinux/xns.h>
#include <xinux/xac.h>
#include <xinux/xhandle.h>
#include <xinux/xipc.h>
#include <xinux/xfs.h>
#include <xinux/domains.h>
#include <xinux/abssl.h>
#include <stdio.h>

static unsigned denied, total;

static void expect_deny(const char *what, xstatus_t rc)
{
    total++;
    int ok = (rc == XE_PERM || rc == XE_DENY);
    if (ok) denied++;
    printf("  %-22s -> %s (rc=%d)\n", what, ok ? "拒绝" : "放行（失败）", (int)rc);
}

static void expect_allow(const char *what, xstatus_t rc)
{
    total++;
    int ok = (rc == XOK);
    if (ok) denied++;
    printf("  %-22s -> %s (rc=%d)\n", what, ok ? "放行" : "拒绝（失败）", (int)rc);
}

int main(void)
{
    xdomain_init(); xssl_early_init(); xssl_init();
    xh_init(); xipc_init(); xns_init(); xfs_init();

    xdomain_t *a = NULL, *b = NULL;
    xdomain_create(XDOMAIN_APP, &a);
    xdomain_create(XDOMAIN_SANDBOX, &b);

    printf("B6 默认拒绝对照实验\n");

    /* 1-2 网络：默认无权限 */
    xsock_t *s = NULL;
    expect_deny("tcp socket", xns_socket(a->id, XNS_PROTO_TCP, &s));
    expect_deny("raw socket", xns_socket(a->id, XNS_PROTO_RAW, &s));

    /* 3 跨域导出端点 */
    xchan_t *ch = NULL;
    xipc_create(a->id, 4, &ch);
    u32 h = 0;
    expect_deny("跨域导出端点", xipc_export(ch, b->id, &h));

    /* 4 跨域查询句柄 */
    xcap_t cap = { .kind = XAC_KIND_READ, .object = 1, .ops = XAC_OP_READ, .revoked = 0 };
    xhandle_t hh;
    xh_grant(a->id, &cap, &hh);
    xcap_t got;
    expect_deny("跨域查句柄", xh_lookup(b->id, hh, &got));

    /* 5 XAC：无能力对象的访问 */
    xsubject_t subj = { .label = { 1, XDOMAIN_APP, a->id, 0 }, .caps = NULL, .cap_len = 0 };
    xrequest_t req = { .object = 0xDEAD, .kind = XAC_KIND_READ, .ops = XAC_OP_READ,
                       .object_label = { 1, XDOMAIN_APP, a->id, 0 },
                       .domain_shared = 1, .required_trust = 0 };
    total++;
    if (xac_evaluate(&subj, &req) == XAC_DENY) denied++; else printf("  无能力对象 -> 放行（失败）\n");

    /* 6 授予后应当放行（证明拒绝不是"永远拒绝"的假象） */
    xdomain_share(a->id, b->id, true);
    expect_allow("共享后导出端点", xipc_export(ch, b->id, &h));
    expect_allow("共享后查句柄", xh_lookup(a->id, hh, &got));

    printf("  默认拒绝项      : %u/%u\n", denied, total);
    printf("  结论            : %s\n", denied == total ? "通过（无授予即拒绝）" : "失败");
    return denied == total ? 0 : 1;
}
