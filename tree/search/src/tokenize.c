/* Star Core Search —— 分词器
 *
 * 中英文混合，不依赖词典：
 *   * ASCII 词：连续的字母/数字，转小写
 *   * CJK 字：按相邻两字切 bigram（"搜索引" → "搜索" "索引"）
 *     bigram 的好处是无需分词词典，中文召回率已经足够；
 *     代价是索引偏大，本机场景可接受。
 */
#include "xsearch.h"

#include <stdlib.h>
#include <string.h>

static int is_ascii_word(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '+' || c == '#';
}

static char lower_ascii(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

/* 读一个 UTF-8 码点，返回字节数（非法序列按 1 字节处理） */
static int utf8_decode(const unsigned char *s, int avail, uint32_t *cp)
{
    if (avail <= 0) return 0;
    unsigned char c = s[0];
    if (c < 0x80) { *cp = c; return 1; }
    if ((c & 0xE0) == 0xC0 && avail >= 2) {
        *cp = (uint32_t)((c & 0x1F) << 6) | (s[1] & 0x3F);
        return 2;
    }
    if ((c & 0xF0) == 0xE0 && avail >= 3) {
        *cp = (uint32_t)((c & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) |
              (s[2] & 0x3F);
        return 3;
    }
    if ((c & 0xF8) == 0xF0 && avail >= 4) {
        *cp = (uint32_t)((c & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
              ((uint32_t)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        return 4;
    }
    *cp = c;
    return 1;
}

static int is_cjk(uint32_t cp)
{
    return (cp >= 0x4E00 && cp <= 0x9FFF) ||    /* 常用汉字 */
           (cp >= 0x3400 && cp <= 0x4DBF) ||    /* 扩展 A */
           (cp >= 0x3040 && cp <= 0x30FF) ||    /* 日文假名 */
           (cp >= 0xAC00 && cp <= 0xD7AF);      /* 韩文 */
}

int xs_tokenize(const char *text, char out[][64], int slots)
{
    if (!text || !out || slots <= 0) return 0;

    const unsigned char *p = (const unsigned char *)text;
    int n = (int)strlen(text);
    int count = 0;
    int i = 0;

    /* 上一个 CJK 码点的字节，用于拼 bigram */
    unsigned char prev_cjk[4];
    int prev_cjk_len = 0;

    while (i < n && count < slots) {
        unsigned char c = p[i];

        if (is_ascii_word(c)) {
            char buf[64];
            int k = 0;
            while (i < n && is_ascii_word(p[i]) && k < 63) {
                buf[k++] = lower_ascii((char)p[i]);
                i++;
            }
            buf[k] = 0;
            if (k >= 1) {
                memcpy(out[count], buf, (size_t)k + 1);
                count++;
            }
            prev_cjk_len = 0;
            continue;
        }

        uint32_t cp;
        int adv = utf8_decode(p + i, n - i, &cp);
        if (adv <= 0) { i++; continue; }

        if (is_cjk(cp)) {
            if (prev_cjk_len > 0 && count < slots) {
                /* 前一个字 + 本字 = bigram */
                int len = prev_cjk_len + adv;
                if (len <= 63) {
                    memcpy(out[count], prev_cjk, (size_t)prev_cjk_len);
                    memcpy(out[count] + prev_cjk_len, p + i, (size_t)adv);
                    out[count][len] = 0;
                    count++;
                }
            }
            /* 单字也入索引：查询单字时能命中 */
            if (adv <= 63 && count < slots) {
                memcpy(out[count], p + i, (size_t)adv);
                out[count][adv] = 0;
                count++;
            }
            memcpy(prev_cjk, p + i, (size_t)adv);
            prev_cjk_len = adv;
        } else {
            prev_cjk_len = 0;
        }
        i += adv;
    }
    return count;
}

/* ---------------- 停用字与查询过滤 ---------------- */

/*
 * 中文虚字停用表：这些单字出现频率极高，单独入索引会让
 * "不存在的词" 之类的查询靠"的""在"命中噪声结果。
 * 只在**查询侧**过滤，索引侧仍保留（保留才能做短语匹配）。
 */
int xs_is_stop_char(const char *term)
{
    if (!term || !term[0]) return 1;
    /* 单字节 ASCII 里的常见停用词 */
    if (term[1] == 0) {
        const char *stops = "a the of to and or in on at is it be as";
        (void)stops;
        return 0;
    }
    static const char *const single_stops[] = {
        "的","在","了","是","我","有","和","就","不","人","都","一","上","也",
        "很","到","说","要","去","你","会","着","没","看","好","自","这","那",
        "与","及","或","而","但","被","把","给","从","向","于","为","以","之",
        NULL
    };
    /* 只判断"单字"（UTF-8 三字节汉字） */
    int bytes = 0;
    while (term[bytes]) bytes++;
    if (bytes <= 3) {
        for (int i = 0; single_stops[i]; i++)
            if (!strcmp(term, single_stops[i])) return 1;
    }
    return 0;
}
