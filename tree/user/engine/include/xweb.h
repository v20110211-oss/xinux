/* XWebEngine —— Xinux 自主网页引擎（C11）
 *
 * 流水线：Tokenizer → DOM → CSS → Layout → Paint
 * 设计原则：任何输入都不能让引擎崩溃；坏标签就地丢弃，不中断整篇文档。
 */
#ifndef XWEB_H
#define XWEB_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t xw_i32;
typedef uint32_t xw_u32;
typedef uint8_t xw_u8;

/* ---------------- DOM ---------------- */

typedef enum {
    XW_NODE_DOCUMENT = 0,
    XW_NODE_ELEMENT,
    XW_NODE_TEXT,
    XW_NODE_COMMENT,
} xw_node_type;

typedef struct xw_attr {
    char *name;
    char *value;
    struct xw_attr *next;
} xw_attr;

typedef struct xw_style xw_style;

typedef struct xw_node {
    xw_node_type type;
    char *name;              /* 元素名（小写）或文本/注释内容 */
    struct xw_node *parent;
    struct xw_node *first_child;
    struct xw_node *next_sibling;
    xw_attr *attrs;
    xw_style *style;         /* 级联后的计算样式 */
    struct xw_box *box;      /* layout 产生的盒 */
} xw_node;

/* ---------------- 样式 ---------------- */

typedef enum { XW_DISPLAY_INLINE = 0, XW_DISPLAY_BLOCK, XW_DISPLAY_NONE } xw_display;
typedef enum { XW_ALIGN_LEFT = 0, XW_ALIGN_CENTER, XW_ALIGN_RIGHT } xw_align;

struct xw_style {
    xw_u32 color;            /* 0xRRGGBB */
    xw_u32 background;       /* 0xRRGGBB，0xFFFFFFFF = 透明 */
    xw_i32 font_size;        /* px */
    xw_u8  bold, italic, underline;
    xw_display display;
    xw_align text_align;
    xw_i32 margin[4];        /* top right bottom left */
    xw_i32 padding[4];
    xw_i32 border_w;
    xw_u32 border_color;
    xw_i32 width_percent;    /* 0 = 未设 */
    xw_i32 text_indent;
};

/* ---------------- 盒 ---------------- */

typedef struct xw_box {
    xw_i32 x, y, w, h;           /* 边框盒 */
    xw_i32 cx, cy, cw, ch;       /* 内容盒 */
    struct xw_box *first_child;
    struct xw_box *next_sibling;
    xw_node *node;
} xw_box;

/* ---------------- 绘制指令 ---------------- */

typedef enum {
    XW_PAINT_RECT = 0,       /* 填充矩形 */
    XW_PAINT_STROKE,         /* 描边矩形 */
    XW_PAINT_TEXT,           /* 文本 */
    XW_PAINT_LINE,           /* 分隔线 */
} xw_paint_op_kind;

typedef struct {
    xw_paint_op_kind kind;
    xw_i32 x, y, w, h;
    xw_u32 color;
    xw_i32 font_size;
    xw_u8  bold;
    const char *text;        /* XW_PAINT_TEXT 时有效（指向 DOM，不拥有） */
    xw_u32 text_len;
} xw_paint_op;

typedef struct {
    xw_paint_op *ops;
    xw_u32 count;
    xw_u32 cap;
} xw_paint_list;

/* ---------------- 引擎 ---------------- */

typedef struct xw_doc xw_doc;

/* 创建/销毁文档 */
xw_doc  *xw_doc_create(void);
void     xw_doc_destroy(xw_doc *d);

/* HTML 解析：返回 0 成功。任何输入都不应返回崩溃。 */
int      xw_parse_html(xw_doc *d, const char *html, size_t len);

/* 样式计算（含 UA 默认样式） */
int      xw_compute_styles(xw_doc *d);

/* 布局 */
int      xw_layout(xw_doc *d, xw_i32 viewport_w, xw_i32 viewport_h);

/* 生成绘制列表 */
int      xw_paint(xw_doc *d, xw_paint_list *out);
void     xw_paint_list_free(xw_paint_list *l);

/* 查询 */
xw_node *xw_doc_root(xw_doc *d);
xw_node *xw_find_by_id(xw_doc *d, const char *id);
xw_node *xw_find_by_tag(xw_doc *d, const char *tag);
xw_u32   xw_node_count(xw_doc *d);
char    *xw_doc_text(xw_doc *d);          /* 提取纯文本（调用方 free） */
const char *xw_last_error(void);

/* 版本 */
const char *xw_version(void);

#ifdef __cplusplus
}
#endif
#endif
