/* XSPLASH —— 图形化启动器
 *
 * 形态：背景图 + 居中的启动菜单。
 * 视觉参考：grub2-themes 的深色方案（窄菜单、白色选中项、高对比）。
 * 不用渐变、不用辉光——只有一张图、几行字、一个高亮条。
 */
#include <xinux/xgfx.h>
#include <xinux/log.h>

extern const u16 g_splash_w;
extern const u16 g_splash_h;
extern const u8 g_splash_rgb[];

/* 菜单项 */
typedef struct {
    const char *label;
    const char *sub;
} xsplash_item_t;

static const xsplash_item_t g_items[] = {
    { "Xinux 0.1",         "x86_64 - standard" },
    { "Xinux 0.1",         "verbose log" },
    { "Xinux 0.1",         "safe mode (no graphics)" },
    { "Xinux 0.1",         "English" },
};

static u32 g_selected;

/* 背景图放大绘制：最近邻采样（整数放大，不做插值） */
static void draw_background(u32 W, u32 H)
{
    for (u32 y = 0; y < H; y++) {
        u32 sy = (u32)((u64)y * g_splash_h / H);
        if (sy >= g_splash_h) sy = g_splash_h - 1;
        for (u32 x = 0; x < W; x++) {
            u32 sx = (u32)((u64)x * g_splash_w / W);
            if (sx >= g_splash_w) sx = g_splash_w - 1;
            const u8 *p = &g_splash_rgb[(sy * g_splash_w + sx) * 3];
            u32 rgb = ((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2];
            xgfx_pixel(x, y, rgb);
        }
    }
}

/* 画启动器：背景 + 标题 + 菜单 */
void xsplash_render(void)
{
    const xgfx_mode_t *m = xgfx_mode();
    if (!m) return;
    u32 W = m->width, H = m->height;

    draw_background(W, H);

    /*
     * 壁纸是克莱因蓝（#002FA7）铺底 + 右侧白色斜切。
     * 文字在蓝色区域上：纯白，不再加暗色遮罩（蓝底本身够深）。
     */

    /* 标题 */
    u32 tx = 96, ty = 120;
    xgfx_text(tx, ty, "XINUX", 0xFFFFFF);
    xgfx_text(tx, ty + 28, "0.1  -  x86_64", 0x9BB2D9);

    /* 菜单：从 ty+100 开始，每行 40px */
    u32 my = ty + 110;
    for (u32 i = 0; i < 4; i++) {
        int sel = (i == g_selected);
        u32 y = my + i * 44;

        if (sel) {
            /* 选中：白色竖条 + 亮文本（蓝底上对比最强） */
            xgfx_fill(tx - 16, y + 2, 3, 26, 0xFFFFFF);
        }
        xgfx_text(tx, y, g_items[i].label, sel ? 0xFFFFFF : 0x8FA3C4);
        xgfx_text(tx, y + 16, g_items[i].sub, sel ? 0xffffff : 0x6F84A8);
    }

    /* 底部提示 */
    xgfx_text(tx, H - 48, "Enter to boot    Up/Down to select",
              0x6F84A8);

    xgfx_flush();
}

void xsplash_selftest(void)
{
    if (!xgfx_mode()) {
        xwarn("xsplash: no graphics mode");
        return;
    }
    xsplash_render();
    xprint("xsplash: rendered");
}
