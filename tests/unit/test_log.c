#include "xunit.h"
#include <xinux/log.h>
#include <string.h>

static char g_out[4096];
static unsigned g_len;
static void sink(char c) { if (g_len < sizeof g_out - 1) g_out[g_len++] = c; }
static void reset(void) { g_len = 0; g_out[0] = 0; }

void test_log_fmt(void)
{
    char buf[128];
    CASE("日志格式化");

    xsnprintf(buf, sizeof buf, "%d %u %x", -42, 42u, 0xbeefu);
    CHECK(!strcmp(buf, "-42 42 beef"));

    xsnprintf(buf, sizeof buf, "[%s]", "abc");
    CHECK(!strcmp(buf, "[abc]"));

    xsnprintf(buf, sizeof buf, "%05d|%-4s|", 7, "xy");
    CHECK(!strcmp(buf, "00007|xy  |"));

    xsnprintf(buf, sizeof buf, "%llu", 18446744073709551615ULL);
    CHECK(!strcmp(buf, "18446744073709551615"));

    xsnprintf(buf, 8, "0123456789");
    CHECK(strlen(buf) == 7);

    xsnprintf(buf, 1, "abc");
    CHECK(buf[0] == 0);

    xsnprintf(buf, sizeof buf, "100%%");
    CHECK(!strcmp(buf, "100%"));
}

void test_log_ring(void)
{
    CASE("日志环形缓冲与截断");
    console_register(sink);
    xlog_init();

    xlog_printf(XLOG_INFO, "hello %d", 1);
    CHECK_EQ(xlog_count(), 1);
    CHECK(!strcmp(xlog_line(0), "INF hello 1"));

    for (int i = 0; i < 300; i++) xlog_printf(XLOG_DBG, "line%d", i);
    CHECK_EQ(xlog_count(), 256);
    CHECK(!strcmp(xlog_line(255), "DBG line299"));
    CHECK(!strcmp(xlog_line(0), "DBG line44"));
    CHECK(xlog_line(256) == NULL);

    /* 超长行必须被截断且不越界 */
    char big[200];
    memset(big, 'A', sizeof big - 1);
    big[sizeof big - 1] = 0;
    xlog_printf(XLOG_WARN, "%s", big);
    size_t n = strlen(xlog_line(255));
    CHECK(n > 0 && n < 96);

    /* 早期模式前缀 */
    xlog_set_early(1);
    reset();
    xlog_printf(XLOG_INFO, "x");
    CHECK(!strncmp(g_out, "[early] ", 8));
    xlog_set_early(0);
    reset();
    xlog_printf(XLOG_INFO, "x");
    CHECK(!strncmp(g_out, "[xinux] ", 8));
}
