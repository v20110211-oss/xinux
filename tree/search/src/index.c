/* Star Core Search —— 倒排索引 + BM25 排序
 *
 * 数据结构：
 *   terms   ：词 → (文档数 df, 倒排链表头)
 *   postings：倒排表，每条记录 (doc_id, tf)
 *   docs    ：文档元信息与词数
 *
 * 哈希表用开放寻址，负载因子超 0.7 就翻倍重排；避免链表的额外分配。
 */
#include "xsearch.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct xs_posting {
    int doc_id;
    int tf;
    struct xs_posting *next;
} xs_posting;

typedef struct {
    char    *term;
    int      df;          /* 文档频率 */
    xs_posting *head;
} xs_term;

struct xs_index {
    xs_doc_t  *docs;
    int        ndocs;
    int        cap_docs;

    xs_term   *terms;
    int        nterms;
    int        cap_terms;

    /* 哈希索引：term → terms[] 下标，开放寻址 */
    int       *slots;
    int        nslots;

    /* 全局统计 */
    long long  total_len;      /* 所有文档词数之和 */
    int        total_postings;
};

/* 停用字判定（查询侧过滤用） */
int xs_is_stop_char(const char *term);

/* ---------------- 哈希 ---------------- */

static uint32_t hash_str(const char *s)
{
    uint32_t h = 2166136261u;
    while (*s) {
        h ^= (unsigned char)*s++;
        h *= 16777619u;
    }
    return h;
}

static int slots_next_pow2(int n)
{
    int p = 16;
    while (p < n) p <<= 1;
    return p;
}

static int terms_grow(xs_index_t *ix)
{
    int ncap = ix->cap_terms ? ix->cap_terms * 2 : 4096;
    if (ncap > XS_MAX_TERMS) ncap = XS_MAX_TERMS;
    if (ncap <= ix->cap_terms) return -1;

    xs_term *nt = (xs_term *)realloc(ix->terms, (size_t)ncap * sizeof(xs_term));
    if (!nt) return -1;
    ix->terms = nt;
    ix->cap_terms = ncap;
    return 0;
}

/* 重建哈希表（词表变化后调用） */
static int rehash(xs_index_t *ix)
{
    int want = slots_next_pow2(ix->nterms * 2 + 16);
    int *ns = (int *)malloc((size_t)want * sizeof(int));
    if (!ns) return -1;
    for (int i = 0; i < want; i++) ns[i] = -1;

    for (int i = 0; i < ix->nterms; i++) {
        uint32_t h = hash_str(ix->terms[i].term) & (uint32_t)(want - 1);
        while (ns[h] != -1) h = (h + 1) & (uint32_t)(want - 1);
        ns[h] = i;
    }

    free(ix->slots);
    ix->slots = ns;
    ix->nslots = want;
    return 0;
}

/* 查找词下标的内部函数 */
static int term_find(const xs_index_t *ix, const char *term)
{
    if (!ix->nslots) return -1;
    uint32_t h = hash_str(term) & (uint32_t)(ix->nslots - 1);
    while (ix->slots[h] != -1) {
        if (!strcmp(ix->terms[ix->slots[h]].term, term)) return ix->slots[h];
        h = (h + 1) & (uint32_t)(ix->nslots - 1);
    }
    return -1;
}

/* 取得或创建词项 */
static int term_get_or_create(xs_index_t *ix, const char *term)
{
    int idx = term_find(ix, term);
    if (idx >= 0) return idx;

    if (ix->nterms >= ix->cap_terms) {
        if (terms_grow(ix) < 0) return -1;
    }
    if (ix->nterms >= XS_MAX_TERMS) return -1;

    char *copy = strdup(term);
    if (!copy) return -1;

    idx = ix->nterms++;
    ix->terms[idx].term = copy;
    ix->terms[idx].df = 0;
    ix->terms[idx].head = NULL;

    /* 每翻倍一次重建哈希 */
    if (ix->nterms * 2 >= ix->nslots) {
        if (rehash(ix) < 0) return -1;
    } else {
        uint32_t h = hash_str(term) & (uint32_t)(ix->nslots - 1);
        while (ix->slots[h] != -1) h = (h + 1) & (uint32_t)(ix->nslots - 1);
        ix->slots[h] = idx;
    }
    return idx;
}

/* ---------------- 生命周期 ---------------- */

xs_index_t *xs_index_create(void)
{
    xs_index_t *ix = (xs_index_t *)calloc(1, sizeof *ix);
    if (!ix) return NULL;
    if (rehash(ix) < 0) { free(ix); return NULL; }
    return ix;
}

void xs_index_destroy(xs_index_t *ix)
{
    if (!ix) return;
    for (int i = 0; i < ix->ndocs; i++) {
        free(ix->docs[i].url);
        free(ix->docs[i].title);
        free(ix->docs[i].snippet);
    }
    free(ix->docs);
    for (int i = 0; i < ix->nterms; i++) {
        xs_posting *p = ix->terms[i].head;
        while (p) {
            xs_posting *n = p->next;
            free(p);
            p = n;
        }
        free(ix->terms[i].term);
    }
    free(ix->terms);
    free(ix->slots);
    free(ix);
}

/* ---------------- 建索引 ---------------- */

int xs_add_document(xs_index_t *ix, const char *url, const char *title,
                    const char *body, float rank_hint)
{
    if (!ix || !url) return -1;
    if (ix->ndocs >= XS_MAX_DOCS) return -1;

    if (ix->ndocs >= ix->cap_docs) {
        int ncap = ix->cap_docs ? ix->cap_docs * 2 : 256;
        xs_doc_t *nd = (xs_doc_t *)realloc(ix->docs, (size_t)ncap * sizeof(xs_doc_t));
        if (!nd) return -1;
        ix->docs = nd;
        ix->cap_docs = ncap;
    }

    int id = ix->ndocs++;
    xs_doc_t *d = &ix->docs[id];
    memset(d, 0, sizeof *d);
    d->id = id;
    d->url = strdup(url);
    d->title = strdup(title ? title : "");
    d->snippet = strdup("");
    d->rank_hint = rank_hint;

    /* 标题加权：重复加入一次，使标题词 tf 更高 */
    static char terms[4096][64];
    int nt = xs_tokenize(body ? body : "", terms, 4096);
    int tt = xs_tokenize(title ? title : "", terms + (nt < 4096 ? nt : 0),
                         nt < 4096 ? 4096 - nt : 0);
    int total = nt + tt;

    /* 标题再补一遍，权重 ×2 */
    int extra = xs_tokenize(title ? title : "",
                            terms + (total < 4096 ? total : 0),
                            total < 4096 ? 4096 - total : 0);
    total += extra;

    d->len = total;
    ix->total_len += total;

    /* 逐词写入倒排；同一文档同一词只保留一条 posting，累加 tf */
    for (int i = 0; i < total; i++) {
        if (ix->total_postings >= XS_MAX_POSTINGS) break;
        int ti = term_get_or_create(ix, terms[i]);
        if (ti < 0) continue;

        xs_term *t = &ix->terms[ti];
        xs_posting *p = t->head;
        int found = 0;
        while (p) {
            if (p->doc_id == id) { p->tf++; found = 1; break; }
            p = p->next;
        }
        if (!found) {
            xs_posting *np = (xs_posting *)calloc(1, sizeof *np);
            if (!np) continue;
            np->doc_id = id;
            np->tf = 1;
            np->next = t->head;
            t->head = np;
            t->df++;
            ix->total_postings++;
        }
    }

    return id;
}

uint32_t xs_doc_count(const xs_index_t *ix) { return ix ? (uint32_t)ix->ndocs : 0; }
uint32_t xs_term_count(const xs_index_t *ix) { return ix ? (uint32_t)ix->nterms : 0; }

/* ---------------- BM25 查询 ---------------- */

xs_params_t xs_default_params(void)
{
    xs_params_t p;
    p.k1 = 1.2f;
    p.b = 0.75f;
    return p;
}

int xs_query(const xs_index_t *ix, const char *query,
             xs_hit_t *out, int limit, const xs_params_t *params)
{
    if (!ix || !query || !out || limit <= 0) return 0;

    xs_params_t prm = params ? *params : xs_default_params();
    double avgdl = ix->ndocs ? (double)ix->total_len / (double)ix->ndocs : 1.0;
    if (avgdl < 1.0) avgdl = 1.0;

    static char raw[256][64];
    int nraw = xs_tokenize(query, raw, 256);
    if (nraw == 0) return 0;

    /*
     * 查询侧筛选：
     *   1. 去掉停用单字（"的""在""不"…）——它们会让任意查询都命中噪声
     *   2. 若某个单字被某个 bigram 包含，只保留 bigram（更精确）
     * 索引侧不做这些过滤，这样短语仍然能被完整匹配。
     */
    static char qt[256][64];
    int nq = 0;
    for (int i = 0; i < nraw && nq < 256; i++) {
        const char *w = raw[i];
        if (xs_is_stop_char(w)) continue;

        size_t wl = strlen(w);
        if (wl <= 3) {          /* 单字节/单字：看是否被某个 bigram 包含 */
            int covered = 0;
            for (int j = 0; j < nraw; j++) {
                size_t jl = strlen(raw[j]);
                if (jl > wl && strstr(raw[j], w)) { covered = 1; break; }
            }
            if (covered) continue;
        }
        strcpy(qt[nq++], w);
    }
    if (nq == 0) return 0;

    /* 每个文档的累计得分 */
    double *score = (double *)calloc((size_t)ix->ndocs, sizeof(double));
    int    *hits  = (int *)calloc((size_t)ix->ndocs, sizeof(int));
    if (!score || !hits) { free(score); free(hits); return 0; }

    int distinct = 0;
    char seen[256][64];
    int nseen = 0;

    for (int qi = 0; qi < nq; qi++) {
        /* 同一个查询词只算一次 */
        int dup = 0;
        for (int k = 0; k < nseen; k++)
            if (!strcmp(seen[k], qt[qi])) { dup = 1; break; }
        if (dup) continue;
        if (nseen < 256) { strcpy(seen[nseen++], qt[qi]); }
        distinct++;

        int ti = term_find(ix, qt[qi]);
        if (ti < 0) continue;

        const xs_term *t = &ix->terms[ti];
        double idf = log(1.0 + ((double)ix->ndocs - t->df + 0.5) / (t->df + 0.5));

        for (const xs_posting *p = t->head; p; p = p->next) {
            double dl = (double)ix->docs[p->doc_id].len;
            double tf = (double)p->tf;
            double denom = tf + prm.k1 * (1.0 - prm.b + prm.b * dl / avgdl);
            double s = idf * (tf * (prm.k1 + 1.0)) / (denom > 0 ? denom : 1.0);

            /* 外部权重：可信域名略加分 */
            s += ix->docs[p->doc_id].rank_hint * 0.01;

            score[p->doc_id] += s;
            hits[p->doc_id]++;
        }
    }

    /*
     * 命中率门槛：一个文档必须命中至少一半的查询词才算相关。
     * 否则像"不存在的词"这种查询会因为个别单字匹配而返回噪声结果。
     */
    int need = (distinct + 1) / 2;
    if (need < 1) need = 1;

    /* 排序：命中词数优先，其次 BM25 分数 */
    int n = 0;
    xs_hit_t best[XS_RESULT_LIMIT];
    for (int i = 0; i < ix->ndocs; i++) {
        if (hits[i] < need) continue;
        xs_hit_t h;
        h.doc_id = i;
        h.score = (float)score[i];

        if (n < limit && n < XS_RESULT_LIMIT) {
            best[n++] = h;
        } else if (n > 0) {
            /* 找当前最低分替换 */
            int worst = 0;
            for (int k = 1; k < n; k++)
                if (best[k].score < best[worst].score) worst = k;
            if (h.score > best[worst].score) best[worst] = h;
        }
    }

    /* 插入排序（n 很小） */
    for (int i = 1; i < n; i++) {
        xs_hit_t key = best[i];
        int j = i - 1;
        while (j >= 0 && best[j].score < key.score) {
            best[j + 1] = best[j];
            j--;
        }
        best[j + 1] = key;
    }

    for (int i = 0; i < n; i++) out[i] = best[i];

    free(score);
    free(hits);
    return n;
}

const xs_doc_t *xs_doc(const xs_index_t *ix, int doc_id)
{
    if (!ix || doc_id < 0 || doc_id >= ix->ndocs) return NULL;
    return &ix->docs[doc_id];
}
