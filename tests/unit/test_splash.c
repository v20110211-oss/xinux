#include "xunit.h"
#include <xinux/xbootsplash.h>
#include <xinux/xl10n.h>
#include <xinux/log.h>

static char g_out[8192];
static unsigned g_len;
static void sink(char c) { if (g_len < sizeof g_out - 1) g_out[g_len++] = c; }

void test_splash_lifecycle(void)
{
    CASE("开机动画：生命周期与进度");
    console_register(sink);
    xlog_init();
    xl10n_init(NULL);

    CHECK_EQ(xbs_init(XBS_BACKEND_TEXT), XOK);
    CHECK_EQ(xbs_backend(), XBS_BACKEND_TEXT);
    CHECK_EQ(xbs_total(3), XOK);

    /* 总项未知/越界都要拒绝 */
    CHECK_EQ(xbs_total(0), XE_RANGE);
    CHECK_EQ(xbs_total(XBS_MAX_LINES + 1), XE_RANGE);

    CHECK_EQ(xbs_begin("boot.hal"), XOK);
    CHECK_EQ(xbs_line_count(), 1);
    CHECK_EQ(xbs_progress_pct(), 0);

    CHECK_EQ(xbs_finish("boot.hal", XBS_STATUS_OK, NULL), XOK);
    CHECK_EQ(xbs_progress_pct(), 33);

    CHECK_EQ(xbs_begin("boot.mem"), XOK);
    CHECK_EQ(xbs_finish("boot.mem", XBS_STATUS_OK, "4096 页可用"), XOK);
    CHECK_EQ(xbs_progress_pct(), 66);

    CHECK_EQ(xbs_begin("boot.lang"), XOK);
    CHECK_EQ(xbs_finish("boot.lang", XBS_STATUS_WARN, "降级"), XOK);
    CHECK_EQ(xbs_progress_pct(), 100);
    CHECK(!xbs_failed());                 /* WARN 不算失败 */
    CHECK_EQ(xbs_complete(), XOK);
}

void test_splash_guards(void)
{
    CASE("开机动画：重复 key / 未 begin 就 finish / 事后改写");
    console_register(sink);
    xlog_init();
    xl10n_init(NULL);
    xbs_init(XBS_BACKEND_TEXT);
    xbs_total(4);

    CHECK_EQ(xbs_begin("a"), XOK);
    CHECK_EQ(xbs_begin("a"), XE_EXIST);        /* 同一 key 不得重复 */
    CHECK_EQ(xbs_line_count(), 1);

    CHECK_EQ(xbs_finish("nonexistent", XBS_STATUS_OK, NULL), XE_NOENT);

    CHECK_EQ(xbs_finish("a", XBS_STATUS_OK, NULL), XOK);
    CHECK_EQ(xbs_finish("a", XBS_STATUS_FAIL, "改口"), XE_STATE);   /* 失败不得被刷成成功 */
    CHECK(!xbs_failed());
}

void test_splash_failure(void)
{
    CASE("开机动画：失败项阻止宣称完成");
    console_register(sink);
    xlog_init();
    xl10n_init(NULL);
    xbs_init(XBS_BACKEND_TEXT);
    xbs_total(2);

    CHECK_EQ(xbs_begin("boot.ledger"), XOK);
    CHECK_EQ(xbs_finish("boot.ledger", XBS_STATUS_FAIL, "账本损坏"), XOK);
    CHECK(xbs_failed());
    CHECK_EQ(xbs_line_status(0), XBS_STATUS_FAIL);

    CHECK_EQ(xbs_begin("boot.caps"), XOK);
    CHECK_EQ(xbs_finish("boot.caps", XBS_STATUS_OK, NULL), XOK);

    /* 有失败项时 complete 必须拒绝，不得宣称"系统已就绪" */
    CHECK_EQ(xbs_complete(), XE_STATE);
    CHECK_EQ(xbs_progress_pct(), 50);
}

void test_splash_text_and_localization(void)
{
    CASE("开机动画：英文文案与行上限");
    console_register(sink);
    xlog_init();
    xl10n_init(NULL);
    xbs_init(XBS_BACKEND_TEXT);

    CHECK_EQ(xbs_begin("boot.mem"), XOK);
    /* 文案应来自 XL10N 中文基准，而不是键名 */
    CHECK(xbs_line_text(0) != NULL);
    /* 开机阶段固定英文文案（spec/23 §5），不是键名 */
    CHECK(xbs_line_text(0)[0] == 'm');
    CHECK_EQ(xbs_finish("boot.mem", XBS_STATUS_OK, "4096 页可用"), XOK);

    /* 覆盖为运行时文案 */
    CHECK_EQ(xbs_begin("boot.selftest"), XOK);
    CHECK_EQ(xbs_rename("boot.selftest", "子系统联合自检"), XOK);
    /* 中文是 UTF-8 多字节：首字节 >= 0xE0 即中文字符起始 */
    CHECK((unsigned char)xbs_line_text(1)[0] >= 0xE0);

    /* 超过行上限 */
    for (int i = 0; i < XBS_MAX_LINES + 5; i++) {
        char k[16];
        xsnprintf(k, sizeof k, "k%d", i);
        xstatus_t rc = xbs_begin(k);
        if (rc == XE_QUOTA) break;
        (void)xbs_finish(k, XBS_STATUS_OK, NULL);
    }
    CHECK(xbs_line_count() <= XBS_MAX_LINES);
    CHECK(xbs_visible_lines() <= XBS_VISIBLE_LINES);
    CHECK(xbs_line_text(xbs_line_count()) == NULL);
}

void test_splash_backend_fallback(void)
{
    CASE("开机动画：后端降级不静默");
    console_register(sink);
    xlog_init();
    xl10n_init(NULL);

    /* 声明帧缓冲但没有渲染器：必须降级为文本，且能正常出内容 */
    xbs_set_renderer(NULL);
    CHECK_EQ(xbs_init(XBS_BACKEND_FRAME), XOK);
    CHECK_EQ(xbs_backend(), XBS_BACKEND_TEXT);
    CHECK_EQ(xbs_begin("boot.hal"), XOK);
    CHECK_EQ(xbs_line_count(), 1);

    CHECK_EQ(xbs_init(XBS_BACKEND_AUTO), XOK);
    CHECK_EQ(xbs_backend(), XBS_BACKEND_TEXT);
}
