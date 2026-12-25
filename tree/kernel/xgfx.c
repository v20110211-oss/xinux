/* XGFX —— 帧缓冲图形层（QEMU std VGA + Bochs VBE）
 *
 * 为什么走 Bochs VBE：
 *   内核已处于长模式，回实模式调 BIOS int 10h 代价很大；
 *   QEMU 的 std VGA 提供 Bochs VBE 扩展，**纯端口 I/O** 即可设置
 *   分辨率/色深，并给出线性帧缓冲。
 *
 *   端口：0x1CE = 索引，0x1CF = 数据
 *   寄存器：0=ID(0xB0C0) 1=XRES 2=YRES 3=BPP 4=ENABLE 6=VIRT_W 7=VIRT_H
 */
#include <xinux/xgfx.h>
#include <xinux/log.h>

#if !defined(XINUX_HOST_TEST)
#include <xinux/arch_x86_common.h>
#endif

#if defined(XINUX_HOST_TEST)
/* 主机侧：无 VBE 硬件，初始化直接失败（测试不依赖图形） */
static xgfx_mode_t g_mode;
int xgfx_init(u32 w, u32 h) { (void)w; (void)h; return -1; }
#else
#define VBE_INDEX 0x1CE
#define VBE_DATA  0x1CF

static void vbe_write(u16 idx, u16 val)
{
    outw(VBE_INDEX, idx);
    outw(VBE_DATA, val);
}

static u16 vbe_read(u16 idx)
{
    outw(VBE_INDEX, idx);
    return inw(VBE_DATA);
}

static xgfx_mode_t g_mode;

static u32 pci_read32(u8 bus, u8 slot, u8 func, u8 off)
{
    u32 addr = (1u << 31) | ((u32)bus << 16) | ((u32)slot << 11) |
               ((u32)func << 8) | (off & 0xFC);
    outl(0xCF8, addr);
    return inl(0xCFC);
}

static u32 pci_find_vga_bar0(void)
{
    for (u8 slot = 0; slot < 32; slot++) {
        u32 id = pci_read32(0, slot, 0, 0);
        if (id == 0xFFFFFFFF) continue;
        u32 cls = pci_read32(0, slot, 0, 0x08);
        if (((cls >> 24) & 0xFF) != 0x03) continue;
        u32 bar0 = pci_read32(0, slot, 0, 0x10);
        return bar0 & ~0xFu;
    }
    return 0;
}

int xgfx_init(u32 want_w, u32 want_h)
{
    u16 id = vbe_read(0) & 0xFFF0;
    if (id != 0xB0C0) {
        xwarn("xgfx: bochs VBE not found (id=%x)", (unsigned)vbe_read(0));
        return -1;
    }

    vbe_write(4, 0);
    vbe_write(1, (u16)want_w);
    vbe_write(2, (u16)want_h);
    vbe_write(3, 32);
    vbe_write(6, (u16)want_w);
    vbe_write(7, (u16)want_h);
    vbe_write(4, 0x41);

    u32 bar0 = pci_find_vga_bar0();
    if (!bar0) { xwarn("xgfx: VGA BAR0 not found"); return -2; }

    g_mode.width  = want_w;
    g_mode.height = want_h;
    g_mode.bpp    = 32;
    g_mode.pitch  = want_w * 4;
    g_mode.base   = (u64)bar0;
    xprint("xgfx: %ux%u %ubpp fb=%llx", (unsigned)want_w, (unsigned)want_h,
           32u, (unsigned long long)bar0);
    return 0;
}
#endif

const xgfx_mode_t *xgfx_mode(void)
{
    return g_mode.width ? &g_mode : NULL;
}

void xgfx_clear(u32 rgb)
{
    if (!g_mode.width) return;
    volatile u32 *fb = (volatile u32 *)(unsigned long)g_mode.base;
    u32 n = g_mode.width * g_mode.height;
    for (u32 i = 0; i < n; i++) fb[i] = rgb;
}

void xgfx_pixel(u32 x, u32 y, u32 rgb)
{
    if (!g_mode.width || x >= g_mode.width || y >= g_mode.height) return;
    volatile u32 *fb = (volatile u32 *)(unsigned long)g_mode.base;
    fb[y * g_mode.width + x] = rgb;
}

void xgfx_fill(u32 x, u32 y, u32 w, u32 h, u32 rgb)
{
    if (!g_mode.width) return;
    if (x >= g_mode.width || y >= g_mode.height) return;
    if (x + w > g_mode.width) w = g_mode.width - x;
    if (y + h > g_mode.height) h = g_mode.height - y;
    for (u32 j = 0; j < h; j++)
        for (u32 i = 0; i < w; i++)
            xgfx_pixel(x + i, y + j, rgb);
}

void xgfx_line(u32 x0, u32 y0, u32 x1, u32 y1, u32 rgb)
{
    int dx = (int)x1 - (int)x0, dy = (int)y1 - (int)y0;
    int sx = dx >= 0 ? 1 : -1, sy = dy >= 0 ? 1 : -1;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    int err = (dx > dy ? dx : -dy) / 2;
    for (;;) {
        xgfx_pixel((u32)x0, (u32)y0, rgb);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err;
        if (e2 > -dx) { err -= dy; x0 = (u32)((int)x0 + sx); }
        if (e2 <  dy) { err += dx; y0 = (u32)((int)y0 + sy); }
    }
}

void xgfx_flush(void)
{
    /* 线性帧缓冲：硬件直接扫描，无需显式 flush */
}

/* ---------------- 文字 ---------------- */

void xgfx_char(u32 x, u32 y, char c, u32 rgb)
{
    if (c < 32 || c > 126) return;
    const u16 *bits = g_font_bits[c - 32];
    for (u32 row = 0; row < g_font_h; row++) {
        u16 b = bits[row];
        for (u32 col = 0; col < g_font_w; col++) {
            if (b & (1u << (g_font_w - 1 - col)))
                xgfx_pixel(x + col, y + row, rgb);
        }
    }
}

u32 xgfx_text(u32 x, u32 y, const char *s, u32 rgb)
{
    while (s && *s) {
        xgfx_char(x, y, *s, rgb);
        x += g_font_w;
        s++;
    }
    return x;
}

u32 xgfx_text_max(u32 x, u32 y, const char *s, u32 rgb, u32 max_w)
{
    u32 start = x;
    while (s && *s && (x - start + g_font_w) <= max_w) {
        xgfx_char(x, y, *s, rgb);
        x += g_font_w;
        s++;
    }
    return x;
}

u32 xgfx_text_width(const char *s)
{
    u32 n = 0;
    while (s && *s) { n++; s++; }
    return n * g_font_w;
}

/* ---------------- UTF-8 文本（含中文） ---------------- */

/* 查中文字形表，返回下标或 -1 */
static int cjk_find(u32 cp)
{
    for (u32 i = 0; i < g_font_cjk_count; i++)
        if (g_font_cjk_cp[i] == cp) return (int)i;
    return -1;
}

static void cjk_glyph(u32 x, u32 y, int idx, u32 rgb)
{
    if (idx < 0) return;
    const u32 *rows = g_font_cjk_bits[idx];
    for (u32 r = 0; r < g_font_cjk_h; r++) {
        u32 bits = rows[r];
        for (u32 c = 0; c < g_font_cjk_w; c++) {
            if (bits & (1u << (g_font_cjk_w - 1 - c)))
                xgfx_pixel(x + c, y + r, rgb);
        }
    }
}

/*
 * 解码一个 UTF-8 码点，返回消耗的字节数（0 表示无效）
 */
static int utf8_next(const unsigned char *s, u32 *cp)
{
    unsigned char c = s[0];
    if (c < 0x80) { *cp = c; return 1; }
    if ((c & 0xE0) == 0xC0 && s[1]) {
        *cp = ((u32)(c & 0x1F) << 6) | (s[1] & 0x3F);
        return 2;
    }
    if ((c & 0xF0) == 0xE0 && s[1] && s[2]) {
        *cp = ((u32)(c & 0x0F) << 12) | ((u32)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        return 3;
    }
    if ((c & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) {
        *cp = ((u32)(c & 0x07) << 18) | ((u32)(s[1] & 0x3F) << 12) |
              ((u32)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        return 4;
    }
    *cp = 0xFFFD;
    return 1;
}

u32 xgfx_text_utf8(u32 x, u32 y, const char *str, u32 rgb)
{
    const unsigned char *p = (const unsigned char *)str;
    while (p && *p) {
        if (*p < 0x80) {
            xgfx_char(x, y, (char)*p, rgb);
            x += g_font_w;
            p++;
        } else {
            u32 cp;
            int n = utf8_next(p, &cp);
            if (n <= 0) break;
            int idx = cjk_find(cp);
            if (idx >= 0) {
                cjk_glyph(x, y, idx, rgb);
                x += g_font_cjk_w;
            } else {
                /* 未收录的字：画一个空心方框占位，避免错位 */
                xgfx_fill(x + 1, y + 1, g_font_cjk_w - 2, 1, rgb);
                xgfx_fill(x + 1, y + g_font_cjk_h - 2, g_font_cjk_w - 2, 1, rgb);
                xgfx_fill(x + 1, y + 1, 1, g_font_cjk_h - 2, rgb);
                xgfx_fill(x + g_font_cjk_w - 2, y + 1, 1, g_font_cjk_h - 2, rgb);
                x += g_font_cjk_w;
            }
            p += n;
        }
    }
    return x;
}

u32 xgfx_text_utf8_w(const char *str)
{
    const unsigned char *p = (const unsigned char *)str;
    u32 w = 0;
    while (p && *p) {
        if (*p < 0x80) { w += g_font_w; p++; }
        else {
            u32 cp;
            int n = utf8_next(p, &cp);
            if (n <= 0) break;
            w += g_font_cjk_w;
            p += n;
        }
    }
    return w;
}

/* ---------------- 高级绘制原语 ---------------- */

/* 裁剪区（默认全屏） */
static u32 g_clip_x, g_clip_y, g_clip_w, g_clip_h;
static int g_clip_on;

void xgfx_set_clip(u32 x, u32 y, u32 w, u32 h)
{
    const xgfx_mode_t *m = xgfx_mode();
    if (!m) return;
    g_clip_on = 1;
    g_clip_x = x; g_clip_y = y; g_clip_w = w; g_clip_h = h;
}

void xgfx_clear_clip(void) { g_clip_on = 0; }

/* 像素写入（带裁剪检查）—— 所有填充函数都走它 */
static int in_clip(u32 x, u32 y)
{
    if (!g_clip_on) return 1;
    return x >= g_clip_x && x < g_clip_x + g_clip_w &&
           y >= g_clip_y && y < g_clip_y + g_clip_h;
}

static u32 corner_inset(u32 r, u32 dy)
{
    u32 d2 = r * r - dy * dy;
    u32 s = 0;
    while ((s + 1) * (s + 1) <= d2) s++;
    return r - s;
}

void xgfx_round_rect(u32 x, u32 y, u32 w, u32 h, u32 r, u32 rgb)
{
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;

    for (u32 j = 0; j < h; j++) {
        u32 inset = 0;
        if (j < r) inset = corner_inset(r, r - j);
        else if (j >= h - r) inset = corner_inset(r, j - (h - r) + 1);
        if (inset * 2 >= w) continue;

        u32 run = w - inset * 2;
        u32 sy = y + j;
        for (u32 i = 0; i < run; i++)
            if (in_clip(x + inset + i, sy))
                xgfx_pixel(x + inset + i, sy, rgb);
    }
}

void xgfx_round_rect_stroke(u32 x, u32 y, u32 w, u32 h, u32 r, u32 rgb)
{
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;

    for (u32 j = 0; j < h; j++) {
        u32 inset = 0;
        if (j < r) inset = corner_inset(r, r - j);
        else if (j >= h - r) inset = corner_inset(r, j - (h - r) + 1);

        u32 sy = y + j;
        if (j == 0 || j == h - 1) {
            /* 上下边 */
            for (u32 i = inset; i < w - inset; i++)
                if (in_clip(x + i, sy)) xgfx_pixel(x + i, sy, rgb);
        } else {
            /* 左右边 */
            if (in_clip(x + inset, sy)) xgfx_pixel(x + inset, sy, rgb);
            if (in_clip(x + w - 1 - inset, sy))
                xgfx_pixel(x + w - 1 - inset, sy, rgb);
        }
    }
}

void xgfx_circle(u32 cx, u32 cy, u32 r, u32 rgb)
{
    for (u32 j = 0; j <= r; j++) {
        u32 d2 = r * r - j * j;
        u32 s = 0;
        while ((s + 1) * (s + 1) <= d2) s++;
        for (u32 i = 0; i <= s; i++) {
            if (in_clip(cx + i, cy + j)) xgfx_pixel(cx + i, cy + j, rgb);
            if (in_clip(cx - i, cy + j)) xgfx_pixel(cx - i, cy + j, rgb);
            if (in_clip(cx + i, cy - j)) xgfx_pixel(cx + i, cy - j, rgb);
            if (in_clip(cx - i, cy - j)) xgfx_pixel(cx - i, cy - j, rgb);
        }
        if (j > s) break;
    }
}

void xgfx_ring(u32 cx, u32 cy, u32 r, u32 thickness, u32 rgb)
{
    if (thickness > r) thickness = r;
    u32 r_in = r - thickness;
    for (u32 j = 0; j <= r; j++) {
        u32 d2 = r * r - j * j;
        u32 s = 0;
        while ((s + 1) * (s + 1) <= d2) s++;
        u32 inner = 0;
        if (j < r_in) {
            u32 di2 = r_in * r_in - j * j;
            while ((inner + 1) * (inner + 1) <= di2) inner++;
        } else {
            inner = 0;
        }
        for (u32 i = inner + 1; i <= s; i++) {
            if (in_clip(cx + i, cy + j)) xgfx_pixel(cx + i, cy + j, rgb);
            if (in_clip(cx - i, cy + j)) xgfx_pixel(cx - i, cy + j, rgb);
            if (in_clip(cx + i, cy - j)) xgfx_pixel(cx + i, cy - j, rgb);
            if (in_clip(cx - i, cy - j)) xgfx_pixel(cx - i, cy - j, rgb);
        }
    }
}

static u32 lerp_color(u32 a, u32 b, u32 t_num, u32 t_den)
{
    if (t_den == 0) t_den = 1;
    u32 ar = (a >> 16) & 0xFF, ag = (a >> 8) & 0xFF, ab = a & 0xFF;
    u32 br = (b >> 16) & 0xFF, bg = (b >> 8) & 0xFF, bb = b & 0xFF;
    u32 r = ar + (br - ar) * t_num / t_den;
    u32 g = ag + (bg - ag) * t_num / t_den;
    u32 bl = ab + (bb - ab) * t_num / t_den;
    return (r << 16) | (g << 8) | bl;
}

void xgfx_vgradient(u32 x, u32 y, u32 w, u32 h, u32 top, u32 bottom)
{
    for (u32 j = 0; j < h; j++) {
        u32 c = lerp_color(top, bottom, j, h ? h - 1 : 1);
        for (u32 i = 0; i < w; i++)
            if (in_clip(x + i, y + j)) xgfx_pixel(x + i, y + j, c);
    }
}

void xgfx_hgradient(u32 x, u32 y, u32 w, u32 h, u32 left, u32 right)
{
    for (u32 i = 0; i < w; i++) {
        u32 c = lerp_color(left, right, i, w ? w - 1 : 1);
        for (u32 j = 0; j < h; j++)
            if (in_clip(x + i, y + j)) xgfx_pixel(x + i, y + j, c);
    }
}

/* 读取帧缓冲像素（用于混合） */
static u32 fb_get(u32 x, u32 y)
{
    const xgfx_mode_t *m = xgfx_mode();
    if (!m || x >= m->width || y >= m->height) return 0;
    u32 *fb = (u32 *)(unsigned long)m->base;
    return fb[y * (m->pitch / 4) + x];
}

void xgfx_blend_pixel(u32 x, u32 y, u32 rgb, u32 a)
{
    if (a == 0) return;
    if (a >= 255) { xgfx_pixel(x, y, rgb); return; }
    u32 bg = fb_get(x, y);
    u32 r = ((rgb >> 16) & 0xFF) * a / 255 + ((bg >> 16) & 0xFF) * (255 - a) / 255;
    u32 g = ((rgb >> 8) & 0xFF) * a / 255 + ((bg >> 8) & 0xFF) * (255 - a) / 255;
    u32 b = (rgb & 0xFF) * a / 255 + (bg & 0xFF) * (255 - a) / 255;
    xgfx_pixel(x, y, (r << 16) | (g << 8) | b);
}

void xgfx_blend_fill(u32 x, u32 y, u32 w, u32 h, u32 rgb, u32 a)
{
    for (u32 j = 0; j < h; j++)
        for (u32 i = 0; i < w; i++)
            if (in_clip(x + i, y + j))
                xgfx_blend_pixel(x + i, y + j, rgb, a);
}

/* 阴影：多层逐渐扩展的半透明圆角矩形（从外到内 alpha 递减） */
void xgfx_shadow(u32 x, u32 y, u32 w, u32 h, u32 r, u32 spread, u32 alpha)
{
    for (u32 s = spread; s > 0; s--) {
        u32 a = alpha * (spread - s + 1) / spread;
        u32 rr = r + s;
        /* 用圆角矩形描边模拟阴影边缘 */
        for (u32 j = 0; j < h + s * 2; j++) {
            for (u32 i = 0; i < w + s * 2; i++) {
                u32 px = x - s + i, py = y - s + j;
                if (!in_clip(px, py)) continue;
                /* 判断是否在圆角矩形内 */
                int inside = 1;
                if ((i < rr && j < rr) || (i >= w + s*2 - rr && j < rr) ||
                    (i < rr && j >= h + s*2 - rr) ||
                    (i >= w + s*2 - rr && j >= h + s*2 - rr)) {
                    u32 dx = (i < rr) ? (rr - 1 - i) : (i - (w + s*2 - rr));
                    u32 dy = (j < rr) ? (rr - 1 - j) : (j - (h + s*2 - rr));
                    if (dx * dx + dy * dy > rr * rr) inside = 0;
                }
                if (inside) xgfx_blend_pixel(px, py, 0, a);
            }
        }
    }
}

void xgfx_blit(u32 dx, u32 dy, u32 sw, u32 sh, const u32 *src)
{
    for (u32 j = 0; j < sh; j++)
        for (u32 i = 0; i < sw; i++)
            if (in_clip(dx + i, dy + j))
                xgfx_pixel(dx + i, dy + j, src[j * sw + i]);
}
