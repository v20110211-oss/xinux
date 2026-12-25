/* Xinux 内核日志 —— 环形缓冲 + 控制台输出。
 * 契约：G0 起所有子系统只通过 xlog_* 输出，禁止直接写串口。 */
#ifndef XINUX_LOG_H
#define XINUX_LOG_H

#include <xinux/types.h>

typedef enum {
    XLOG_DBG = 0,
    XLOG_INFO,
    XLOG_WARN,
    XLOG_ERR,
    XLOG_FATAL,
} xlog_level_t;

/* 控制台后端：每架构注册一个（串口/调试口）。可多次调用以接入多个后端。 */
typedef void (*xconsole_putc_fn)(char c);
void console_register(xconsole_putc_fn fn);
void console_putc(char c);
void console_puts(const char *s);

void xlog_init(void);
void xlog_vprintf(xlog_level_t lvl, const char *fmt, __builtin_va_list ap);
void xlog_printf(xlog_level_t lvl, const char *fmt, ...);
/* 最小 printf：%s %c %d %u %x %p %lu %ld %% 与 0 填充宽度 */
void xvsnprintf(char *buf, usize cap, const char *fmt, __builtin_va_list ap);
void xsnprintf(char *buf, usize cap, const char *fmt, ...);

#define xprint(...)      xlog_printf(XLOG_INFO, __VA_ARGS__)
#define xwarn(...)       xlog_printf(XLOG_WARN, __VA_ARGS__)
#define xerr(...)        xlog_printf(XLOG_ERR, __VA_ARGS__)
#define xpanic(...)      do { xlog_printf(XLOG_FATAL, __VA_ARGS__); xpanic_halt(); } while (0)

__noreturn void xpanic_halt(void);
/* 捕获级丢弃：启动早期 AB-SSL 未接管前的记录在控制台上标记 [early] */
void xlog_set_early(bool_t early);

/* 只读访问日志环形缓冲（诊断 / XTest 使用） */
usize xlog_count(void);
const char *xlog_line(usize i);

#endif
