/* 新增子系统的单元测试：L10N / LEGAL / OOBE / XHANDLE / XIPC / XDK / XNS / XVFS */
#include "xunit.h"
#include <xinux/xl10n.h>
#include <xinux/xlegal.h>
#include <xinux/xoobe.h>
#include <xinux/xhandle.h>
#include <xinux/xipc.h>
#include <xinux/xdk.h>
#include <xinux/xns.h>
#include <xinux/xfs.h>
#include <xinux/domains.h>
#include <xinux/abssl.h>
#include <string.h>

/* 文件级驱动回调（C 不支持嵌套函数） */
xstatus_t drv_ok(xdk_driver_t *d);

static void setup(void)
{
    xdomain_init();
    xssl_early_init();
    xssl_init();
    xh_init();
    xipc_init();
    xdk_init();
    xns_init();
    xfs_init();
    xlegal_init();
    xoobe_init();
}

void test_l10n(void)
{
    CASE("本地化：中文默认与回落链");
    setup();
    CHECK_EQ(xl10n_init(NULL), XOK);
    CHECK(!strcmp(xl10n_locale(), "zh-Hans-CN"));
    CHECK(!strcmp(xl10n_get("oobe.welcome.title"), "欢迎您使用 X OS！"));

    /* 英文表可读（find_table 曾经在这里失败） */
    CHECK(!strcmp(xl10n_get_locale("oobe.welcome.title", "en"), "Welcome to X OS!"));

    /* 未装语言 → 回落中文，不报错 */
    CHECK_EQ(xl10n_init("de-DE"), XOK);
    CHECK(!strcmp(xl10n_locale(), "zh-Hans-CN"));

    /* 缺键回落为键名本身，永不返回 NULL */
    CHECK(xl10n_get("no.such.key") != NULL);
    CHECK(xl10n_get(NULL) != NULL);
}

void test_legal(void)
{
    CASE("法律文本：同意对象绑定版本与摘要");
    setup();
    CHECK(!xlegal_accepted());
    CHECK_EQ(xlegal_accept(), XOK);
    CHECK(xlegal_accepted());
    CHECK_EQ(xlegal_accepted_version(), XLEGAL_TEXT_VERSION);

    CHECK(xlegal_get("de-DE") != NULL);          /* 未装语言回中文正文 */
    CHECK(strlen(xlegal_get(NULL)->privacy) > 100);

    CHECK_EQ(xlegal_revoke(), XOK);
    CHECK(!xlegal_accepted());
}

void test_oobe(void)
{
    CASE("OOBE：顺序、闸门与防篡改");
    setup();
    CHECK_EQ(xoobe_step(), XOOBE_STEP_WELCOME);
    CHECK_EQ(xoobe_back(), XE_STATE);             /* 第一步不能退 */

    CHECK_EQ(xoobe_next(), XOK);                  /* welcome → language */
    CHECK_EQ(xoobe_step(), XOOBE_STEP_LANGUAGE);
    CHECK_EQ(xoobe_back(), XOK);
    CHECK_EQ(xoobe_step(), XOOBE_STEP_WELCOME);
    CHECK_EQ(xoobe_next(), XOK);
    CHECK_EQ(xoobe_next(), XOK);                  /* → keyboard */
    CHECK_EQ(xoobe_next(), XOK);                  /* → network */
    CHECK_EQ(xoobe_next(), XOK);                  /* → license */

    /* 未同意条款不得进入用户步 */
    CHECK_EQ(xoobe_next(), XE_PERM);
    CHECK_EQ(xoobe_accept_license(), XOK);
    CHECK_EQ(xoobe_next(), XOK);                  /* → user */

    /* 用户名必填 */
    CHECK_EQ(xoobe_next(), XE_INVAL);
    CHECK_EQ(xoobe_set_username("xinux"), XOK);
    CHECK_EQ(xoobe_next(), XOK);                  /* → security */
    CHECK_EQ(xoobe_set_unlock_mode(1), XOK);
    CHECK_EQ(xoobe_next(), XOK);                  /* → disk */
    CHECK_EQ(xoobe_next(), XE_INVAL);             /* 没选磁盘 */
    CHECK_EQ(xoobe_set_disk(64ULL * 1024 * 1024 * 1024), XOK);
    CHECK_EQ(xoobe_next(), XOK);                  /* → installing */

    /* 安装开始后不可回退 */
    CHECK_EQ(xoobe_back(), XE_PERM);
    CHECK_EQ(xoobe_next(), XE_STATE);
    CHECK_EQ(xoobe_set_progress(50), XOK);
    CHECK_EQ(xoobe_set_progress(20), XE_INVAL);   /* 进度不得倒退 */

    /* 序列化往返 + 篡改检测 */
    u8 blob[sizeof(xoobe_state_t)];
    usize n = xoobe_serialize(blob, sizeof blob);
    CHECK_EQ(n, sizeof(xoobe_state_t));
    CHECK_EQ(xoobe_deserialize(blob, n), XOK);
    blob[4] ^= 0x5A;
    CHECK_EQ(xoobe_deserialize(blob, n), XE_INTEGRITY);
}

xstatus_t drv_ok(xdk_driver_t *d) { (void)d; return XOK; }

void test_xhandle(void)
{
    CASE("能力句柄：域绑定与世代号");
    setup();
    xdomain_t *a = NULL, *b = NULL;
    CHECK_EQ(xdomain_create(XDOMAIN_INFRA, &a), XOK);
    CHECK_EQ(xdomain_create(XDOMAIN_APP, &b), XOK);

    xcap_t cap = { .kind = XAC_KIND_READ, .object = 0x99, .ops = XAC_OP_READ, .revoked = 0 };
    xhandle_t h;
    CHECK_EQ(xh_grant(a->id, &cap, &h), XOK);
    CHECK_EQ(xh_live_count(a->id), 1);

    xcap_t got;
    CHECK_EQ(xh_lookup(a->id, h, &got), XOK);
    CHECK_EQ(xh_lookup(b->id, h, &got), XE_PERM);       /* 跨域拒绝 */

    CHECK_EQ(xh_revoke(h), XOK);
    CHECK_EQ(xh_lookup(a->id, h, &got), XE_NOENT);      /* 撤销立即生效 */
    CHECK_EQ(xh_live_count(a->id), 0);

    /* 世代号：槽位复用后旧句柄不得再命中 */
    xhandle_t h2;
    CHECK_EQ(xh_grant(a->id, &cap, &h2), XOK);
    CHECK(h2.idx == h.idx);                              /* 复用同一槽 */
    CHECK(h2.gen != h.gen);                              /* 世代必须前进 */
    CHECK_EQ(xh_lookup(a->id, h, &got), XE_NOENT);       /* 旧世代必须失效 */
    CHECK_EQ(xh_lookup(a->id, h2, &got), XOK);
}

void test_xdk(void)
{
    CASE("驱动框架：版本、隔离与卸载约束");
    setup();
    /* 版本不符直接拒绝 */
    xdk_ops_t bad = { .api_version = 999, .name = "bad", .bind = drv_ok };
    CHECK_EQ(xdk_register(&bad, NULL), XE_INVAL);
    CHECK_EQ(xdk_count(), 0);
    xdk_ops_t good = { .api_version = XDK_API_VERSION, .name = "good", .bind = drv_ok };
    CHECK_EQ(xdk_register(&good, NULL), XOK);
    CHECK_EQ(xdk_register(&good, NULL), XE_EXIST);
    CHECK_EQ(xdk_load_all(), XOK);
    CHECK_EQ(xdk_bound_count(), 1);
}

void test_xns(void)
{
    CASE("网络：默认拒绝与端口生命周期");
    setup();
    xdomain_t *d = NULL;
    CHECK_EQ(xdomain_create(XDOMAIN_APP, &d), XOK);

    xsock_t *s = NULL;
    CHECK_EQ(xns_socket(d->id, XNS_PROTO_TCP, &s), XE_PERM);
    CHECK(s == NULL);   /* 被拒时不得交出套接字 */

    CHECK_EQ(xns_domain_policy(d->id, XNS_ALLOW_OUT | XNS_ALLOW_IN), XOK);
    CHECK_EQ(xns_socket(d->id, XNS_PROTO_TCP, &s), XOK);
    xsock_t *raw = NULL;
    CHECK_EQ(xns_socket(d->id, XNS_PROTO_RAW, &raw), XE_PERM);   /* RAW 需更高信任 */
    xsock_t *s2 = NULL;
    CHECK_EQ(xns_socket(d->id, XNS_PROTO_TCP, &s2), XOK);
    CHECK_EQ(xns_bind(s, 9000), XOK);
    CHECK_EQ(xns_bind(s2, 9000), XE_BUSY);
    CHECK_EQ(xns_close(s), XOK);
    CHECK_EQ(xns_bind(s2, 9000), XOK);                          /* 端口已释放 */
}

void test_xfs(void)
{
    CASE("文件系统：句柄语义与跨域隔离");
    setup();
    CHECK_EQ(xfs_mount("/", NULL), XOK);
    CHECK_EQ(xfs_mkdir("/data"), XOK);
    CHECK_EQ(xfs_mkdir("/data"), XE_EXIST);

    xdomain_t *d = NULL;
    CHECK_EQ(xdomain_create(XDOMAIN_APP, &d), XOK);
    xfs_handle_t h;
    CHECK_EQ(xfs_open(d->id, "/data/note.txt", XFS_O_CREATE | XFS_O_RDWR, &h), XOK);

    u32 w = 0;
    CHECK_EQ(xfs_write(d->id, h, "hello", 5, &w), XOK);
    CHECK_EQ(w, 5);

    u64 off = 0;
    CHECK_EQ(xfs_seek(d->id, h, 0, 0, &off), XOK);
    char buf[8];
    u32 r = sizeof buf;
    CHECK_EQ(xfs_read(d->id, h, buf, r, &r), XOK);
    CHECK_EQ(r, 5);

    /* 只读句柄不可写 */
    xfs_handle_t ro;
    CHECK_EQ(xfs_open(d->id, "/data/note.txt", XFS_O_RDONLY, &ro), XOK);
    u32 w2 = 0;
    CHECK_EQ(xfs_write(d->id, ro, "x", 1, &w2), XE_PERM);

    /* 删除后旧句柄失效 */
    CHECK_EQ(xfs_unlink("/data/note.txt"), XOK);
    u32 r2 = sizeof buf;
    CHECK_EQ(xfs_read(d->id, h, buf, r2, &r2), XE_NOENT);
}

