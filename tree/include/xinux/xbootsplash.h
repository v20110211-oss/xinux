/* XBOOTSPLASH —— 开机动画（冻结接口，见 spec/22）
 *
 * 主视觉是「自检输出日志」：每一行都是内核真实事件，不伪造进度。
 */
#ifndef XINUX_XBOOTSPLASH_H
#define XINUX_XBOOTSPLASH_H
#include <xinux/types.h>
#include <xinux/error.h>

#define XBS_MAX_LINES      32
#define XBS_VISIBLE_LINES  9
#define XBS_MAX_DETAIL     48
#define XBS_SPIN_MS        800
#define XBS_FADE_MS        180

typedef enum {
    XBS_BACKEND_TEXT = 0,
    XBS_BACKEND_FRAME = 1,
    XBS_BACKEND_AUTO = 2,
} xbs_backend_t;

typedef enum {
    XBS_STATUS_RUN = 0,
    XBS_STATUS_OK,
    XBS_STATUS_WARN,
    XBS_STATUS_FAIL,
} xbs_status_t;

xstatus_t xbs_init(xbs_backend_t backend);
xstatus_t xbs_total(u32 count);

xstatus_t xbs_begin(const char *key);
xstatus_t xbs_begin_fmt(const char *key, const char *fmt, ...);
xstatus_t xbs_finish(const char *key, xbs_status_t st, const char *detail);

u32           xbs_progress_pct(void);
u32           xbs_line_count(void);
const char   *xbs_line_text(u32 idx);
xbs_status_t  xbs_line_status(u32 idx);
bool_t        xbs_failed(void);
xstatus_t     xbs_complete(void);
xbs_backend_t xbs_backend(void);

/* 渲染钩子：帧缓冲后端由 XGS 提供；文本后端在 xbs 内部完成 */
typedef void (*xbs_render_fn)(void);
void xbs_set_renderer(xbs_render_fn fn);

#endif

/* 可见行数（帧缓冲滚动语义） */
u32 xbs_visible_lines(void);

/* 把某行文案替换为格式化后的最终文本（用于含占位符的模板） */
xstatus_t xbs_rename(const char *key, const char *fmt, ...);

/* 纯 ASCII 字符画（串口/无块字符支持时用） */
void xbs_logo_ascii(void);

/* 失败的阶段名；无失败返回 NULL */
const char *xbs_failed_stage(void);
