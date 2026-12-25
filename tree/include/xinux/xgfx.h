/* XGFX —— 图形显示层（帧缓冲）
 *
 * 目标：给上层（桌面/UI）提供一块可写的线性帧缓冲。
 *
 * 实现路径（QEMU std VGA）：
 *   1. Bochs VBE 扩展（端口 0x1CE/0x1CF）设置分辨率与色深
 *   2. PCI 配置空间读 BAR0 得到帧缓冲物理地址
 *   3. 内核恒等映射直接可写（后续改为独立映射 + 缓存属性）
 *
 * 像素格式：32 位 XRGB8888（内存序 B,G,R,X），与 QEMU 的 32bpp 一致。
 */
#ifndef XINUX_XGFX_H
#define XINUX_XGFX_H

#include <xinux/types.h>

typedef struct {
    u32 width;
    u32 height;
    u32 pitch;        /* 每行字节 */
    u32 bpp;          /* 每像素位数 */
    u32 _pad;
    u64 base;         /* 帧缓冲物理地址（同时是内核可写的恒等映射地址） */
} xgfx_mode_t;

/* 初始化显示；返回 0 成功。失败时用文字模式继续（不致命） */
int  xgfx_init(u32 want_w, u32 want_h);

/* 当前模式；未初始化则为 0 */
const xgfx_mode_t *xgfx_mode(void);

/* 清屏 */
void xgfx_clear(u32 rgb);

/* 写像素（颜色 0xRRGGBB，内部转 32bpp） */
void xgfx_pixel(u32 x, u32 y, u32 rgb);

/* 填充矩形 */
void xgfx_fill(u32 x, u32 y, u32 w, u32 h, u32 rgb);

/* 画线（整数 Bresenham） */
void xgfx_line(u32 x0, u32 y0, u32 x1, u32 y1, u32 rgb);

/* 把帧缓冲刷到屏幕（无硬件双缓冲时可空实现） */
void xgfx_flush(void);

/* ---------------- 文字 ---------------- */

extern const u16 g_font_w;
extern const u16 g_font_h;
extern const u16 g_font_bits[95][16];

/* 画一个 ASCII 字符（非 ASCII 忽略） */
void xgfx_char(u32 x, u32 y, char c, u32 rgb);

/* 画字符串，返回结束 x */
u32 xgfx_text(u32 x, u32 y, const char *s, u32 rgb);

/* 画字符串并截断到最大宽度（像素） */
u32 xgfx_text_max(u32 x, u32 y, const char *s, u32 rgb, u32 max_w);

u32 xgfx_text_width(const char *s);

/* ---------------- 中文（UTF-8） ---------------- */

extern const u16 g_font_cjk_w;
extern const u16 g_font_cjk_h;
extern const u16 g_font_cjk_count;
extern const u32 g_font_cjk_cp[];
extern const u32 g_font_cjk_bits[][24];

/* 画 UTF-8 字符串；ASCII 用 9x16 点阵，中文用 24x24 点阵 */
u32 xgfx_text_utf8(u32 x, u32 y, const char *s, u32 rgb);
u32 xgfx_text_utf8_w(const char *s);

/* ---------------- 高级绘制原语 ---------------- */

/* 圆角矩形（实心） */
void xgfx_round_rect(u32 x, u32 y, u32 w, u32 h, u32 r, u32 rgb);

/* 圆角矩形描边（1px） */
void xgfx_round_rect_stroke(u32 x, u32 y, u32 w, u32 h, u32 r, u32 rgb);

/* 实心圆；r 为半径 */
void xgfx_circle(u32 cx, u32 cy, u32 r, u32 rgb);

/* 圆环（描边） */
void xgfx_ring(u32 cx, u32 cy, u32 r, u32 thickness, u32 rgb);

/* 垂直渐变填充（top→bottom） */
void xgfx_vgradient(u32 x, u32 y, u32 w, u32 h, u32 top, u32 bottom);

/* 水平渐变填充 */
void xgfx_hgradient(u32 x, u32 y, u32 w, u32 h, u32 left, u32 right);

/* alpha 混合像素：a 0..255 */
void xgfx_blend_pixel(u32 x, u32 y, u32 rgb, u32 a);

/* alpha 混合填充 */
void xgfx_blend_fill(u32 x, u32 y, u32 w, u32 h, u32 rgb, u32 a);

/* 阴影：在矩形周围画扩散阴影（简化版：多层半透明矩形） */
void xgfx_shadow(u32 x, u32 y, u32 w, u32 h, u32 r, u32 spread, u32 alpha);

/* 裁剪矩形（后续绘制只落在此区域内） */
void xgfx_set_clip(u32 x, u32 y, u32 w, u32 h);
void xgfx_clear_clip(void);

/* 保存/恢复整块帧缓冲（用于局部重绘） */
void xgfx_blit(u32 dx, u32 dy, u32 sw, u32 sh, const u32 *src);

#endif