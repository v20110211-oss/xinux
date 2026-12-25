#include <xinux/log.h>
#include <xinux/xconfig.h>

static xconsole_putc_fn g_console = NULL;
static bool_t g_early = true;
static bool_t g_log_ready = false;

static char g_ring[XCFG_LOG_LINES][96];
static usize g_head = 0;   /* 下一个写入槽 */
static usize g_used = 0;   /* 已写条数（上限 XCFG_LOG_LINES） */

void console_register(xconsole_putc_fn fn) { if (fn) g_console = fn; }

void console_putc(char c)
{
    if (g_console) g_console(c);
}

void console_puts(const char *s)
{
    if (!s) return;
    while (*s) console_putc(*s++);
}

/* ---------------- 格式化 ---------------- */

static void out_c(char **p, char *end, char c)
{
    if (*p < end - 1) { **p = c; (*p)++; }
}

static void out_s(char **p, char *end, const char *s, int width, char pad, bool_t left)
{
    usize n = 0;
    if (!s) s = "(null)";
    while (s[n]) n++;
    int padn = (int)n < width ? width - (int)n : 0;
    if (!left) while (padn-- > 0) out_c(p, end, pad);
    for (usize i = 0; i < n; i++) out_c(p, end, s[i]);
    if (left) while (padn-- > 0) out_c(p, end, pad);
}

static void out_num(char **p, char *end, u64 v, int base, bool_t sign_neg,
                    int width, char pad, bool_t left, bool_t upper)
{
    char tmp[24];
    int n = 0;
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if (v == 0) tmp[n++] = '0';
    while (v) { tmp[n++] = digits[v % (u64)base]; v /= (u64)base; }
    if (sign_neg) tmp[n++] = '-';
    int padn = width > n ? width - n : 0;
    if (!left && pad != '0') while (padn-- > 0) out_c(p, end, pad);
    if (!left && pad == '0' && sign_neg) { /* 符号在零填充之前 */ }
    if (!left && pad == '0') while (padn-- > 0) out_c(p, end, '0');
    for (int i = n - 1; i >= 0; i--) out_c(p, end, tmp[i]);
    if (left) while (padn-- > 0) out_c(p, end, ' ');
}

void xvsnprintf(char *buf, usize cap, const char *fmt, __builtin_va_list ap)
{
    if (!buf || cap == 0) return;
    char *p = buf;
    char *end = buf + cap;
    for (const char *f = fmt; *f; f++) {
        if (*f != '%') { out_c(&p, end, *f); continue; }
        f++;
        bool_t left = false, lng = false, llong = false, upper = false, zero = false;
        int width = 0;
        for (;;) {
            if (*f == '-') { left = true; f++; }
            else if (*f == '0') { zero = true; f++; }
            else break;
        }
        while (*f >= '0' && *f <= '9') { width = width * 10 + (*f - '0'); f++; }
        if (*f == 'l') { lng = true; f++; if (*f == 'l') { llong = true; f++; } }
        if (*f == 'z') { lng = true; f++; }
        char pad = zero ? '0' : ' ';
        switch (*f) {
        case 's': out_s(&p, end, __builtin_va_arg(ap, const char *), width, pad, left); break;
        case 'c': out_c(&p, end, (char)__builtin_va_arg(ap, int)); break;
        case 'd': case 'i': {
            long long v = llong ? __builtin_va_arg(ap, long long)
                        : lng   ? (long long)__builtin_va_arg(ap, long)
                                : (long long)__builtin_va_arg(ap, int);
            bool_t neg = v < 0;
            u64 uv = neg ? (u64)(-v) : (u64)v;
            out_num(&p, end, uv, 10, neg, width, pad, left, false);
            break;
        }
        case 'u': {
            u64 v = llong ? __builtin_va_arg(ap, unsigned long long)
                    : lng   ? (u64)__builtin_va_arg(ap, unsigned long)
                            : (u64)__builtin_va_arg(ap, unsigned int);
            out_num(&p, end, v, 10, false, width, pad, left, false);
            break;
        }
        case 'x': case 'X': {
            upper = (*f == 'X');
            u64 v = llong ? __builtin_va_arg(ap, unsigned long long)
                    : lng   ? (u64)__builtin_va_arg(ap, unsigned long)
                            : (u64)__builtin_va_arg(ap, unsigned int);
            out_num(&p, end, v, 16, false, width, pad, left, upper);
            break;
        }
        case 'p': {
            u64 v = (u64)(unsigned long)__builtin_va_arg(ap, void *);
            out_c(&p, end, '0'); out_c(&p, end, 'x');
            out_num(&p, end, v, 16, false, (int)(2 * sizeof(void *)), pad, left, false);
            break;
        }
        case '%': out_c(&p, end, '%'); break;
        case '\0': f--; break;
        default: out_c(&p, end, '%'); out_c(&p, end, *f); break;
        }
    }
    *p = '\0';
}

/* ---------------- 日志 ---------------- */

void xlog_init(void)
{
    g_log_ready = true;
    g_early = true;
    g_head = 0;
    g_used = 0;
}

void xlog_set_early(bool_t early) { g_early = early; }
usize xlog_count(void) { return g_used; }

const char *xlog_line(usize i)
{
    if (i >= g_used) return NULL;
    usize idx;
    if (g_used < XCFG_LOG_LINES) idx = i;
    else idx = (g_head + i) % XCFG_LOG_LINES;
    return g_ring[idx];
}

static const char *lvl_tag(xlog_level_t l)
{
    switch (l) {
    case XLOG_DBG:   return "DBG";
    case XLOG_INFO:  return "INF";
    case XLOG_WARN:  return "WRN";
    case XLOG_ERR:   return "ERR";
    default:         return "FTL";
    }
}

void xlog_vprintf(xlog_level_t lvl, const char *fmt, __builtin_va_list ap)
{
    char body[80];
    xvsnprintf(body, sizeof(body), fmt, ap);

    if (g_log_ready) {
        char *slot = g_ring[g_head];
        char *p = slot;
        char *end = slot + sizeof(g_ring[0]);
        const char *t = lvl_tag(lvl);
        /* 保持与 xvsnprintf 一致的截断语义 */
        for (const char *c = t; *c && p < end - 1; c++) *p++ = *c;
        if (p < end - 1) *p++ = ' ';
        for (const char *s = body; *s && p < end - 1; s++) *p++ = *s;
        *p = '\0';
        g_head = (g_head + 1) % XCFG_LOG_LINES;
        if (g_used < XCFG_LOG_LINES) g_used++;
    }

    console_puts(g_early ? "[early] " : "[xinux] ");
    console_puts(lvl_tag(lvl));
    console_puts(": ");
    console_puts(body);
    console_puts("\r\n");
}

void xlog_printf(xlog_level_t lvl, const char *fmt, ...)
{
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    xlog_vprintf(lvl, fmt, ap);
    __builtin_va_end(ap);
}

void xsnprintf(char *buf, usize cap, const char *fmt, ...)
{
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    xvsnprintf(buf, cap, fmt, ap);
    __builtin_va_end(ap);
}
