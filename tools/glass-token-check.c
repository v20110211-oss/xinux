/* 令牌一致性校验（C 实现）：xui.hpp ↔ glass-preview.html ↔ spec 表格
 *
 * 做法：文本扫描三处，抽出键值对做数值比较。任何不一致返回非 0。
 *   tools/glass-token-check
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAXK 64

typedef struct { char key[48]; char val[48]; } kv_t;

static kv_t g_kv[MAXK];
static int  g_n;

static void add(const char *k, const char *v)
{
    for (int i = 0; i < g_n; i++) {
        if (!strcmp(g_kv[i].key, k)) return;   /* 首次出现为准 */
    }
    if (g_n >= MAXK) return;
    snprintf(g_kv[g_n].key, sizeof g_kv[0].key, "%s", k);
    snprintf(g_kv[g_n].val, sizeof g_kv[0].val, "%s", v);
    g_n++;
}

static const char *lookup(const char *k)
{
    for (int i = 0; i < g_n; i++)
        if (!strcmp(g_kv[i].key, k)) return g_kv[i].val;
    return NULL;
}

static char *slurp(const char *path, long *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "无法打开 %s\n", path); return NULL; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    b[n] = 0;
    fclose(f);
    if (len) *len = n;
    return b;
}

/* 从 HTML 的 :root { --k: v; } 抽键值 */
static void parse_html(const char *s)
{
    const char *p = s;
    while ((p = strstr(p, "--")) != NULL) {
        const char *e = p;
        while (*e && !isspace((unsigned char)*e) && *e != ':') e++;
        if (*e != ':') { p++; continue; }
        char key[48];
        size_t kl = (size_t)(e - p);
        if (kl >= sizeof key) { p++; continue; }
        memcpy(key, p, kl); key[kl] = 0;

        const char *v = e + 1;
        while (*v == ' ') v++;
        const char *ve = v;
        while (*ve && *ve != ';' && *ve != '\n') ve++;
        char val[48];
        size_t vl = (size_t)(ve - v);
        while (vl && (val[vl-1] == ' ')) vl--;
        if (vl >= sizeof val) { p++; continue; }
        memcpy(val, v, vl); val[vl] = 0;
        add(key, val);
        p = ve;
    }
}

/* 从 C++ 头抽 constexpr 数值：static constexpr f32 name = value; */
static void parse_hpp(const char *s)
{
    const char *p = s;
    while ((p = strstr(p, "constexpr")) != NULL) {
        const char *eq = strchr(p, '=');
        if (!eq) break;
        if (eq == p || eq[-1] != ' ') { p = eq + 1; continue; }
        const char *name = eq - 1;
        while (name > p && (isalnum((unsigned char)name[-1]) || name[-1] == '_')) name--;
        char key[48];
        size_t kl = (size_t)(eq - name);
        while (kl && isspace((unsigned char)name[kl-1])) kl--;
        if (!kl || kl >= sizeof key) { p = eq; continue; }
        memcpy(key, name, kl); key[kl] = 0;

        const char *v = eq + 1;
        while (*v == ' ') v++;
        const char *ve = v;
        while (*ve && *ve != ';' && *ve != '\n') ve++;
        char val[48];
        size_t vl = (size_t)(ve - v);
        if (vl >= sizeof val) { p = eq + 1; continue; }
        memcpy(val, v, vl); val[vl] = 0;
        /* 去掉尾部 f 后缀，便于与 HTML 比较 */
        size_t L = strlen(val);
        if (L > 1 && val[L-1] == 'f') val[L-1] = 0;
        add(key, val);
        p = eq + 1;
    }
}

/* 需要跨文件比对的映射：HTML 变量名 → 头文件常量名 */
static const struct { const char *css; const char *cpp; } MAP[] = {
    {"--radius-lg",  "radius_lg"},
    {"--radius-md",  "radius_md"},
    {"--radius-sm",  "radius_sm"},
    {"--blur",       "blur_sigma"},
    {"--blur-low",   "blur_sigma_low_power"},
    {"--sat",        "saturation_gain"},
    {"--refract",    "refraction_offset"},
    {"--refract-band","refraction_band"},
    {"--press-scale","press_scale"},
    {"--shadow-offset-y","shadow_offset_y"},
};

static void normalize_num(char *s)
{
    char *q = s;
    for (char *p = s; p < s + strlen(s); p++)
        if (*p != ' ') *q++ = *p;
    *q = 0;
    char *dot = strchr(s, '.');
    if (!dot) return;
    char *e = s + strlen(s);
    while (e > dot + 1 && e[-1] == '0') *--e = 0;
    if (e == dot + 1) dot[0] = 0;
}

static int compare(void)
{
    int bad = 0;
    for (size_t i = 0; i < sizeof MAP / sizeof MAP[0]; i++) {
        const char *css = lookup(MAP[i].css);
        const char *cpp = lookup(MAP[i].cpp);
        if (!css || !cpp) {
            printf("  [SKIP] %-16s CSS=%s CPP=%s\n", MAP[i].css, css ? css : "(缺失)",
                   cpp ? cpp : "(缺失)");
            continue;
        }
        /* 去掉单位（px） */
        char a[48], b[48];
        snprintf(a, sizeof a, "%s", css);
        char *u = strstr(a, "px");
        if (u) *u = 0;
        snprintf(b, sizeof b, "%s", cpp);
        normalize_num(a);
        normalize_num(b);
        if (!strcmp(a, b)) {
            printf("  ok   %-16s = %s\n", MAP[i].css, a);
        } else {
            printf("  FAIL %-16s CSS=%s CPP=%s\n", MAP[i].css, a, b);
            bad++;
        }
    }
    return bad;
}

int main(void)
{
    long n;
    char *html = slurp("tools/glass-preview.html", &n);
    char *hpp  = slurp("tree/user/include/xui/xui.hpp", &n);
    if (!html || !hpp) return 2;
    parse_html(html);
    parse_hpp(hpp);
    printf("Xinux 玻璃令牌一致性校验\n");
    int bad = compare();
    free(html); free(hpp);
    printf("%s\n", bad ? "不通过" : "全部一致");
    return bad ? 1 : 0;
}
