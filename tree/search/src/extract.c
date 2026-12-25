/* Star Core Search —— 网页抽取与抓取
 *
 * 抽取：从 HTML 中拿到 <title> 与可见正文，去掉脚本/样式/标签。
 * 抓取：网络 IO 通过函数指针注入，引擎本身不绑死平台。
 */
#include "xsearch.h"

#include <stdlib.h>
#include <string.h>

/* ---------------- 小工具 ---------------- */

static int is_space(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static char lower_ascii(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

/* 在 [start,end) 内找子串（ASCII 不区分大小写），返回下标或 -1 */
static int find_ci(const char *s, int start, int end, const char *needle)
{
    int nl = (int)strlen(needle);
    if (nl == 0) return start;
    for (int i = start; i + nl <= end; i++) {
        int k = 0;
        while (k < nl && lower_ascii(s[i + k]) == lower_ascii(needle[k])) k++;
        if (k == nl) return i;
    }
    return -1;
}

/* ---------------- 抽取 ---------------- */

/*
 * 简化版 HTML → 文本：
 *   1. 去掉 <!-- --> 注释
 *   2. 去掉 <script>…</script> 与 <style>…</style>
 *   3. 标签替换为空格（保留词边界）
 *   4. 解码常见实体
 *   5. 折叠空白
 */
int xs_extract(const char *html, size_t len, char **out_title, char **out_text)
{
    if (out_title) *out_title = NULL;
    if (out_text) *out_text = NULL;
    if (!html) return -1;

    int n = (int)len;

    /* 1. title */
    if (out_title) {
        int ts = find_ci(html, 0, n, "<title");
        if (ts >= 0) {
            ts += 6;
            while (ts < n && html[ts] != '>') ts++;
            if (ts < n) ts++;
            int te = find_ci(html, ts, n, "</title");
            if (te > ts) {
                int tl = te - ts;
                char *t = (char *)malloc((size_t)tl + 1);
                if (t) {
                    memcpy(t, html + ts, (size_t)tl);
                    t[tl] = 0;
                    /* 去首尾空白 */
                    int a = 0, b = tl - 1;
                    while (a <= b && is_space((unsigned char)t[a])) a++;
                    while (b >= a && is_space((unsigned char)t[b])) b--;
                    t[b - a + 1] = 0;
                    if (a) memmove(t, t + a, (size_t)(b - a + 1) + 1);
                    *out_title = t;
                }
            }
        }
        if (!*out_title) *out_title = strdup("");
    }

    /* 2. 正文 */
    if (!out_text) return 0;

    char *buf = (char *)malloc((size_t)n + 1);
    if (!buf) return -1;
    int o = 0;
    int i = 0;

    while (i < n) {
        /* 注释 */
        if (i + 3 < n && html[i] == '<' && html[i + 1] == '!' &&
            html[i + 2] == '-' && html[i + 3] == '-') {
            int e = find_ci(html, i + 4, n, "-->");
            i = (e < 0) ? n : e + 3;
            continue;
        }
        /* script / style：整段丢弃 */
        if (html[i] == '<') {
            int is_script = 0, skip_end = 0;
            if (find_ci(html, i, (i + 8 < n ? i + 8 : n), "<script") == i) {
                is_script = 1; skip_end = 8;
            } else if (find_ci(html, i, (i + 7 < n ? i + 7 : n), "<style") == i) {
                is_script = 1; skip_end = 6;
            }
            if (is_script) {
                const char *close = skip_end == 8 ? "</script" : "</style";
                int e = find_ci(html, i + skip_end, n, close);
                if (e < 0) { i = n; break; }
                i = e + (int)strlen(close);
                while (i < n && html[i] != '>') i++;
                if (i < n) i++;
                if (o > 0 && o < n && buf[o - 1] != ' ') buf[o++] = ' ';
                continue;
            }
            /* 其它标签：跳到 '>'，换成空格保词边界 */
            while (i < n && html[i] != '>') i++;
            if (i < n) i++;
            if (o > 0 && o < n && buf[o - 1] != ' ') buf[o++] = ' ';
            continue;
        }
        /* 实体 */
        if (html[i] == '&') {
            if (!strncmp(html + i, "&amp;", 5)) { buf[o++] = '&'; i += 5; continue; }
            if (!strncmp(html + i, "&lt;", 4))  { buf[o++] = '<'; i += 4; continue; }
            if (!strncmp(html + i, "&gt;", 4))  { buf[o++] = '>'; i += 4; continue; }
            if (!strncmp(html + i, "&quot;", 6)){ buf[o++] = '"'; i += 6; continue; }
            if (!strncmp(html + i, "&nbsp;", 6)){ buf[o++] = ' '; i += 6; continue; }
        }
        buf[o++] = html[i++];
    }
    buf[o] = 0;

    /* 折叠空白 */
    int w = 0, last_space = 1;
    for (int k = 0; k < o; k++) {
        unsigned char c = (unsigned char)buf[k];
        if (is_space(c)) {
            if (!last_space) { buf[w++] = ' '; last_space = 1; }
        } else {
            buf[w++] = (char)c;
            last_space = 0;
        }
    }
    while (w > 0 && buf[w - 1] == ' ') w--;
    buf[w] = 0;

    *out_text = buf;
    return 0;
}

/* ---------------- 抓取 ---------------- */

/* 从 HTML 里找一个"摘要"：正文前 N 个词 */
static char *make_snippet(const char *text, int max_bytes)
{
    if (!text) return strdup("");
    int n = (int)strlen(text);
    if (n <= max_bytes) return strdup(text);

    int cut = max_bytes;
    /* 不要切在多字节字符中间 */
    while (cut > 0 && ((unsigned char)text[cut] & 0xC0) == 0x80) cut--;
    char *s = (char *)malloc((size_t)cut + 4);
    if (!s) return strdup("");
    memcpy(s, text, (size_t)cut);
    memcpy(s + cut, "...", 4);
    return s;
}

int xs_crawl_one(xs_index_t *ix, xs_fetch_fn fetch, void *ctx, const char *url)
{
    if (!ix || !fetch || !url) return -1;

    char *body = NULL;
    size_t blen = 0;
    int rc = fetch(ctx, url, &body, &blen);
    if (rc != 0 || !body) {
        free(body);
        return -2;
    }

    char *title = NULL, *text = NULL;
    if (xs_extract(body, blen, &title, &text) != 0) {
        free(body);
        return -3;
    }
    free(body);

    int id = xs_add_document(ix, url, title ? title : "", text ? text : "", 1.0f);
    if (id >= 0) {
        /* 补上摘要 */
        xs_doc_t *d = (xs_doc_t *)xs_doc(ix, id);
        if (d) {
            free(d->snippet);
            d->snippet = make_snippet(text, 160);
        }
    }

    free(title);
    free(text);
    return id >= 0 ? 0 : -4;
}
