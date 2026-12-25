/* XWM —— 窗口管理器
 *
 * 最小但完整的一套：
 *   * 窗口有位置、大小、标题、可见性、层序
 *   * 点击提升到最上层
 *   * 拖动标题栏移动窗口
 *   * 绘制顺序按层序（z-order）从下往上
 *
 * 坐标全部是像素；布局交给调用方，不自动排列。
 */
#ifndef XINUX_XWM_H
#define XINUX_XWM_H

#include <xinux/types.h>

#define XWM_MAX_WINDOWS 8

typedef struct {
    u32 id;
    u32 x, y, w, h;
    char title[32];
    u8  visible;
    u8  focused;
} xwm_win_t;

/* 初始化窗口管理器 */
void xwm_init(void);

/* 创建窗口，返回句柄（>=1），失败返回 0 */
u32  xwm_create(u32 x, u32 y, u32 w, u32 h, const char *title);

/* 销毁窗口 */
void xwm_destroy(u32 id);

/* 取窗口（用于改属性） */
xwm_win_t *xwm_get(u32 id);

/* 把窗口提到最上层并聚焦 */
void xwm_focus(u32 id);

/* 移动窗口 */
void xwm_move(u32 id, u32 x, u32 y);

/* 命中测试：返回该点最上层的窗口 id，没有则 0 */
u32  xwm_hit(u32 x, u32 y);

/* 命中测试：是否点在标题栏上（用于拖动） */
u32  xwm_hit_title(u32 x, u32 y);

/* 绘制所有窗口（含标题栏、边框） */
void xwm_draw(void);

#endif
