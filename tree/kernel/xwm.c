/* XWM —— 窗口管理器实现
 *
 * 层序用简单数组：数组下标越大越靠上。聚焦即把它移到最后。
 * 没有半透明、没有阴影 —— 纯色矩形 + 1px 细线边框。
 */
#include <xinux/xwm.h>
#include <xinux/xgfx.h>
#include <xinux/log.h>

/* 视觉令牌（与桌面一致） */
/* 与桌面一致：克莱因蓝底 + 白色文字 */
#define C_SURFACE 0x00227A
#define C_SURFACE2 0x0036BF
#define C_LINE    0x1E4FA8
#define C_INK     0xFFFFFF
#define C_MUTE    0xB9C7E6
#define C_ACCENT  0xFFFFFF

#define TITLE_H 32

static xwm_win_t g_wins[XWM_MAX_WINDOWS];
static u32 g_count;
static u32 g_next_id = 1;

void xwm_init(void)
{
#if defined(XINUX_HOST_TEST)
    /* 主机侧用 libc 的 memset */
    for (usize i = 0; i < sizeof g_wins; i++) ((u8 *)g_wins)[i] = 0;
#else
    for (usize i = 0; i < sizeof g_wins; i++) ((u8 *)g_wins)[i] = 0;
#endif
    g_count = 0;
    g_next_id = 1;
}

u32 xwm_create(u32 x, u32 y, u32 w, u32 h, const char *title)
{
    if (g_count >= XWM_MAX_WINDOWS) return 0;
    xwm_win_t *win = &g_wins[g_count];
    win->id = g_next_id++;
    win->x = x; win->y = y; win->w = w; win->h = h;
    win->visible = 1;
    win->focused = 1;

    /* 标题拷贝 */
    u32 i = 0;
    if (title) {
        for (; title[i] && i < sizeof(win->title) - 1; i++)
            win->title[i] = title[i];
    }
    win->title[i] = 0;

    /* 之前聚焦的窗口取消聚焦 */
    for (u32 k = 0; k < g_count; k++) g_wins[k].focused = 0;

    g_count++;
    return win->id;
}

void xwm_destroy(u32 id)
{
    for (u32 i = 0; i < g_count; i++) {
        if (g_wins[i].id != id) continue;
        for (u32 k = i; k + 1 < g_count; k++) g_wins[k] = g_wins[k + 1];
        g_count--;
        return;
    }
}

xwm_win_t *xwm_get(u32 id)
{
    for (u32 i = 0; i < g_count; i++)
        if (g_wins[i].id == id) return &g_wins[i];
    return 0;
}

/* 把窗口移到数组末尾（最上层） */
void xwm_focus(u32 id)
{
    for (u32 i = 0; i < g_count; i++) {
        if (g_wins[i].id != id) continue;
        xwm_win_t tmp = g_wins[i];
        for (u32 k = i; k + 1 < g_count; k++) g_wins[k] = g_wins[k + 1];
        g_wins[g_count - 1] = tmp;
        for (u32 k = 0; k < g_count; k++)
            g_wins[k].focused = (k == g_count - 1);
        return;
    }
}

void xwm_move(u32 id, u32 x, u32 y)
{
    xwm_win_t *w = xwm_get(id);
    if (w) { w->x = x; w->y = y; }
}

/* 从上往下找命中的窗口 */
u32 xwm_hit(u32 x, u32 y)
{
    for (u32 i = g_count; i > 0; i--) {
        xwm_win_t *w = &g_wins[i - 1];
        if (!w->visible) continue;
        if (x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h)
            return w->id;
    }
    return 0;
}

u32 xwm_hit_title(u32 x, u32 y)
{
    u32 id = xwm_hit(x, y);
    if (!id) return 0;
    xwm_win_t *w = xwm_get(id);
    if (w && y < w->y + TITLE_H) return id;
    return 0;
}

void xwm_draw(void)
{
    for (u32 i = 0; i < g_count; i++) {
        xwm_win_t *w = &g_wins[i];
        if (!w->visible) continue;

        /* 窗口主体 */
        xgfx_fill(w->x, w->y, w->w, w->h, C_SURFACE);

        /* 标题栏 */
        u32 bar = w->focused ? C_SURFACE2 : C_SURFACE;
        xgfx_fill(w->x, w->y, w->w, TITLE_H, bar);

        /* 分隔线 */
        xgfx_fill(w->x, w->y + TITLE_H, w->w, 1, C_LINE);

        /* 焦点窗口底部强调线 */
        if (w->focused)
            xgfx_fill(w->x, w->y + w->h - 1, w->w, 1, C_ACCENT);

        /* 边框 */
        xgfx_fill(w->x, w->y, w->w, 1, C_LINE);
        xgfx_fill(w->x, w->y, 1, w->h, C_LINE);
        xgfx_fill(w->x + w->w - 1, w->y, 1, w->h, C_LINE);

        /* 标题文字（24px 字形，垂直居中：32px 栏高里 y+4） */
        xgfx_text_utf8(w->x + 12, w->y + 4, w->title,
                       w->focused ? C_INK : C_MUTE);

        /* 窗口控制点（右上角，6x6 方块） */
        u32 bx = w->x + w->w - 18;
        xgfx_fill(bx, w->y + 13, 6, 6, C_MUTE);
    }
}
