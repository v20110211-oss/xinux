/* XWebEngine —— DOM 构建
 *
 * 用隐式栈处理嵌套：遇到闭合标签时向上找到同名元素，
 * 找不到就忽略（HTML 的容错语义），绝不让树结构失衡。
 */
#include "xweb_internal.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

xw_node *xw_node_new(xw_node_type t, const char *name)
{
    xw_node *n = (xw_node *)calloc(1, sizeof *n);
    if (!n) return NULL;
    n->type = t;
    n->name = name ? xw_strdup(name) : NULL;
    return n;
}

void xw_node_append(xw_node *parent, xw_node *child)
{
    if (!parent || !child) return;
    child->parent = parent;
    if (!parent->first_child) {
        parent->first_child = child;
        return;
    }
    xw_node *c = parent->first_child;
    while (c->next_sibling) c = c->next_sibling;
    c->next_sibling = child;
}

void xw_node_free(xw_node *n)
{
    if (!n) return;
    xw_node *c = n->first_child;
    while (c) {
        xw_node *next = c->next_sibling;
        xw_node_free(c);
        c = next;
    }
    xw_attr *a = n->attrs;
    while (a) {
        xw_attr *next = a->next;
        free(a->name);
        free(a->value);
        free(a);
        a = next;
    }
    free(n->name);
    free(n->style);
    if (n->box) free(n->box);
    free(n);
}

void xw_node_set_attr(xw_node *n, const char *name, const char *value)
{
    if (!n || !name) return;
    for (xw_attr *a = n->attrs; a; a = a->next) {
        if (!strcmp(a->name, name)) {
            free(a->value);
            a->value = xw_strdup(value ? value : "");
            return;
        }
    }
    xw_attr *a = (xw_attr *)calloc(1, sizeof *a);
    if (!a) return;
    a->name = xw_strdup(name);
    a->value = xw_strdup(value ? value : "");
    a->next = n->attrs;
    n->attrs = a;
}

const char *xw_node_get_attr(const xw_node *n, const char *name)
{
    if (!n || !name) return NULL;
    for (xw_attr *a = n->attrs; a; a = a->next)
        if (!strcmp(a->name, name)) return a->value;
    return NULL;
}

/* 元素名是否是"块级默认"（用在样式阶段，这里给 DOM 建树用空元素） */
static int is_void_element(const char *name)
{
    static const char *const voids[] = {
        "area", "base", "br", "col", "embed", "hr", "img", "input",
        "link", "meta", "param", "source", "track", "wbr", NULL
    };
    if (!name) return 0;
    for (int i = 0; voids[i]; i++)
        if (!strcmp(name, voids[i])) return 1;
    return 0;
}

/* ---------------- 建树 ---------------- */

typedef struct {
    xw_doc *doc;
    xw_node *stack[64];       /* 打开元素栈 */
    int depth;
} build_ctx;

static int push(build_ctx *b, xw_node *n)
{
    if (b->depth >= 64) return -1;
    b->stack[b->depth++] = n;
    return 0;
}

static void pop_to(build_ctx *b, int depth) { b->depth = depth; }

static int on_token(void *ctx, xw_token *tok)
{
    build_ctx *b = (build_ctx *)ctx;
    xw_node *parent = b->depth ? b->stack[b->depth - 1] : b->doc->root;

    switch (tok->type) {
    case XW_TOK_DOCTYPE:
        return 0;

    case XW_TOK_COMMENT: {
        /* 注释不进渲染树，直接忽略（省内存） */
        return 0;
    }

    case XW_TOK_TEXT: {
        if (!tok->text || !tok->text_len) return 0;
        /* 纯空白文本在块内忽略（简化处理，避免空盒子） */
        int all_space = 1;
        for (size_t i = 0; i < tok->text_len; i++) {
            char c = tok->text[i];
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') { all_space = 0; break; }
        }
        if (all_space && !b->depth) return 0;

        char *buf = (char *)malloc(tok->text_len + 1);
        if (!buf) return -1;
        size_t n = xw_decode_entities(tok->text, tok->text_len, buf, tok->text_len + 1);
        buf[n] = 0;

        xw_node *t = xw_node_new(XW_NODE_TEXT, buf);
        free(buf);
        if (!t) return -1;
        xw_node_append(parent, t);
        b->doc->node_count++;
        return 0;
    }

    case XW_TOK_OPEN: {
        if (!tok->name) return 0;
        xw_node *e = xw_node_new(XW_NODE_ELEMENT, tok->name);
        if (!e) return -1;
        for (xw_attr *a = tok->attrs; a; a = a->next)
            xw_node_set_attr(e, a->name, a->value);

        xw_node_append(parent, e);
        b->doc->node_count++;

        if (!tok->self_closing && !is_void_element(tok->name)) {
            if (push(b, e) < 0) {
                /* 嵌套过深：不再深入，元素仍挂上（保证树连续） */
            }
        }
        return 0;
    }

    case XW_TOK_CLOSE: {
        if (!tok->name) return 0;
        /* 向上找同名元素；找不到就忽略（HTML 容错） */
        for (int i = b->depth - 1; i >= 0; i--) {
            if (b->stack[i]->name && !strcmp(b->stack[i]->name, tok->name)) {
                pop_to(b, i);
                return 0;
            }
        }
        return 0;
    }
    }
    return 0;
}

/* ---------------- 对外 ---------------- */

xw_doc *xw_doc_create(void)
{
    xw_doc *d = (xw_doc *)calloc(1, sizeof *d);
    if (!d) return NULL;
    d->root = xw_node_new(XW_NODE_DOCUMENT, "#document");
    if (!d->root) { free(d); return NULL; }
    d->viewport_w = 320;
    d->viewport_h = 480;
    return d;
}

void xw_doc_destroy(xw_doc *d)
{
    if (!d) return;
    xw_node_free(d->root);
    free(d);
}

int xw_parse_html(xw_doc *d, const char *html, size_t len)
{
    if (!d) return -1;
    if (!html) return -1;

    build_ctx b;
    memset(&b, 0, sizeof b);
    b.doc = d;

    int rc = xw_tokenize(html, len, &b, on_token);
    if (rc != 0) {
        snprintf(d->error, sizeof d->error, "tokenizer failed");
        return rc;
    }
    return 0;
}

xw_node *xw_doc_root(xw_doc *d) { return d ? d->root : NULL; }
xw_u32 xw_node_count(xw_doc *d) { return d ? d->node_count : 0; }

static xw_node *find_rec(xw_node *n, const char *name, const char *id, int by_id)
{
    if (!n) return NULL;
    if (n->type == XW_NODE_ELEMENT) {
        if (by_id) {
            const char *v = xw_node_get_attr(n, "id");
            if (v && !strcmp(v, name)) return n;
        } else if (n->name && !strcmp(n->name, name)) {
            return n;
        }
    }
    for (xw_node *c = n->first_child; c; c = c->next_sibling) {
        xw_node *r = find_rec(c, name, id, by_id);
        if (r) return r;
    }
    return NULL;
}

xw_node *xw_find_by_id(xw_doc *d, const char *id)
{
    return d ? find_rec(d->root, id, id, 1) : NULL;
}

xw_node *xw_find_by_tag(xw_doc *d, const char *tag)
{
    return d ? find_rec(d->root, tag, NULL, 0) : NULL;
}

static size_t text_rec(xw_node *n, char *out, size_t cap, size_t o)
{
    if (!n || o + 1 >= cap) return o;
    if (n->type == XW_NODE_TEXT && n->name) {
        size_t l = strlen(n->name);
        for (size_t i = 0; i < l && o + 1 < cap; i++) out[o++] = n->name[i];
    }
    for (xw_node *c = n->first_child; c && o + 1 < cap; c = c->next_sibling)
        o = text_rec(c, out, cap, o);
    return o;
}

char *xw_doc_text(xw_doc *d)
{
    if (!d) return NULL;
    size_t cap = 4096;
    char *buf = (char *)malloc(cap);
    if (!buf) return NULL;
    size_t n = text_rec(d->root, buf, cap, 0);
    buf[n] = 0;
    return buf;
}

const char *xw_last_error(void) { return "ok"; }
const char *xw_version(void) { return "0.1"; }
