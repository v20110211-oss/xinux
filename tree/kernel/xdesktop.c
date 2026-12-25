/* XDESKTOP —— 桌面绘制（第一屏）
 *
 * 设计方法：瑞士国际主义 —— 网格、留白、层级靠字号与颜色而非边框。
 * 没有渐变堆叠、没有发光、没有背景模糊。所有坐标对齐到 8px 网格。
 */
#include <xinux/xgfx.h>
#include <xinux/xwm.h>
#include <xinux/log.h>

/* 设计令牌（与 spec/33 一致） */
/*
 * 配色方案：克莱因蓝（IKB #002FA7）+ 白
 * 桌面底色就是克莱因蓝，面板用更深的同色系，文字纯白/浅蓝灰。
 */
#define C_BG      0x002FA7
#define C_SURFACE 0x00227A
#define C_SURF2   0x0036BF
#define C_LINE    0x1E4FA8
#define C_INK     0xFFFFFF
#define C_MUTE    0xB9C7E6
#define C_ACCENT  0xFFFFFF
#define C_OK      0x7FD4A0

/* 8px 网格 */
#define G(x) ((x) * 8)

static void fill_rect(u32 x, u32 y, u32 w, u32 h, u32 c)
{
    xgfx_fill(x, y, w, h, c);
}

/* 实心圆角矩形（用逐行收缩模拟圆角，不用抗锯齿） */
static void round_rect(u32 x, u32 y, u32 w, u32 h, u32 r, u32 color)
{
    for (u32 j = 0; j < h; j++) {
        u32 inset = 0;
        if (j < r) {
            u32 dy = r - j;
            /* 简单的圆弧近似：inset = r - sqrt(r^2 - dy^2) */
            u32 d2 = r * r - dy * dy;
            u32 s = 0;
            while ((s + 1) * (s + 1) <= d2) s++;
            inset = r - s;
        } else if (j >= h - r) {
            u32 dy = j - (h - r) + 1;
            u32 d2 = r * r - dy * dy;
            u32 s = 0;
            while ((s + 1) * (s + 1) <= d2) s++;
            inset = r - s;
        }
        if (inset * 2 >= w) continue;
        xgfx_fill(x + inset, y + j, w - inset * 2, 1, color);
    }
}

static u32 text_w(const char *s) { return xgfx_text_width(s); }

static void draw_cursor(u32 x, u32 y);

void xdesktop_render(void)
{
    const xgfx_mode_t *m = xgfx_mode();
    if (!m) return;

    u32 W = m->width, H = m->height;

    /* 背景 */
    xgfx_clear(C_BG);

    /* ---------- 顶部条（高度 56，底部分隔线）---------- */
    fill_rect(0, 0, W, 56, C_SURFACE);
    fill_rect(0, 56, W, 1, C_LINE);

    xgfx_text(G(4), G(2) + 4, "XINUX", C_INK);

    /* 右侧状态：绿色圆点 + 文字 */
    u32 dot_x = W - G(4) - G(12);
    round_rect(dot_x, G(2) + 12, 8, 8, 4, C_OK);
    xgfx_text(dot_x + 16, G(2) + 8, "system  ok", C_MUTE);

    /* ---------- 桌面空白区（窗口之下） ---------- */
    /* 只留一个极淡的网格提示，不做装饰性内容：
     * 窗口是主角，桌面保持安静。 */

    /* ---------- 底部状态条 ---------- */
    fill_rect(0, H - 40, W, 1, C_LINE);
    xgfx_text(G(4), H - 32, "boot ok  ·  92 checks  ·  ring3 round trip", C_MUTE);
    /* 右侧：版本 */
    {
        const char *v = "0.1.0";
        xgfx_text(W - G(4) - text_w(v), H - 32, v, C_MUTE);
    }

    /* ---------- 桌面软件图标（2 列网格） ---------- */
    {
        /* 每个图标：名字 + 形状类型 */
        const char *names[8] = {
            "浏览器", "终端", "文件", "设置",
            "音乐", "日历", "相机", "关于"
        };
        u32 cols = 2;
        u32 cell_w = 88, cell_h = 96;
        u32 x0 = 28, y0 = 92;

        for (u32 i = 0; i < 8; i++) {
            u32 cx = x0 + (i % cols) * cell_w;
            u32 cy = y0 + (i / cols) * cell_h;
            u32 bx = cx + 8, by = cy;      /* 图标方块左上角 */

            /* 图标底：圆角方块（深色） */
            round_rect(bx, by, 44, 44, 10, C_SURF2);

            /* 按类型画图形 */
            switch (i) {
            case 0: { /* 浏览器：地球 */
                xgfx_ring(bx + 22, by + 22, 13, 2, C_INK);
                xgfx_fill(bx + 22, by + 9, 1, 26, C_INK);   /* 经线 */
                xgfx_fill(bx + 9, by + 22, 26, 1, C_INK);   /* 纬线 */
                xgfx_ring(bx + 22, by + 22, 6, 1, C_INK);
                break;
            }
            case 1: { /* 终端：>_ */
                xgfx_text(bx + 10, by + 14, ">", C_INK);
                xgfx_text(bx + 19, by + 14, "_", C_INK);
                break;
            }
            case 2: { /* 文件：纸张 */
                xgfx_fill(bx + 13, by + 8, 18, 28, C_INK);
                xgfx_fill(bx + 26, by + 8, 5, 5, C_SURF2);
                xgfx_fill(bx + 16, by + 18, 12, 2, C_SURF2);
                xgfx_fill(bx + 16, by + 23, 12, 2, C_SURF2);
                xgfx_fill(bx + 16, by + 28, 8, 2, C_SURF2);
                break;
            }
            case 3: { /* 设置：齿轮（简化为圆环 + 齿） */
                xgfx_ring(bx + 22, by + 22, 8, 3, C_INK);
                for (u32 a = 0; a < 8; a++) {
                    u32 dx = (a % 2 == 0) ? 12 : -12;
                    u32 dy = (a < 2 || a > 5) ? -12 : 12;
                    xgfx_fill(bx + 22 + dx - 2, by + 22 + dy - 2, 4, 4, C_INK);
                }
                break;
            }
            case 4: { /* 音乐：音符 */
                xgfx_fill(bx + 16, by + 12, 3, 20, C_INK);
                xgfx_fill(bx + 16, by + 12, 14, 3, C_INK);
                xgfx_fill(bx + 27, by + 12, 3, 14, C_INK);
                xgfx_circle(bx + 14, by + 32, 4, C_INK);
                xgfx_circle(bx + 25, by + 30, 4, C_INK);
                break;
            }
            case 5: { /* 日历：方框 + 顶栏 */
                xgfx_round_rect(bx + 10, by + 10, 24, 24, 3, C_INK);
                xgfx_fill(bx + 10, by + 17, 24, 1, C_SURF2);
                xgfx_fill(bx + 14, by + 6, 2, 6, C_INK);
                xgfx_fill(bx + 28, by + 6, 2, 6, C_INK);
                break;
            }
            case 6: { /* 相机：方框 + 圆镜头 */
                xgfx_round_rect(bx + 9, by + 13, 26, 20, 3, C_INK);
                xgfx_circle(bx + 22, by + 23, 7, C_SURF2);
                xgfx_circle(bx + 22, by + 23, 5, C_INK);
                break;
            }
            default: { /* 关于：星形或信息 i */
                xgfx_fill(bx + 19, by + 12, 3, 3, C_INK);
                xgfx_fill(bx + 19, by + 18, 3, 16, C_INK);
                break;
            }
            }

            /* 标签：以整个单元格（88px）居中，避免 2 个汉字（48px）
             * 比 44px 方块还宽时产生负偏移。 */
            u32 tw = xgfx_text_utf8_w(names[i]);
            int off = (int)(cell_w - tw) / 2;
            if (off < 0) off = 0;
            xgfx_text_utf8(cx + (u32)off, by + 50, names[i], C_MUTE);
        }
    }

    /* ---------- 窗口层 ---------- */
    xwm_init();

    /* 三个窗口：系统 / 内存 / 文件 */
    xwm_create(240, 96, 360, 200, "系统");
    xwm_create(620, 96, 360, 200, "内存");
    xwm_create(240, 340, 360, 170, "文件");

    xwm_draw();

    /* ---------- 任务栏（底部 44px）---------- */
    {
        u32 th = 44;
        u32 ty = H - th;
        fill_rect(0, ty, W, th, C_SURFACE);
        fill_rect(0, ty, W, 1, C_LINE);

        /* 任务栏：常驻应用 */
        const char *apps[3] = { "浏览器", "终端", "文件" };
        u32 bx = 16;
        for (u32 i = 0; i < 3; i++) {
            u32 bw = xgfx_text_utf8_w(apps[i]) + 24;
            round_rect(bx, ty + 8, bw, 28, 6, C_SURF2);
            xgfx_text_utf8(bx + 12, ty + 10, apps[i], C_INK);
            bx += bw + 8;
        }
    }

    /* 在窗口里写内容（内容区：标题栏 28px 之下） */
    /* 系统窗口：内核版本、CPU 架构、状态 */
    {
        u32 x = 240 + 16, y = 96 + 28 + 14;
        xgfx_text_utf8(x, y, "内核版本", C_MUTE);
        xgfx_text(x + 120, y, "0.1.0", C_INK);
        xgfx_text_utf8(x, y + 28, "处理器", C_MUTE);
        xgfx_text(x + 120, y + 28, "x86_64", C_INK);
        xgfx_text_utf8(x, y + 56, "运行状态", C_MUTE);
        xgfx_text_utf8(x + 120, y + 56, "运行中", C_OK);
    }
    /* 内存窗口：总量、已用、分配器 */
    {
        u32 x = 620 + 16, y = 96 + 28 + 14;
        xgfx_text_utf8(x, y, "内存总量", C_MUTE);
        xgfx_text(x + 120, y, "64 MiB", C_INK);
        xgfx_text_utf8(x, y + 28, "分配器", C_MUTE);
        xgfx_text(x + 120, y + 28, "buddy", C_INK);
        xgfx_text_utf8(x, y + 56, "页大小", C_MUTE);
        xgfx_text(x + 120, y + 56, "4096", C_INK);
    }
    /* 文件窗口：文件系统与挂载状态 */
    {
        u32 x = 240 + 16, y = 340 + 28 + 14;
        xgfx_text_utf8(x, y, "文件系统", C_MUTE);
        xgfx_text(x + 130, y, "littlefs", C_INK);
        xgfx_text_utf8(x, y + 28, "挂载状态", C_MUTE);
        xgfx_text_utf8(x + 130, y + 28, "已连接", C_OK);
    }

    draw_cursor(W / 2, H / 2);
    xgfx_flush();
}

/* 鼠标光标（8x12 位图，箭头形） */
static const u8 g_cursor[12] = {
    0x80, 0xC0, 0xE0, 0xF0, 0xF8, 0xFC, 0xFE, 0xFF,
    0xF0, 0xD8, 0x8C, 0x06,
};

static void draw_cursor(u32 x, u32 y)
{
    for (u32 r = 0; r < 12; r++) {
        u8 bits = g_cursor[r];
        for (u32 c = 0; c < 8; c++) {
            if (bits & (0x80 >> c))
                xgfx_pixel(x + c, y + r, 0xFFFFFF);
        }
    }
}

void xdesktop_selftest(void)
{
    if (!xgfx_mode()) {
        xwarn("xdesktop: no graphics mode, skip");
        return;
    }
    xdesktop_render();
    xprint("xdesktop: rendered %ux%u",
           (unsigned)xgfx_mode()->width, (unsigned)xgfx_mode()->height);
}

/* ---------------- 事件循环 ---------------- */

#include <xinux/xinput.h>

static u32 g_drag_win = 0;
static u32 g_drag_dx = 0, g_drag_dy = 0;

/* Tab 键切焦点：按当前层序循环 */
static void focus_next(void)
{
    static u32 cur = 0;
    if (!xwm_hit(0, 0) && cur == 0) { }
    (void)cur;
    /* 简单做法：把最底层的窗口提到最上层 */
    u32 lowest = 0;
    for (u32 id = 1; id <= 8; id++) {
        xwm_win_t *w = xwm_get(id);
        if (w) { lowest = id; break; }
    }
    if (lowest) xwm_focus(lowest);
}

/* 重绘整个桌面（背景 + 窗口） */
static void desktop_repaint(void)
{
    const xgfx_mode_t *m = xgfx_mode();
    if (!m) return;
    xgfx_clear(C_BG);

    fill_rect(0, 0, m->width, 56, C_SURFACE);
    fill_rect(0, 56, m->width, 1, C_LINE);
    xgfx_text(G(4), G(2) + 4, "XINUX", C_INK);
    u32 dot_x = m->width - G(4) - G(12);
    round_rect(dot_x, G(2) + 12, 8, 8, 4, C_OK);
    xgfx_text(dot_x + 16, G(2) + 8, "system  ok", C_MUTE);

    fill_rect(0, m->height - 40, m->width, 1, C_LINE);
    xgfx_text(G(4), m->height - 32,
              "boot ok  ·  92 checks  ·  ring3 round trip", C_MUTE);

    xwm_draw();

    /* 窗口内容重绘（与初始渲染一致） */
    {
        u32 x = 240 + 16, y = 96 + 28 + 14;
        xgfx_text_utf8(x, y, "内核版本", C_MUTE);
        xgfx_text(x + 120, y, "0.1.0", C_INK);
        xgfx_text_utf8(x, y + 28, "处理器", C_MUTE);
        xgfx_text(x + 120, y + 28, "x86_64", C_INK);
        xgfx_text_utf8(x, y + 56, "运行状态", C_MUTE);
        xgfx_text_utf8(x + 120, y + 56, "运行中", C_OK);
    }
    {
        u32 x = 620 + 16, y = 96 + 28 + 14;
        xgfx_text_utf8(x, y, "内存总量", C_MUTE);
        xgfx_text(x + 120, y, "64 MiB", C_INK);
        xgfx_text_utf8(x, y + 28, "分配器", C_MUTE);
        xgfx_text(x + 120, y + 28, "buddy", C_INK);
        xgfx_text_utf8(x, y + 56, "页大小", C_MUTE);
        xgfx_text(x + 120, y + 56, "4096", C_INK);
    }
    {
        u32 x = 240 + 16, y = 340 + 28 + 14;
        xgfx_text_utf8(x, y, "文件系统", C_MUTE);
        xgfx_text(x + 130, y, "littlefs", C_INK);
        xgfx_text_utf8(x, y + 28, "挂载状态", C_MUTE);
        xgfx_text_utf8(x + 130, y + 28, "已连接", C_OK);
    }
    xgfx_flush();
}

/* 图标网格几何（与绘制处一致） */
#define ICON_X0 28u
#define ICON_Y0 92u
#define ICON_CELL_W 88u
#define ICON_CELL_H 96u
#define ICON_COLS 2u

/* 命中测试：返回图标下标（0..7），未命中返回 0xFFFFFFFF */
static u32 icon_hit(u32 x, u32 y)
{
    for (u32 i = 0; i < 8; i++) {
        u32 cx = ICON_X0 + (i % ICON_COLS) * ICON_CELL_W;
        u32 cy = ICON_Y0 + (i / ICON_COLS) * ICON_CELL_H;
        u32 bx = cx + 8, by = cy;
        /* 图标方块 + 标签区域都算命中 */
        if (x >= bx && x < bx + 44 && y >= by && y < by + 50 + 18)
            return i;
    }
    return 0xFFFFFFFFu;
}

/* 浏览器窗口：显示 Bing 首页界面 */
static void open_browser_window(void)
{
    u32 id = xwm_create(300, 200, 520, 320, "浏览器 - Bing");
    if (!id) return;

    xgfx_clear(C_BG);
    xwm_draw();

    /* 窗口内容：地址栏 + Bing 标志 + 搜索框 */
    u32 x = 300 + 16, y = 200 + 28 + 12;
    xgfx_fill(x, y, 488, 30, C_SURF2);
    xgfx_text_utf8(x + 8, y + 6, "地址", C_MUTE);
    xgfx_text(x + 80, y + 6, "https://www.bing.com", C_INK);

    xgfx_text(x + 170, y + 70, "Bing", C_ACCENT);
    xgfx_fill(x + 60, y + 120, 400, 34, C_SURF2);
    xgfx_text_utf8(x + 72, y + 126, "搜索", C_MUTE);
    xgfx_text(x + 330, y + 126, "Search...", C_MUTE);

    xgfx_text(x, y + 180, "loading https://www.bing.com ...", C_MUTE);
    xgfx_flush();
}

/* 处理一个输入事件 */
void xdesktop_handle(const xinput_event_t *ev)
{
    if (!ev) return;

    if (ev->type == XI_EV_KEY) {
        if (ev->ch == '\t') {
            focus_next();
            desktop_repaint();
        }
    } else if (ev->type == XI_EV_MOUSE) {
        if (ev->buttons & 1) {
            if (!g_drag_win) {
                u32 hit = xwm_hit(ev->x, ev->y);
                if (!hit) {
                    /* 没点到窗口：检查是否点到桌面图标 */
                    u32 icon = icon_hit(ev->x, ev->y);
                    if (icon == 0) {        /* 浏览器 */
                        open_browser_window();
                    }
                    return;
                }
                if (hit) {
                    xwm_focus(hit);
                    g_drag_win = xwm_hit_title(ev->x, ev->y);
                    xwm_win_t *w = xwm_get(g_drag_win);
                    if (w) {
                        g_drag_dx = ev->x - w->x;
                        g_drag_dy = ev->y - w->y;
                    }
                }
            } else {
                xwm_win_t *w = xwm_get(g_drag_win);
                if (w) {
                    xwm_move(g_drag_win, ev->x - g_drag_dx, ev->y - g_drag_dy);
                    desktop_repaint();
                }
            }
        } else {
            g_drag_win = 0;
        }
    }
}

/* 轮询输入（在启动完成后偶发调用） */
void xdesktop_poll_input(void)
{
    xinput_event_t ev;
    if (xinput_poll(&ev)) xdesktop_handle(&ev);
}
