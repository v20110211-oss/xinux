/* XWebEngine 内部共享定义 */
#ifndef XWEB_INTERNAL_H
#define XWEB_INTERNAL_H
#include "xweb.h"
#include <stddef.h>

typedef enum {
    XW_TOK_TEXT = 0,
    XW_TOK_OPEN,
    XW_TOK_CLOSE,
    XW_TOK_COMMENT,
    XW_TOK_DOCTYPE,
} xw_tok_type;

typedef struct {
    xw_tok_type type;
    char *name;            /* 元素名（tokenizer 拥有，回调后释放） */
    char *text;            /* 文本内容（指向源，不拥有） */
    size_t text_len;
    xw_attr *attrs;
    int self_closing;
} xw_token;

typedef int (*xw_tok_cb)(void *ctx, xw_token *tok);

int  xw_tokenize(const char *html, size_t len, void *ctx, xw_tok_cb cb);
char *xw_strdup(const char *s);
char *xw_strndup(const char *s, size_t n);
size_t xw_decode_entities(const char *src, size_t len, char *dst, size_t cap);

/* 文档结构 */
struct xw_doc {
    xw_node *root;
    xw_u32 node_count;
    char error[128];
    xw_i32 viewport_w, viewport_h;
};

/* DOM 构造 */
xw_node *xw_node_new(xw_node_type t, const char *name);
void     xw_node_append(xw_node *parent, xw_node *child);
void     xw_node_free(xw_node *n);
void     xw_node_set_attr(xw_node *n, const char *name, const char *value);
const char *xw_node_get_attr(const xw_node *n, const char *name);

#endif
