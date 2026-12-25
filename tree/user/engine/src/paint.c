/* XWebEngine —— 绘制列表生成
 *
 * 输出与后端无关的绘制指令；由平台层负责光栅化（帧缓冲 / Nova Android Canvas）。
 * 不变量：所有矩形必须裁剪到视口内。
 */
#include "xweb_internal.h"

#include <stdlib.h>
#include <string.h>

static int paint_push(xw_paint_list *l, xw_paint_op *op)
{
    if (l->count >= l->cap) {
        xw_u32 ncap = l->cap ? l->cap * 2 : 256;
        xw_paint_op *nops = (xw_paint_op *)realloc(l->ops, ncap * sizeof *nops);
        if (!nops) return -1;
        l->ops = nops;
        l->cap = ncap;
    }
    l->ops[l->count++] = *op;
    return 0;
}

/* 视口裁剪：完全在外面的指令直接丢弃 */
static int clipped_out(const xw_paint_list *l, const xw_paint_op *op,
                       xw_i32 vw, xw_i32 vh)
{
    if (op->kind == XW_PAINT_TEXT) return 0;   /* 文本由后端自行裁剪 */
    if (op->x > vw || op->y > vh) return 1;
    if (op->x + op->w < 0 || op->y + op->h < 0) return 1;
    return 0;
}

/* 逐字切分文本，生成带位置的 TEXT 指令（后端无需再排版） */
static void emit_text(xw_paint_list *l, const xw_box *b, const xw_node *n,
                      xw_style *st, xw_i32 viewport_w)
{
    if (!n->name || !*n->name) return;

    xw_i32 fs = st->font_size > 0 ? st->font_size : 16;
    xw_i32 pen_x = b->x + (st->text_indent > 0 ? st->text_indent : 0);
    xw_i32 pen_y = b->y;
    xw_i32 line_h = fs + 2;

    const char *s = n->name;
    size_t len = strlen(s);
    size_t i = 0;

    while (i < len) {
        /* 取一个 UTF-8 码点 */
        unsigned char c = (unsigned char)s[i];
        size_t adv = 1;
        if ((c & 0xE0) == 0xC0) adv = 2;
        else if ((c & 0xF0) == 0xE0) adv = 3;
        else if ((c & 0xF8) == 0xF0) adv = 4;
        if (i + adv > len) adv = len - i;

        xw_i32 w = (c < 0x80)
                   ? (c == ' ' ? fs / 4 : (c >= '0' && c <= '9' ? (fs * 3) / 5 : fs / 2))
                   : fs;

        /* 换行 */
        if (pen_x + w > b->x + b->w && pen_x > b->x) {
            pen_x = b->x;
            pen_y += line_h;
        }
        /* 换行字符 */
        if (c == '\n') {
            pen_x = b->x;
            pen_y += line_h;
            i += adv;
            continue;
        }

        xw_paint_op op;
        memset(&op, 0, sizeof op);
        op.kind = XW_PAINT_TEXT;
        op.x = pen_x;
        op.y = pen_y;
        op.w = w;
        op.h = fs;
        op.color = st->color;
        op.font_size = fs;
        op.bold = st->bold;
        op.text = s + i;
        op.text_len = (xw_u32)adv;

        if (op.x < viewport_w + 8)
            (void)paint_push(l, &op);
        pen_x += w;
        i += adv;
    }
}

static void paint_box(xw_paint_list *l, xw_box *b, xw_i32 vw, xw_i32 vh)
{
    if (!b) return;
    xw_node *n = b->node;
    if (!n) return;

    /* 文档节点没有样式：直接下钻到子盒，否则内容永远画不出来 */
    if (!n->style) {
        for (xw_box *c = b->first_child; c; c = c->next_sibling)
            paint_box(l, c, vw, vh);
        return;
    }
    xw_style *st = n->style;
    if (st->display == XW_DISPLAY_NONE) return;

    /* 背景 */
    if (st->background >> 24) {
        xw_paint_op op;
        memset(&op, 0, sizeof op);
        op.kind = XW_PAINT_RECT;
        op.x = b->cx; op.y = b->cy;
        op.w = b->cw; op.h = b->ch;
        op.color = st->background;
        if (!clipped_out(l, &op, vw, vh)) (void)paint_push(l, &op);
    }

    /* 边框 */
    if (st->border_w > 0) {
        xw_paint_op op;
        memset(&op, 0, sizeof op);
        op.kind = XW_PAINT_STROKE;
        op.x = b->x; op.y = b->y;
        op.w = b->w; op.h = b->h > 0 ? b->h : 1;
        op.color = st->border_color;
        if (!clipped_out(l, &op, vw, vh)) (void)paint_push(l, &op);
    }

    if (n->type == XW_NODE_TEXT) {
        emit_text(l, b, n, st, vw);
        return;
    }

    for (xw_box *c = b->first_child; c; c = c->next_sibling)
        paint_box(l, c, vw, vh);
}

int xw_paint(xw_doc *d, xw_paint_list *out)
{
    if (!d || !out) return -1;
    out->ops = NULL;
    out->count = 0;
    out->cap = 0;
    if (!d->root || !d->root->box) return -1;
    paint_box(out, d->root->box, d->viewport_w, d->viewport_h);
    return 0;
}

void xw_paint_list_free(xw_paint_list *l)
{
    if (!l) return;
    free(l->ops);
    l->ops = NULL;
    l->count = l->cap = 0;
}
