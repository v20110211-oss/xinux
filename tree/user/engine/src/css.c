/* XWebEngine —— CSS 解析与级联
 *
 * 流程：UA 默认样式 → <style> 规则 → style 属性 → 计算值
 * 选择器支持：tag / .class / #id / tag.class / 逗号分组
 * specificity：id(100) > class(10) > tag(1)；内联样式最高
 */
#include "xweb_internal.h"

#include <stdlib.h>
#include <string.h>

typedef struct css_rule {
    char *selector;
    int  spec;
    char *decls;            /* 原始声明文本 */
    struct css_rule *next;
} css_rule;

/* ---------------- 颜色 ---------------- */

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

xw_u32 xw_parse_color(const char *s)
{
    if (!s) return 0xFF000000u;
    while (*s == ' ') s++;

    if (*s == '#') {
        s++;
        size_t n = 0;
        while (s[n] && n < 8) n++;
        if (n == 3) {
            int r = hexval(s[0]), g = hexval(s[1]), b = hexval(s[2]);
            if (r < 0 || g < 0 || b < 0) return 0xFF000000u;
            return 0xFF000000u | ((xw_u32)(r * 17) << 16) |
                   ((xw_u32)(g * 17) << 8) | (xw_u32)(b * 17);
        }
        if (n >= 6) {
            int r = hexval(s[0]) * 16 + hexval(s[1]);
            int g = hexval(s[2]) * 16 + hexval(s[3]);
            int b = hexval(s[4]) * 16 + hexval(s[5]);
            if (r < 0 || g < 0 || b < 0) return 0xFF000000u;
            return 0xFF000000u | ((xw_u32)r << 16) | ((xw_u32)g << 8) | (xw_u32)b;
        }
        return 0xFF000000u;
    }

    struct named { const char *n; xw_u32 v; };
    static const struct named names[] = {
        {"black", 0xFF000000u}, {"white", 0xFFFFFFFFu}, {"red", 0xFFFF0000u},
        {"green", 0xFF008000u}, {"blue", 0xFF0000FFu}, {"gray", 0xFF808080u},
        {"grey", 0xFF808080u}, {"yellow", 0xFFFFFF00u}, {"orange", 0xFFFFA500u},
        {"purple", 0xFF800080u}, {"silver", 0xFFC0C0C0u}, {"navy", 0xFF000080u},
        {"teal", 0xFF008080u}, {"maroon", 0xFF800000u}, {"olive", 0xFF808000u},
        {"lime", 0xFF00FF00u}, {"aqua", 0xFF00FFFFu}, {"fuchsia", 0xFFFF00FFu},
        {"transparent", 0x00000000u},
    };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        const char *a = s, *b = names[i].n;
        while (*a && *a == *b) { a++; b++; }
        if (!*a && !*b) return names[i].v;
    }
    /* rgb(r,g,b) */
    if (s[0] == 'r' && s[1] == 'g' && s[2] == 'b' && s[3] == '(') {
        int v[3] = {0,0,0};
        int idx = 0;
        for (const char *p = s + 4; *p && *p != ')' && idx < 3; p++) {
            if (*p >= '0' && *p <= '9') v[idx] = v[idx] * 10 + (*p - '0');
            else if (*p == ',') idx++;
        }
        return 0xFF000000u | ((xw_u32)(v[0] & 0xFF) << 16) |
               ((xw_u32)(v[1] & 0xFF) << 8) | (xw_u32)(v[2] & 0xFF);
    }
    return 0xFF000000u;
}

/* ---------------- 数值 ---------------- */

/* 解析 "12px" / "50%" / "1.5em"；percent_out 非空时返回百分比 */
xw_i32 xw_parse_len(const char *s, int *percent_out)
{
    if (percent_out) *percent_out = 0;
    if (!s) return 0;
    while (*s == ' ') s++;
    int sign = 1;
    if (*s == '-') { sign = -1; s++; }
    xw_i32 v = 0;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    if (*s == '.') {
        s++;
        xw_i32 frac = 0, base = 1;
        while (*s >= '0' && *s <= '9') { frac = frac * 10 + (*s - '0'); base *= 10; s++; }
        v += frac / base;
    }
    if (*s == '%') {
        if (percent_out) *percent_out = 1;
        return v * sign;
    }
    /* em：按 16px 估算（无真实字体度量时） */
    if (s[0] == 'e' && s[1] == 'm') return v * 16 * sign;
    return v * sign;
}

/* ---------------- UA 默认样式 ---------------- */

static void style_default(xw_node *n, xw_style *st)
{
    memset(st, 0, sizeof *st);
    st->color = 0xFF000000u;
    st->background = 0x00000000u;
    st->font_size = 16;
    st->display = XW_DISPLAY_INLINE;
    st->text_align = XW_ALIGN_LEFT;
    st->border_color = 0xFF000000u;

    if (n->type != XW_NODE_ELEMENT || !n->name) return;
    const char *t = n->name;

    /* 块级元素 */
    static const char *const blocks[] = {
        "html","body","div","p","h1","h2","h3","h4","h5","h6","ul","ol","li",
        "table","header","footer","section","article","nav","aside","main",
        "blockquote","pre","form","fieldset","hr","center","figure","figcaption",
        NULL
    };
    for (int i = 0; blocks[i]; i++) {
        if (!strcmp(t, blocks[i])) { st->display = XW_DISPLAY_BLOCK; break; }
    }
    if (!strcmp(t, "head") || !strcmp(t, "script") || !strcmp(t, "style") ||
        !strcmp(t, "title") || !strcmp(t, "meta") || !strcmp(t, "link")) {
        st->display = XW_DISPLAY_NONE;
    }

    /* 字号与边距 */
    if (!strcmp(t, "h1")) { st->font_size = 32; st->bold = 1;
        st->margin[0] = 21; st->margin[2] = 21; }
    else if (!strcmp(t, "h2")) { st->font_size = 24; st->bold = 1;
        st->margin[0] = 19; st->margin[2] = 19; }
    else if (!strcmp(t, "h3")) { st->font_size = 19; st->bold = 1;
        st->margin[0] = 18; st->margin[2] = 18; }
    else if (!strcmp(t, "h4")) { st->font_size = 16; st->bold = 1;
        st->margin[0] = 21; st->margin[2] = 21; }
    else if (!strcmp(t, "p")) { st->margin[0] = 16; st->margin[2] = 16; }
    else if (!strcmp(t, "body")) { st->margin[0] = 8; st->margin[1] = 8;
        st->margin[2] = 8; st->margin[3] = 8; }
    else if (!strcmp(t, "ul") || !strcmp(t, "ol")) {
        st->margin[0] = 16; st->margin[2] = 16; st->padding[3] = 40; }
    else if (!strcmp(t, "li")) { st->display = XW_DISPLAY_BLOCK; }
    else if (!strcmp(t, "blockquote")) {
        st->margin[0] = 16; st->margin[2] = 16; st->margin[1] = 40; st->margin[3] = 40; }
    else if (!strcmp(t, "hr")) { st->margin[0] = 8; st->margin[2] = 8; st->border_w = 1; }
    else if (!strcmp(t, "a")) { st->color = 0xFF0000EEu; st->underline = 1; }
    else if (!strcmp(t, "b") || !strcmp(t, "strong")) { st->bold = 1; }
    else if (!strcmp(t, "i") || !strcmp(t, "em")) { st->italic = 1; }
    else if (!strcmp(t, "u")) { st->underline = 1; }
    else if (!strcmp(t, "code") || !strcmp(t, "pre") || !strcmp(t, "kbd") ||
             !strcmp(t, "samp")) { st->font_size = 14; }
    else if (!strcmp(t, "small")) { st->font_size = 13; }
    else if (!strcmp(t, "center")) { st->text_align = XW_ALIGN_CENTER; }
    else if (!strcmp(t, "pre")) { st->display = XW_DISPLAY_BLOCK; st->margin[0] = 16; st->margin[2] = 16; }
}

/* ---------------- 声明解析 ---------------- */

static void apply_declarations(xw_style *st, const char *decls, size_t len)
{
    size_t i = 0;
    while (i < len) {
        /* 跳过空与分号 */
        while (i < len && (decls[i] == ' ' || decls[i] == ';' || decls[i] == '\n' ||
                           decls[i] == '\r' || decls[i] == '\t')) i++;
        if (i >= len) break;

        size_t ps = i;
        while (i < len && decls[i] != ':') i++;
        if (i >= len) break;
        size_t plen = i - ps;
        i++;   /* ':' */

        size_t vs = i;
        while (i < len && decls[i] != ';') i++;
        size_t vlen = i - vs;
        if (i < len) i++;

        char prop[32], value[128];
        size_t k = 0;
        for (size_t j = 0; j < plen && k + 1 < sizeof prop; j++) {
            char c = decls[ps + j];
            if (c == ' ' || c == '\t' || c == '\n') continue;
            prop[k++] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
        }
        prop[k] = 0;
        if (!k) continue;

        k = 0;
        size_t j = 0;
        while (j < vlen && (decls[vs + j] == ' ' || decls[vs + j] == '\t')) j++;
        for (; j < vlen && k + 1 < sizeof value; j++) value[k++] = decls[vs + j];
        while (k && (value[k - 1] == ' ' || value[k - 1] == '\n')) k--;
        value[k] = 0;
        if (!k) continue;

        int pct = 0;
        if (!strcmp(prop, "color")) st->color = xw_parse_color(value);
        else if (!strcmp(prop, "background") || !strcmp(prop, "background-color"))
            st->background = xw_parse_color(value);
        else if (!strcmp(prop, "font-size")) st->font_size = xw_parse_len(value, &pct);
        else if (!strcmp(prop, "font-weight"))
            st->bold = (!strcmp(value, "bold") || (!strcmp(value, "700")));
        else if (!strcmp(prop, "font-style")) st->italic = !strcmp(value, "italic");
        else if (!strcmp(prop, "text-decoration")) st->underline = !strcmp(value, "underline");
        else if (!strcmp(prop, "text-align")) {
            if (!strcmp(value, "center")) st->text_align = XW_ALIGN_CENTER;
            else if (!strcmp(value, "right")) st->text_align = XW_ALIGN_RIGHT;
            else st->text_align = XW_ALIGN_LEFT;
        }
        else if (!strcmp(prop, "display")) {
            if (!strcmp(value, "none")) st->display = XW_DISPLAY_NONE;
            else if (!strcmp(value, "block")) st->display = XW_DISPLAY_BLOCK;
            else if (!strcmp(value, "inline-block")) st->display = XW_DISPLAY_INLINE;
            else st->display = XW_DISPLAY_INLINE;
        }
        else if (!strcmp(prop, "margin")) {
            xw_i32 v[4] = {0,0,0,0};
            int cnt = 0;
            const char *p = value;
            while (*p && cnt < 4) {
                while (*p == ' ') p++;
                if (!*p) break;
                v[cnt++] = xw_parse_len(p, &pct);
                while (*p && *p != ' ') p++;
            }
            if (cnt == 1) { v[1]=v[2]=v[3]=v[0]; }
            else if (cnt == 2) { v[2]=v[0]; v[3]=v[1]; }
            else if (cnt == 3) { v[3]=v[1]; }
            for (int q = 0; q < 4; q++) st->margin[q] = v[q];
        }
        else if (!strcmp(prop, "padding")) {
            xw_i32 v[4] = {0,0,0,0};
            int cnt = 0;
            const char *p = value;
            while (*p && cnt < 4) {
                while (*p == ' ') p++;
                if (!*p) break;
                v[cnt++] = xw_parse_len(p, &pct);
                while (*p && *p != ' ') p++;
            }
            if (cnt == 1) { v[1]=v[2]=v[3]=v[0]; }
            else if (cnt == 2) { v[2]=v[0]; v[3]=v[1]; }
            else if (cnt == 3) { v[3]=v[1]; }
            for (int q = 0; q < 4; q++) st->padding[q] = v[q];
        }
        else if (!strcmp(prop, "border")) {
            st->border_w = 1;
            st->border_color = xw_parse_color(value);
        }
        else if (!strcmp(prop, "width")) {
            xw_i32 v = xw_parse_len(value, &pct);
            st->width_percent = pct ? v : 0;
        }
        else if (!strcmp(prop, "text-indent")) {
            st->text_indent = xw_parse_len(value, &pct);
        }
    }
}

/* ---------------- 选择器匹配 ---------------- */

static int class_contains(const char *classes, const char *want, size_t want_len)
{
    if (!classes) return 0;
    size_t i = 0;
    while (classes[i]) {
        while (classes[i] == ' ') i++;
        size_t s = i;
        while (classes[i] && classes[i] != ' ') i++;
        size_t l = i - s;
        if (l == want_len) {
            size_t k = 0;
            while (k < l && classes[s + k] == want[k]) k++;
            if (k == l) return 1;
        }
    }
    return 0;
}

/* 返回匹配的 specificity；0 表示不匹配 */
static int selector_match(xw_node *n, const char *sel)
{
    if (!n || n->type != XW_NODE_ELEMENT || !n->name) return 0;
    if (!sel || !*sel) return 0;

    /* 只支持单个简单选择器（不支持后代/子选择器） */
    int spec = 0;

    /* #id */
    if (sel[0] == '#') {
        const char *id = xw_node_get_attr(n, "id");
        if (!id) return 0;
        const char *a = sel + 1, *b = id;
        while (*a && *a == *b) { a++; b++; }
        if (*a || *b) return 0;
        return 100;
    }

    /* .class */
    if (sel[0] == '.') {
        const char *cls = xw_node_get_attr(n, "class");
        size_t l = strlen(sel + 1);
        if (!class_contains(cls, sel + 1, l)) return 0;
        return 10;
    }

    /* tag 或 tag.class */
    const char *dot = strchr(sel, '.');
    size_t tag_len = dot ? (size_t)(dot - sel) : strlen(sel);
    if (tag_len) {
        size_t k = 0;
        while (k < tag_len && n->name[k] == sel[k]) k++;
        if (k != tag_len || n->name[k] != 0) return 0;
        spec += 1;
    }
    if (dot) {
        const char *cls = xw_node_get_attr(n, "class");
        size_t l = strlen(dot + 1);
        if (!class_contains(cls, dot + 1, l)) return 0;
        spec += 10;
    }
    return spec ? spec : 1;
}

/* ---------------- 规则表 ---------------- */

typedef struct {
    css_rule *head;
} rule_list;

static void rules_free(rule_list *rl)
{
    css_rule *r = rl->head;
    while (r) {
        css_rule *n = r->next;
        free(r->selector);
        free(r->decls);
        free(r);
        r = n;
    }
    rl->head = NULL;
}

/* 解析 "sel1, sel2 { decls }"，selector 里每个逗号分隔的简单选择器各存一条 */
static void parse_stylesheet(rule_list *rl, const char *css, size_t len)
{
    size_t i = 0;
    while (i < len) {
        /* 找 '{' */
        size_t sel_start = i;
        while (i < len && css[i] != '{' && css[i] != '}') i++;
        if (i >= len) break;
        if (css[i] == '}') { i++; continue; }

        size_t sel_len = i - sel_start;
        i++;   /* '{' */

        size_t body_start = i;
        int depth = 1;
        while (i < len && depth) {
            if (css[i] == '{') depth++;
            else if (css[i] == '}') depth--;
            if (depth) i++;
        }
        size_t body_len = (i > body_start) ? (i - body_start) : 0;
        if (i < len) i++;    /* '}' */

        /* 拆逗号分组 */
        size_t k = 0;
        while (k < sel_len) {
            size_t s = k;
            while (k < sel_len && css[sel_start + k] != ',') k++;
            size_t l = k - s;
            if (k < sel_len) k++;

            /* 去首尾空白 */
            while (l && (css[sel_start + s] == ' ' || css[sel_start + s] == '\n')) { s++; l--; }
            while (l && (css[sel_start + s + l - 1] == ' ' ||
                         css[sel_start + s + l - 1] == '\n')) l--;
            if (!l) continue;

            /* 跳过 @规则 */
            if (css[sel_start + s] == '@') continue;

            css_rule *r = (css_rule *)calloc(1, sizeof *r);
            if (!r) return;
            r->selector = xw_strndup(css + sel_start + s, l);
            r->decls = xw_strndup(css + body_start, body_len);
            r->spec = 0;
            r->next = rl->head;
            rl->head = r;
        }
    }
}

/* ---------------- 递归级联 ---------------- */

static void collect_stylesheets(xw_node *n, rule_list *rl, int *found)
{
    if (!n) return;
    if (n->type == XW_NODE_ELEMENT && n->name &&
        !strcmp(n->name, "style")) {
        /* <style> 下的文本节点就是 CSS 源 */
        for (xw_node *c = n->first_child; c; c = c->next_sibling) {
            if (c->type == XW_NODE_TEXT && c->name) {
                parse_stylesheet(rl, c->name, strlen(c->name));
                *found = 1;
            }
        }
    }
    for (xw_node *c = n->first_child; c; c = c->next_sibling)
        collect_stylesheets(c, rl, found);
}

static void cascade_node(xw_node *n, rule_list *rl)
{
    if (!n) return;

    if (n->type == XW_NODE_ELEMENT) {
        if (!n->style) n->style = (xw_style *)calloc(1, sizeof(xw_style));
        if (!n->style) return;
        style_default(n, n->style);

        /* 按 specificity 从低到高应用（后应用者胜） */
        for (int pass = 1; pass <= 100; pass += 9) {
            for (css_rule *r = rl->head; r; r = r->next) {
                int spec = selector_match(n, r->selector);
                if (spec <= 0) continue;
                if (spec < pass || spec >= pass + 9) continue;
                apply_declarations(n->style, r->decls, strlen(r->decls));
            }
        }

        /* 内联样式最高 */
        const char *inline_style = xw_node_get_attr(n, "style");
        if (inline_style)
            apply_declarations(n->style, inline_style, strlen(inline_style));
    }

    for (xw_node *c = n->first_child; c; c = c->next_sibling)
        cascade_node(c, rl);
}

int xw_compute_styles(xw_doc *d)
{
    if (!d || !d->root) return -1;
    rule_list rl;
    rl.head = NULL;
    int found = 0;
    collect_stylesheets(d->root, &rl, &found);
    cascade_node(d->root, &rl);
    rules_free(&rl);
    return 0;
}
