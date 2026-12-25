/* XWebEngine —— HTML Tokenizer
 *
 * 容错优先：任何字节序列都要能产出结果。坏标签就地丢弃，不中断文档。
 * 状态机按 HTML5 tokenizer 的思路精简，覆盖常见页面所需的全部情形。
 */
#include "xweb_internal.h"

#include <stdlib.h>
#include <string.h>

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static int is_alpha(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

char *xw_strndup(const char *s, size_t n)
{
    char *p = (char *)malloc(n + 1);
    if (!p) return NULL;
    memcpy(p, s, n);
    p[n] = 0;
    return p;
}

char *xw_strdup(const char *s)
{
    return s ? xw_strndup(s, strlen(s)) : NULL;
}

/* 把 ASCII 转小写（元素名/属性名不需要国际化大小写） */
static char *dup_lower(const char *s, size_t n)
{
    char *p = (char *)malloc(n + 1);
    if (!p) return NULL;
    for (size_t i = 0; i < n; i++) p[i] = lower(s[i]);
    p[n] = 0;
    return p;
}

/* ---------------- 实体解码 ---------------- */

struct entity { const char *name; char value; };

static const struct entity g_entities[] = {
    { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' },
    { "apos", '\'' }, { "nbsp", ' ' }, { "copy", 'c' }, { "reg", 'r' },
};

/* 解码 HTML 实体到输出缓冲；返回写入长度 */
size_t xw_decode_entities(const char *src, size_t len, char *dst, size_t cap)
{
    size_t o = 0;
    for (size_t i = 0; i < len && o + 1 < cap; ) {
        if (src[i] == '&') {
            size_t j = i + 1;
            size_t n = 0;
            while (j < len && src[j] != ';' && n < 10) { j++; n++; }
            if (j < len && src[j] == ';' && n > 0) {
                char name[12];
                for (size_t k = 0; k < n; k++) name[k] = lower(src[i + 1 + k]);
                name[n] = 0;

                int matched = 0;
                for (size_t e = 0; e < sizeof g_entities / sizeof g_entities[0]; e++) {
                    if (!strcmp(g_entities[e].name, name)) {
                        dst[o++] = g_entities[e].value;
                        matched = 1;
                        break;
                    }
                }
                if (matched) { i = j + 1; continue; }

                /* 数字实体 &#123; / &#x1F; */
                if (name[0] == '#') {
                    unsigned long code = 0;
                    int ok = 1;
                    size_t k = 1;
                    if (name[1] == 'x' || name[1] == 'X') {
                        k = 2;
                        if (k >= n) ok = 0;
                        for (; ok && k < n; k++) {
                            char c = name[k];
                            if (c >= '0' && c <= '9') code = code * 16 + (unsigned)(c - '0');
                            else if (c >= 'a' && c <= 'f') code = code * 16 + (unsigned)(c - 'a' + 10);
                            else ok = 0;
                        }
                    } else {
                        for (; ok && k < n; k++) {
                            char c = name[k];
                            if (c >= '0' && c <= '9') code = code * 10 + (unsigned)(c - '0');
                            else ok = 0;
                        }
                    }
                    if (ok && code && code < 0x80) {
                        dst[o++] = (char)code;
                        i = j + 1;
                        continue;
                    }
                }
            }
        }
        dst[o++] = src[i++];
    }
    return o;
}

/* ---------------- Tokenizer ---------------- */

/* 跳到下一个 '<'，把中间内容作为文本 token 提交 */
static size_t flush_text(const char *html, size_t len, size_t start, size_t end,
                         void *ctx, xw_tok_cb cb, int *stop)
{
    if (end <= start) return end;
    xw_token tok;
    memset(&tok, 0, sizeof tok);
    tok.type = XW_TOK_TEXT;
    tok.text = (char *)html + start;
    tok.text_len = end - start;
    int rc = cb(ctx, &tok);
    if (rc < 0) *stop = 1;
    return end;
}

/* 解析开始标签：<name attr="v" attr2='v2' attr3=bare> 或 <name/> */
static void parse_open_tag(const char *html, size_t len, size_t *pos,
                           xw_token *tok, xw_attr **attrs_out)
{
    size_t i = *pos;                 /* 指向 '<' */
    i++;                             /* 跳过 '<' */
    size_t name_start = i;
    while (i < len && !is_space(html[i]) && html[i] != '>' && html[i] != '/') i++;
    size_t name_len = i - name_start;

    tok->type = XW_TOK_OPEN;
    tok->name = dup_lower(html + name_start, name_len);

    xw_attr *head = NULL, *tail = NULL;

    while (i < len) {
        while (i < len && is_space(html[i])) i++;
        if (i >= len) break;
        if (html[i] == '>') { i++; break; }
        if (html[i] == '/') {
            tok->self_closing = 1;
            i++;
            if (i < len && html[i] == '>') { i++; break; }
            continue;
        }
        if (!is_alpha(html[i]) && html[i] != '_' && html[i] != '-' && html[i] != ':') {
            /* 无法识别的字节：跳过，保证不会卡死 */
            i++;
            continue;
        }

        size_t an = i;
        while (i < len && !is_space(html[i]) && html[i] != '=' && html[i] != '>') i++;
        size_t alen = i - an;
        xw_attr *a = (xw_attr *)calloc(1, sizeof *a);
        if (!a) break;
        a->name = dup_lower(html + an, alen);

        while (i < len && is_space(html[i])) i++;
        if (i < len && html[i] == '=') {
            i++;
            while (i < len && is_space(html[i])) i++;
            if (i < len && (html[i] == '"' || html[i] == '\'')) {
                char q = html[i++];
                size_t vs = i;
                while (i < len && html[i] != q) i++;
                size_t vl = i - vs;
                if (i < len) i++;              /* 跳过收引号 */
                /* 属性值里的实体也要解码 */
                char *buf = (char *)malloc(vl + 1);
                if (buf) {
                    size_t dl = xw_decode_entities(html + vs, vl, buf, vl + 1);
                    buf[dl] = 0;
                    a->value = buf;
                }
            } else {
                size_t vs = i;
                while (i < len && !is_space(html[i]) && html[i] != '>') i++;
                a->value = xw_strndup(html + vs, i - vs);
                if (i < len && html[i] != '>') {
                    /* 无引号属性后面允许紧跟 '/' */
                }
            }
        } else {
            a->value = xw_strdup("");
        }

        if (!tail) { head = tail = a; }
        else { tail->next = a; tail = a; }
    }

    *attrs_out = head;
    *pos = i;
}

/* 解析 </name> */
static void parse_close_tag(const char *html, size_t len, size_t *pos, xw_token *tok)
{
    size_t i = *pos;
    i++;        /* '<' */
    i++;        /* '/' */
    while (i < len && is_space(html[i])) i++;
    size_t ns = i;
    while (i < len && html[i] != '>' && !is_space(html[i])) i++;
    size_t nl = i - ns;
    while (i < len && html[i] != '>') i++;
    if (i < len) i++;

    tok->type = XW_TOK_CLOSE;
    tok->name = dup_lower(html + ns, nl);
    *pos = i;
}

/* script/style 内部：跳过直到 </script> 或 </style> */
/* script/style 内部：跳到 "</endtag"，返回 '<' 的位置
 *
 * 注意 html[i+1] 只有在 i+1 < len 时才可读，否则会越界读到字符串外的内存，
 * 导致"永远找不到结束标签"，把后面的整篇文档都吞进 style 元素。 */
static size_t skip_raw_text(const char *html, size_t len, size_t start,
                            const char *endtag)
{
    size_t el = strlen(endtag);
    for (size_t i = start; i + 2 < len; i++) {
        if (html[i] != '<') continue;
        if (html[i + 1] != '/') continue;

        size_t k = 0;
        while (k < el && (i + 2 + k) < len &&
               lower(html[i + 2 + k]) == endtag[k]) k++;
        if (k != el) continue;

        /* 结束标签名之后必须是 '>' 或空白，避免 </styleX> 被误判 */
        size_t j = i + 2 + el;
        if (j >= len) return i;
        if (html[j] == '>' || html[j] == ' ' || html[j] == '\t' ||
            html[j] == '\n' || html[j] == '\r')
            return i;
    }
    return len;
}

int xw_tokenize(const char *html, size_t len, void *ctx, xw_tok_cb cb)
{
    if (!html) return -1;

    size_t i = 0;
    size_t text_start = 0;
    int stop = 0;

    while (i < len && !stop) {
        if (html[i] != '<') { i++; continue; }

        /* 到 '<' 之前的都是文本 */
        if (i > text_start) {
            flush_text(html, len, text_start, i, ctx, cb, &stop);
            if (stop) break;
        }

        /* 注释 <!-- ... --> */
        if (i + 3 < len && html[i + 1] == '!' && html[i + 2] == '-' && html[i + 3] == '-') {
            size_t j = i + 4;
            while (j + 2 < len && !(html[j] == '-' && html[j + 1] == '-' && html[j + 2] == '>')) j++;
            xw_token tok;
            memset(&tok, 0, sizeof tok);
            tok.type = XW_TOK_COMMENT;
            tok.text = (char *)html + i + 4;
            tok.text_len = (j > i + 4) ? (j - i - 4) : 0;
            if (cb(ctx, &tok) < 0) break;
            i = (j + 2 < len) ? j + 3 : len;
            text_start = i;
            continue;
        }

        /* DOCTYPE */
        if (i + 8 < len && lower(html[i + 1]) == 'd' && lower(html[i + 2]) == 'o' &&
            lower(html[i + 3]) == 'c' && lower(html[i + 4]) == 't') {
            size_t j = i;
            while (j < len && html[j] != '>') j++;
            xw_token tok;
            memset(&tok, 0, sizeof tok);
            tok.type = XW_TOK_DOCTYPE;
            if (cb(ctx, &tok) < 0) break;
            i = (j < len) ? j + 1 : len;
            text_start = i;
            continue;
        }

        /* 结束标签 */
        if (i + 1 < len && html[i + 1] == '/') {
            xw_token tok;
            memset(&tok, 0, sizeof tok);
            parse_close_tag(html, len, &i, &tok);
            int rc = cb(ctx, &tok);
            free(tok.name);
            if (rc < 0) break;
            text_start = i;
            continue;
        }

        /* 开始标签 */
        if (i + 1 < len && (is_alpha(html[i + 1]))) {
            xw_token tok;
            memset(&tok, 0, sizeof tok);
            parse_open_tag(html, len, &i, &tok, &tok.attrs);
            int rc = cb(ctx, &tok);

            /* script/style：把内容当原始文本跳过（内部 '<' 不能当标签） */
            if (rc >= 0 && tok.name &&
                (!strcmp(tok.name, "script") || !strcmp(tok.name, "style")) &&
                !tok.self_closing) {
                char endtag[16];
                size_t nl = strlen(tok.name);
                endtag[0] = '/';
                memcpy(endtag + 1, tok.name, nl);
                endtag[nl + 1] = 0;

                /* script/style：内容按原始文本处理，内部的 '<' 不当标签 */
                size_t body_start = i;
                size_t body_end = skip_raw_text(html, len, i, tok.name);
                if (body_end > body_start) {
                    xw_token raw;
                    memset(&raw, 0, sizeof raw);
                    raw.type = XW_TOK_TEXT;
                    raw.text = (char *)html + body_start;
                    raw.text_len = body_end - body_start;
                    (void)cb(ctx, &raw);
                }
                /* body_end 指向 "</style" 的 '<'，把它整段吃掉 */
                i = body_end;
                while (i < len && html[i] != '>') i++;
                if (i < len) i++;
                /* 补一个显式关闭 token：把元素名拷到局部缓冲，
                 * 不能与 tok.name 共用指针（会被下面 free(tok.name) 释放两次） */
                {
                    char close_name[16];
                    size_t cn_l = strlen(tok.name);
                    if (cn_l >= sizeof close_name) cn_l = sizeof close_name - 1;
                    memcpy(close_name, tok.name, cn_l);
                    close_name[cn_l] = 0;

                    xw_token ct;
                    memset(&ct, 0, sizeof ct);
                    ct.type = XW_TOK_CLOSE;
                    ct.name = close_name;      /* 栈上指针，回调不拥有 */
                    (void)cb(ctx, &ct);
                }
            }

            free(tok.name);
            xw_attr *a = tok.attrs;
            while (a) { xw_attr *n = a->next; free(a->name); free(a->value); free(a); a = n; }
            if (rc < 0) break;
            text_start = i;
            continue;
        }

        /* 孤立的 '<'（不是标签）：当普通文本 */
        i++;
    }

    if (!stop && text_start < len) {
        flush_text(html, len, text_start, len, ctx, cb, &stop);
    }
    return 0;
}
