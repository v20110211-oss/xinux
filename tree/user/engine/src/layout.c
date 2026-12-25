/* XWebEngine —— 布局引擎
 *
 * 支持：块级垂直堆叠、行内水平排列与换行、margin 折叠、百分比宽度。
 * 不变量：同一输入两次 layout 结果逐字段相同（幂等）。
 */
#include "xweb_internal.h"

#include <stdlib.h>
#include <string.h>

/* 无真实字体度量时的字宽估算：
 * 中文按 1.0em，西文按 0.5em。宁可估宽，避免文字溢出容器。 */
static xw_i32 char_width(xw_u32 c, xw_i32 font_size)
{
    if (c == 0) return 0;
    if (c < 0x80) {
        /* ASCII：数字/字母窄，空格更窄 */
        if (c == ' ') return font_size / 4;
        if (c >= '0' && c <= '9') return (font_size * 3) / 5;
        return font_size / 2;
    }
    /* UTF-8 多字节：中文等宽全角 */
    return font_size;
}

/* 逐字节遍历 UTF-8，按码点计算宽度 */
static xw_i32 text_width(const char *s, xw_i32 len, xw_i32 font_size, xw_u32 *count_out)
{
    xw_i32 w = 0;
    xw_u32 count = 0;
    for (xw_i32 i = 0; i < len; ) {
        unsigned char c = (unsigned char)s[i];
        xw_u32 cp;
        xw_i32 adv;
        if (c < 0x80) { cp = c; adv = 1; }
        else if ((c & 0xE0) == 0xC0) { cp = c; adv = 2; }
        else if ((c & 0xF0) == 0xE0) { cp = c; adv = 3; }
        else { cp = c; adv = 4; }
        w += char_width(cp, font_size);
        count++;
        i += adv;
        if (i > len) break;
    }
    if (count_out) *count_out = count;
    return w;
}

/* ---------------- 盒创建 ---------------- */

static xw_box *box_new(xw_node *n)
{
    xw_box *b = (xw_box *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->node = n;
    return b;
}

/* 递归销毁旧盒树（layout 幂等的关键：每次重建） */
static void box_free(xw_box *b)
{
    if (!b) return;
    xw_box *c = b->first_child;
    while (c) { xw_box *n = c->next_sibling; box_free(c); c = n; }
    free(b);
}

static void box_append(xw_box *parent, xw_box *child)
{
    if (!parent || !child) return;
    if (!parent->first_child) { parent->first_child = child; return; }
    xw_box *c = parent->first_child;
    while (c->next_sibling) c = c->next_sibling;
    c->next_sibling = child;
}

/* ---------------- 块级布局 ---------------- */

typedef struct {
    xw_i32 x, y, w, h;      /* 当前可用区域 */
    xw_i32 pen_y;           /* 块级光标 */
    xw_i32 prev_margin_bottom;
} layout_ctx;

/* 记录相邻块之间的下边距（供下一次折叠使用） */
static xw_i32 space_between(xw_i32 prev, xw_i32 cur) { (void)prev; return cur; }

/* margin 折叠：取两者较大值 */
static xw_i32 collapse_margin(xw_i32 a, xw_i32 b)
{
    if (a <= 0 && b <= 0) return a < b ? a : b;
    if (a >= 0 && b >= 0) return a > b ? a : b;
    return a + b;
}

static void layout_block(xw_node *n, xw_i32 x, xw_i32 y, xw_i32 avail_w,
                         xw_i32 *out_h);

/* 行内内容排布：逐字累积，超出宽度就换行 */
static xw_i32 layout_inline_run(xw_box *parent, xw_i32 x, xw_i32 y, xw_i32 avail_w)
{
    xw_i32 pen_x = x;
    xw_i32 line_h = 0;
    xw_i32 max_h = 0;
    xw_i32 line_start_y = y;

    for (xw_box *c = parent->first_child; c; c = c->next_sibling) {
        xw_node *cn = c->node;
        if (!cn) continue;
        xw_style *st = cn->style;
        xw_i32 fsize = st ? st->font_size : 16;
        if (fsize <= 0) fsize = 16;

        if (cn->type == XW_NODE_TEXT && cn->name) {
            xw_i32 tlen = (xw_i32)strlen(cn->name);
            xw_u32 count = 0;
            xw_i32 tw = text_width(cn->name, tlen, fsize, &count);

            /* 需要换行的情况 */
            if (pen_x + tw > x + avail_w && pen_x > x) {
                pen_x = x;
                line_start_y += line_h;
                max_h += line_h;
                line_h = 0;
            }

            c->x = pen_x;
            c->y = line_start_y;
            c->w = tw;
            c->h = fsize + 2;
            c->cx = c->x; c->cy = c->y;
            c->cw = c->w; c->ch = c->h;

            pen_x += tw;
            if (c->h > line_h) line_h = c->h;
        } else {
            /* 行内元素（span/a/b…）：递归其内容，盒就是 c 本身 */
            xw_i32 sub_h = 0;
            layout_block(cn, pen_x, line_start_y, avail_w - (pen_x - x), &sub_h);
            pen_x = c->x + c->w;
            if (sub_h > line_h) line_h = sub_h;
        }
    }
    max_h += line_h;
    return max_h > 0 ? max_h : (parent->node && parent->node->style ?
                                parent->node->style->font_size : 16);
}

static void layout_block(xw_node *n, xw_i32 x, xw_i32 y, xw_i32 avail_w,
                         xw_i32 *out_h)
{
    if (!n || !n->box) { if (out_h) *out_h = 0; return; }
    xw_style *st = n->style;
    if (!st) st = NULL;

    xw_i32 m_t = st ? st->margin[0] : 0;
    xw_i32 m_r = st ? st->margin[1] : 0;
    xw_i32 m_b = st ? st->margin[2] : 0;
    xw_i32 m_l = st ? st->margin[3] : 0;
    xw_i32 pd_t = st ? st->padding[0] : 0;
    xw_i32 pd_r = st ? st->padding[1] : 0;
    xw_i32 pd_b = st ? st->padding[2] : 0;
    xw_i32 pd_l = st ? st->padding[3] : 0;
    xw_i32 bw = st ? st->border_w : 0;

    xw_i32 content_w = avail_w - m_l - m_r - pd_l - pd_r - bw * 2;
    if (content_w < 0) content_w = 0;

    /* 百分比宽度 */
    if (st && st->width_percent > 0)
        content_w = (avail_w * st->width_percent) / 100;

    xw_box *b = n->box;
    b->x = x + m_l;
    b->y = y + m_t;
    b->w = content_w + pd_l + pd_r + bw * 2;

    b->cx = b->x + bw + pd_l;
    b->cy = b->y + bw + pd_t;
    b->cw = content_w;

    /* 先建子盒。
       注意：文本节点没有自己的 style，必须继承父元素的样式，
       否则文本会被直接跳过、永远不参与布局与绘制。 */
    for (xw_node *c = n->first_child; c; c = c->next_sibling) {
        if (!c->style) {
            if (c->type == XW_NODE_TEXT) {
                c->style = (xw_style *)calloc(1, sizeof(xw_style));
                if (!c->style) continue;
                if (n->style) *c->style = *n->style;   /* 继承父元素样式 */
            } else {
                continue;
            }
        }
        if (c->style->display == XW_DISPLAY_NONE) continue;
        xw_box *cb = box_new(c);
        if (!cb) continue;
        c->box = cb;
        box_append(b, cb);
    }
    /* 分类：块级子盒 vs 行内内容。
       文本节点永远属于"行内内容"，不能因为它的 display 默认值被当成块，
       否则整个元素会走块级分支，文本一行也画不出来。 */
    int has_block = 0, has_inline = 0;
    for (xw_box *c = b->first_child; c; c = c->next_sibling) {
        xw_node *cn = c->node;
        if (!cn) continue;
        if (cn->type == XW_NODE_TEXT) { has_inline = 1; continue; }
        xw_display d = cn->style ? cn->style->display : XW_DISPLAY_INLINE;
        if (d == XW_DISPLAY_BLOCK) has_block = 1;
        else has_inline = 1;
    }
    xw_i32 content_h = 0;

    if (has_block) {
        /* 块级堆叠 */
        xw_i32 pen_y = b->cy;
        xw_i32 prev_mb = 0;
        for (xw_box *c = b->first_child; c; c = c->next_sibling) {
            xw_node *cn = c->node;
            if (cn->style->display != XW_DISPLAY_BLOCK) {
                /* 块内的行内内容：作为匿名块处理 */
                xw_i32 h = layout_inline_run(c, b->cx, pen_y, content_w);
                c->x = b->cx; c->y = pen_y; c->w = content_w; c->h = h;
                c->cx = c->x; c->cy = c->y; c->cw = c->w; c->ch = c->h;
                pen_y += h;
                prev_mb = 0;
                continue;
            }

            xw_i32 child_h = 0;
            xw_i32 mt = cn->style->margin[0];
            xw_i32 mb = cn->style->margin[2];

            /* margin 折叠 */
            xw_i32 gap = (c == b->first_child) ? mt : collapse_margin(prev_mb, mt);
            layout_block(cn, b->cx, pen_y + gap, content_w, &child_h);
            /* pen_y 必须累加子盒实际高度 + 下边距，
               不能读 c->y + c->h（那样会把 gap 算错，导致后续块重叠） */
            pen_y += gap + c->h + mb;
            prev_mb = space_between(prev_mb, mb);
        }
        content_h = pen_y - b->cy;
    } else if (has_inline) {
        content_h = layout_inline_run(b, b->cx, b->cy, content_w);
    } else {
        content_h = 0;
    }

    if (st && st->display == XW_DISPLAY_BLOCK && content_h == 0 && n->name &&
        !strcmp(n->name, "hr"))
        content_h = 1;

    b->ch = content_h;
    b->h = content_h + pd_t + pd_b + bw * 2;

    if (out_h) *out_h = b->h + m_t + m_b;
}

int xw_layout(xw_doc *d, xw_i32 viewport_w, xw_i32 viewport_h)
{
    if (!d || !d->root) return -1;
    if (viewport_w <= 0) viewport_w = 320;
    if (viewport_h <= 0) viewport_h = 480;
    d->viewport_w = viewport_w;
    d->viewport_h = viewport_h;

    /* 幂等：每次清空旧盒树 */
    xw_node *body = NULL;
    for (xw_node *c = d->root->first_child; c; c = c->next_sibling) {
        if (c->type == XW_NODE_ELEMENT && c->name) {
            if (!strcmp(c->name, "html")) {
                for (xw_node *g = c->first_child; g; g = g->next_sibling)
                    if (g->type == XW_NODE_ELEMENT && g->name && !strcmp(g->name, "body"))
                        body = g;
            } else if (!strcmp(c->name, "body")) {
                body = c;
            }
        }
    }
    /* 根节点选择：
     *   - 有 <body>：从 body 开始布局
     *   - 没有 body：从 document 开始，由 layout_block 处理它的多个元素子节点
     *     （不能只挑其中一个，否则其余顶级元素会被丢掉）
     * 唯一禁止的是 document 把自己当子盒（自引用环）。 */
    xw_node *root_node = body;
    if (!root_node) {
        if (!d->root->first_child) return 0;
        root_node = d->root;
    }

    /* 幂等：每次清空旧盒树（显式栈，避免递归过深） */
    {
        xw_node *stack[512];
        int sp = 0;
        stack[sp++] = d->root;
        while (sp > 0) {
            xw_node *n = stack[--sp];
            if (n->box) { box_free(n->box); n->box = NULL; }
            for (xw_node *c = n->first_child; c; c = c->next_sibling)
                if (sp < 512) stack[sp++] = c;
        }
    }

    if (!d->root->box) d->root->box = box_new(d->root);
    if (!d->root->box) return -1;
    if (!root_node->box) root_node->box = box_new(root_node);
    if (!root_node->box) return -1;

    xw_i32 h = 0;
    layout_block(root_node, 0, 0, viewport_w, &h);

    /* 文档盒的下挂：root_node 是 document 时就沿用它自己的子盒链，
       是其他元素时把该元素盒挂到文档盒下。 */
    if (root_node != d->root) {
        d->root->box->first_child = root_node->box;
        d->root->box->next_sibling = NULL;
    }
    d->root->box->x = 0;
    d->root->box->y = 0;
    d->root->box->w = viewport_w;
    d->root->box->h = root_node->box->h;
    d->root->box->cx = 0;
    d->root->box->cy = 0;
    d->root->box->cw = viewport_w;
    d->root->box->ch = root_node->box->h;

    return 0;
}

