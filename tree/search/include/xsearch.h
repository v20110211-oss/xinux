/* Star Core Search —— 星核搜索
 *
 * 不依赖任何第三方搜索服务：自己抓取、自己解析、自己建索引、自己排序。
 *
 * 架构：
 *   抓取器 → 文本抽取（复用 Star Core 的 tokenizer）→ 分词 → 倒排索引
 *                                                    ↓
 *                                              查询 + BM25 排序
 *
 * 为什么放在本机：
 *   * 隐私：查询词不发给任何第三方
 *   * 可控：索引与排序规则由我们决定
 *   * 教学：整条链路都是可读代码，不是黑盒 API
 */
#ifndef XSEARCH_H
#define XSEARCH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XS_MAX_DOCS      20000     /* 文档上限 */
#define XS_MAX_TERMS     200000    /* 词条上限 */
#define XS_MAX_POSTINGS  2000000   /* 倒排表条目上限 */
#define XS_MAX_QUERY     8         /* 单次查询最多几个词 */
#define XS_RESULT_LIMIT  20

/* 索引中的一篇文档 */
typedef struct {
    int   id;
    char *url;          /* 必须常驻（由调用方保证生命周期） */
    char *title;
    char *snippet;
    int   len;          /* 词数，用于 BM25 的文档长度归一化 */
    float rank_hint;    /* 抓取时的外部权重（域名可信度等） */
} xs_doc_t;

/* 查询结果 */
typedef struct {
    int   doc_id;
    float score;
} xs_hit_t;

/* ---------------- 分词 ---------------- */

/*
 * 中英文混合分词：
 *   * ASCII：按非字母数字切分，转小写
 *   * CJK：按字二分（bigram），无需词典，召回足够
 * 返回写入 out 的词数；out 容量以 slots 计，每词最长 63 字节。
 */
int  xs_tokenize(const char *text, char out[][64], int slots);

/* 是否为停用字（中文虚字 / 英文停用词）；查询侧据此去掉高频噪声 */
int  xs_is_stop_char(const char *term);

/* ---------------- 索引 ---------------- */

typedef struct xs_index xs_index_t;

xs_index_t *xs_index_create(void);
void        xs_index_destroy(xs_index_t *ix);

/* 加入一篇文档；返回文档 id，失败返回 -1 */
int  xs_add_document(xs_index_t *ix, const char *url, const char *title,
                     const char *body, float rank_hint);

uint32_t xs_doc_count(const xs_index_t *ix);
uint32_t xs_term_count(const xs_index_t *ix);

/* ---------------- 查询 ---------------- */

/* BM25 参数（标准取值，可按语料调整） */
typedef struct {
    float k1;
    float b;
} xs_params_t;

xs_params_t xs_default_params(void);

/*
 * 查询：返回命中数（最多 XS_RESULT_LIMIT），结果写进 out。
 * 查询词经过同样分词，多词之间为 AND 的宽松版本（按命中词数加权）。
 */
int xs_query(const xs_index_t *ix, const char *query,
             xs_hit_t *out, int limit, const xs_params_t *params);

/* 取文档（用于渲染结果页） */
const xs_doc_t *xs_doc(const xs_index_t *ix, int doc_id);

/* ---------------- 抓取 ---------------- */

/*
 * 抓取并入库。失败返回负错误码。
 * 说明：实际网络 IO 由平台层注入（Android 的 HttpURLConnection / 内核网络栈），
 * 这里只定义契约，保持引擎本身不绑死某个平台。
 */
typedef int (*xs_fetch_fn)(void *ctx, const char *url, char **out_body, size_t *out_len);

int xs_crawl_one(xs_index_t *ix, xs_fetch_fn fetch, void *ctx, const char *url);

/* 从 HTML 中抽取纯文本与标题（复用 Star Core 的 tokenizer 思路） */
int xs_extract(const char *html, size_t len, char **out_title, char **out_text);

#ifdef __cplusplus
}
#endif
#endif
