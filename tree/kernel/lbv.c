/* XLBV —— 行式启动验证实现
 *
 * 清单是纯文本；每行是一个组件的完整描述，行与行通过 prev 摘要构成链。
 * 任何解析错误都让整单失败：绝不"跳过坏行继续验证"。
 */
#pragma GCC optimize ("O0")
#include <xinux/lbv.h>
#include <xinux/sha384.h>
#include <xinux/log.h>

/* ---------------- 小工具 ---------------- */

static int ceq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static usize clen(const char *s)
{
    usize n = 0;
    while (s[n]) n++;
    return n;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* 解析 "sha384:hex" 形式，返回 0 成功 */
static int parse_hexval(const char *v, const char *prefix, u8 *out, u32 outlen)
{
    usize pl = clen(prefix);
    for (usize i = 0; i < pl; i++) if (v[i] != prefix[i]) return -1;
    v += pl;
    for (u32 i = 0; i < outlen; i++) {
        int h = hexval(v[i * 2]);
        int l = hexval(v[i * 2 + 1]);
        if (h < 0 || l < 0) return -1;
        out[i] = (u8)((h << 4) | l);
    }
    return 0;
}

static u64 parse_u64(const char *v, int *ok)
{
    u64 x = 0;
    *ok = 0;
    if (v[0] == '0' && (v[1] == 'x' || v[1] == 'X')) {
        v += 2;
        if (!*v) return 0;
        for (; *v; v++) {
            int h = hexval(*v);
            if (h < 0) return 0;
            x = x * 16 + (u64)h;
        }
        *ok = 1;
        return x;
    }
    if (!*v) return 0;
    for (; *v; v++) {
        if (*v < '0' || *v > '9') return 0;
        x = x * 10 + (u64)(*v - '0');
    }
    *ok = 1;
    return x;
}

static u8 parse_u8(const char *v, int *ok)
{
    u64 x = parse_u64(v, ok);
    if (!*ok || x > 255) { *ok = 0; return 0; }
    return (u8)x;
}

/* ---------------- 解析 ---------------- */

/*
 * 清单结构：每个组件在一行内，字段以空格分隔，形如
 *   LINE id=core ... level=3
 * 以 LINE 开头的行开启新记录；其余 KEY=VALUE 追加到当前记录。
 */
/* 取一个以空白分隔的 token；不含 NUL 终止，长度由 out_len 返回 */
/*
 * 解析启动清单。
 * 语法：每行 "LINE key=value key=value ..."；# 与空行忽略；VERSION 行忽略。
 * 任何不认识的键、缺字段、值格式错误都让整单失败——不跳行继续。
 */
/*
 * 逐字符扫描状态机。
 * 每个 KEY=VALUE 在自己的临时缓冲里写成 NUL 结尾的字符串，避免任何越界比较。
 */
#define XLBV_KV_MAX 8

xstatus_t xlbv_parse(const char *text, u32 len, xlbv_line_t *out, u32 max, u32 *count)
{
    if (!text || !out || !count) return XE_INVAL;
    if (len == 0 || len > XLBV_MAX_TEXT) return XE_RANGE;
    *count = 0;

    u32 pos = 0;
    xlbv_line_t *cur = NULL;

    while (pos < len) {
        if (text[pos] == '\n' || text[pos] == '\r' || text[pos] == ' ' || text[pos] == '\t') {
            pos++;
            continue;
        }

        /* 只跳过行首的关键字（LINE），其余词必须在原位解析 */
        if (text[pos] == 'L' && pos + 4 <= len && text[pos+1] == 'I' &&
            text[pos+2] == 'N' && text[pos+3] == 'E') {
            if (*count >= max) return XE_QUOTA;
            cur = &out[*count];
            for (usize k = 0; k < sizeof *cur; k++) ((u8 *)cur)[k] = 0;
            (*count)++;
            pos += 4;
            continue;
        }
        if (!cur) return XE_INVAL;

        /* 这里 pos 处于一个 KEY=VALUE 词的首字符 */
        char key[16];
        u32 kl = 0;
        while (pos < len && text[pos] != '=' && text[pos] != ' ' && text[pos] != '\n') {
            if (kl + 1 < sizeof key) key[kl++] = text[pos];
            pos++;
        }
        key[kl] = 0;
        if (pos >= len || text[pos] != '=') return XE_INVAL;
        pos++;

        char val[64];
        u32 vl = 0;
        while (pos < len && text[pos] != ' ' && text[pos] != '\n' && text[pos] != '\r') {
            if (vl + 1 < sizeof val) val[vl++] = text[pos];
            pos++;
        }
        val[vl] = 0;
        if (!kl || !vl) return XE_INVAL;

        int ok = 1;

        if (key[0] == 'i' && key[1] == 'd' && key[2] == 0) {
            if (vl >= sizeof cur->id) return XE_INVAL;
            for (u32 k = 0; k < vl; k++) cur->id[k] = val[k];
            cur->id[vl] = 0;
        } else if (key[0] == 'c' && key[1] == 'o' && key[2] == 'm') {
            if (vl >= sizeof cur->component) return XE_INVAL;
            for (u32 k = 0; k <= vl; k++) cur->component[k] = val[k];
        } else if (key[0] == 'v' && key[1] == 'e') {
            if (vl >= sizeof cur->version) return XE_INVAL;
            for (u32 k = 0; k <= vl; k++) cur->version[k] = val[k];
        } else if (key[0] == 'a' && key[1] == 'l') {
            if (vl >= sizeof cur->alg) return XE_INVAL;
            for (u32 k = 0; k <= vl; k++) cur->alg[k] = val[k];
        } else if (key[0] == 'l' && key[1] == 'o') {
            cur->load = parse_u64(val, &ok);
            if (!ok) return XE_INVAL;
        } else if (key[0] == 'l' && key[1] == 'e' && key[2] == 'n' && key[3] == 0) {
            cur->len = parse_u64(val, &ok);
            if (!ok) return XE_INVAL;
        } else if (key[0] == 'l' && key[1] == 'e' && key[2] == 'v') {
            cur->level = parse_u8(val, &ok);
            if (!ok) return XE_INVAL;
        } else if (key[0] == 'd' && key[1] == 'i') {
            if (parse_hexval(val, "sha384:", cur->digest, 48)) return XE_INVAL;
        } else if (key[0] == 's' && key[1] == 'i') {
            if (parse_hexval(val, "hmac-sha384:", cur->sign, 48)) return XE_INVAL;
        } else if (key[0] == 'p' && key[1] == 'r') {
            if (vl != 32) return XE_INVAL;
            for (u32 k = 0; k < 16; k++) {
                int h = hexval(val[k * 2]);
                int l2 = hexval(val[k * 2 + 1]);
                if (h < 0 || l2 < 0) return XE_INVAL;
                cur->prev[k] = (u8)((h << 4) | l2);
            }
        } else if ((key[0] == 'd' && key[1] == 'e') || (key[0] == 'p' && key[1] == 'o')) {
            /* deps / profile：预留键，允许但忽略 */
        } else {
            return XE_INVAL;               /* 未知键：整单失败 */
        }
    }

    if (*count == 0) return XE_INVAL;
    for (u32 i = 0; i < *count; i++)
        if (!out[i].id[0] || !out[i].component[0]) return XE_INVAL;
    return XOK;
}

/* ---------------- 摘要与验证 ---------------- */

xstatus_t xlbv_digest_line(const xlbv_line_t *l, const u8 *data, u64 len, u8 out[48])
{
    if (!l || !out) return XE_INVAL;
    if (!ceq(l->alg, "sha384")) return XE_NOSYS;   /* 未知算法不得降级放行 */
    if (len && !data) return XE_INVAL;
    xsha384(data, (usize)len, out);
    return XOK;
}

static int digest_eq(const u8 *a, const u8 *b) { return __builtin_memcmp(a, b, 48) == 0; }

const char *xlbv_result_name(xlbv_result_t r)
{
    switch (r) {
    case XLBV_OK:        return "OK";
    case XLBV_E_PARSE:   return "解析失败";
    case XLBV_E_DIGEST:  return "摘要不符";
    case XLBV_E_SIGN:    return "签名不符";
    case XLBV_E_CHAIN:   return "行链断裂";
    case XLBV_E_LOAD:    return "装载范围越界";
    case XLBV_E_LEVEL:   return "安全等级非法";
    default:             return "未知";
    }
}

xlbv_result_t xlbv_verify(const xlbv_line_t *lines, u32 count, const u8 *key, u32 klen,
                          const u8 *image_base, u64 image_span)
{
    if (!lines || !count) return XLBV_E_PARSE;

    /* 1. 逐行摘要 */
    for (u32 i = 0; i < count; i++) {
        const xlbv_line_t *l = &lines[i];
        if (!ceq(l->alg, "sha384")) return XLBV_E_PARSE;
        if (l->len && !image_base) return XLBV_E_LOAD;
        const u8 *data = image_base ? image_base + l->load : NULL;
        u8 dg[48];
        if (xlbv_digest_line(l, data, l->len, dg) != XOK) return XLBV_E_DIGEST;
        if (!digest_eq(dg, l->digest)) return XLBV_E_DIGEST;
    }

    /* 2. 逐行签名（HMAC 覆盖 component+version+digest） */
    for (u32 i = 0; i < count; i++) {
        const xlbv_line_t *l = &lines[i];
        u8 msg[32 + 16 + 48];
        u32 n = 0;
        for (u32 k = 0; l->component[k] && n < sizeof msg; k++) msg[n++] = (u8)l->component[k];
        for (u32 k = 0; l->version[k] && n < sizeof msg; k++) msg[n++] = (u8)l->version[k];
        for (u32 k = 0; k < 48; k++) msg[n++] = l->digest[k];
        u8 mac[48];
        xhmac_sha384(key, klen, msg, n, mac);
        if (!digest_eq(mac, l->sign)) return XLBV_E_SIGN;
    }

    /* 3. 行链 */
    for (u32 i = 0; i < count; i++) {
        for (u32 k = 0; k < 16; k++) {
            if (i == 0) {
                if (lines[i].prev[k]) return XLBV_E_CHAIN;
            } else if (lines[i].prev[k] != lines[i - 1].digest[k]) {
                return XLBV_E_CHAIN;
            }
        }
    }

    /* 4. 装载范围 */
    if (image_base) {
        for (u32 i = 0; i < count; i++) {
            if (lines[i].load + lines[i].len > image_span) return XLBV_E_LOAD;
        }
    }

    /* 5. 安全等级（0..3） */
    for (u32 i = 0; i < count; i++)
        if (lines[i].level > 3) return XLBV_E_LEVEL;

    return XLBV_OK;
}
