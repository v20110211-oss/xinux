/* 星核搜索单元测试 */
#include "xsearch.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int g_pass, g_fail;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; \
    printf("   FAIL %s (%s:%d)\n", #c, __FILE__, __LINE__); } } while (0)

static int fake_fetch(void *ctx, const char *url, char **body, size_t *len)
{
    (void)ctx;
    const char *h = NULL;
    if (strstr(url, "engine"))
        h = "<html><head><title>Star Core 渲染引擎</title></head><body>"
            "<p>自研网页渲染引擎，支持 HTML 解析与盒模型布局。</p>"
            "<script>var x=1;</script></body></html>";
    else if (strstr(url, "search"))
        h = "<html><head><title>星核搜索设计</title></head><body>"
            "<p>倒排索引与 BM25 排序，中文 bigram 分词，本机完成。</p></body></html>";
    else
        h = "<html><head><title>调度器笔记</title></head><body>"
            "<p>CFS 按虚拟运行时间分配 CPU。</p></body></html>";
    *body = strdup(h);
    *len = strlen(h);
    return 0;
}

static void test_tokenizer(void)
{
    char t[128][64];
    int n = xs_tokenize("渲染引擎", t, 128);
    CHECK(n > 0);
    int has_bigram = 0;
    for (int i = 0; i < n; i++) if (!strcmp(t[i], "渲染")) has_bigram = 1;
    CHECK(has_bigram);

    n = xs_tokenize("BM25 Ranking", t, 128);
    CHECK(n >= 2);
    CHECK(!strcmp(t[0], "bm25"));      /* 转小写 */
    CHECK(!strcmp(t[1], "ranking"));

    CHECK(xs_is_stop_char("的"));
    CHECK(xs_is_stop_char("在"));
    CHECK(!xs_is_stop_char("渲染"));
}

static void test_extract(void)
{
    char *title = NULL, *text = NULL;
    const char *html =
        "<html><head><title>标题 X</title><style>p{color:red}</style></head>"
        "<body><!-- 注释 --><p>正文&amp;内容</p><script>bad()</script></body></html>";
    CHECK(xs_extract(html, strlen(html), &title, &text) == 0);
    CHECK(title && !strcmp(title, "标题 X"));
    CHECK(text && strstr(text, "正文"));
    CHECK(text && !strstr(text, "bad()"));      /* script 被剥离 */
    CHECK(text && !strstr(text, "color:red"));  /* style 被剥离 */
    CHECK(text && !strstr(text, "注释"));
    free(title); free(text);
}

static void test_index_query(void)
{
    xs_index_t *ix = xs_index_create();
    CHECK(ix != NULL);
    CHECK(xs_crawl_one(ix, fake_fetch, NULL, "https://a.example/engine") == 0);
    CHECK(xs_crawl_one(ix, fake_fetch, NULL, "https://b.example/search") == 0);
    CHECK(xs_crawl_one(ix, fake_fetch, NULL, "https://c.example/kernel") == 0);
    CHECK(xs_doc_count(ix) == 3);

    xs_hit_t hits[XS_RESULT_LIMIT];

    int n = xs_query(ix, "渲染引擎", hits, 10, NULL);
    CHECK(n == 1);
    if (n == 1) CHECK(strstr(xs_doc(ix, hits[0].doc_id)->url, "engine"));

    n = xs_query(ix, "星核 搜索", hits, 10, NULL);
    CHECK(n >= 1);
    if (n >= 1) CHECK(strstr(xs_doc(ix, hits[0].doc_id)->url, "search"));

    /* 排序：相关文档必须排第一 */
    n = xs_query(ix, "调度器", hits, 10, NULL);
    CHECK(n == 1);
    if (n == 1) CHECK(strstr(xs_doc(ix, hits[0].doc_id)->url, "kernel"));

    /* 噪声抑制：不相关的查询必须 0 命中 */
    n = xs_query(ix, "不存在的词", hits, 10, NULL);
    CHECK(n == 0);

    n = xs_query(ix, "的 在 了", hits, 10, NULL);
    CHECK(n == 0);       /* 全停用字 */

    xs_index_destroy(ix);
}

static void test_empty_and_limits(void)
{
    xs_index_t *ix = xs_index_create();
    xs_hit_t hits[XS_RESULT_LIMIT];
    CHECK(xs_query(ix, "任何词", hits, 10, NULL) == 0);   /* 空索引 */
    CHECK(xs_add_document(ix, "https://x", "t", "b", 1.0f) >= 0);
    CHECK(xs_query(ix, "", hits, 10, NULL) == 0);         /* 空查询 */
    CHECK(xs_doc(ix, 999) == NULL);                        /* 越界 */
    xs_index_destroy(ix);
}

int main(void)
{
    printf("星核搜索单元测试\n================\n");
    test_tokenizer();
    test_extract();
    test_index_query();
    test_empty_and_limits();
    printf("合计: %d 通过, %d 失败\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
