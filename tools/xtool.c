/// Xinux 主机侧工具（C 实现，禁用 Python）
///
/// 用法：
///   xlayout <kernel.elf> <basis>      校验段布局、返回 0=通过
///   xsign  <key.bin> <file> <out>     生成 HMAC-SHA384 摘要清单行
///   xfloatmap <kernel.elf> <out.asis> 导出 aarch64 QEMU 需要的 asis 镜像
///   xtest  <case>                     G0 自检用例
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

/* ---------------- HMAC-SHA384：主机侧签名工具用 ---------------- */
typedef struct { uint64_t h[8]; uint64_t len; uint8_t buf[128]; size_t blen; } sha512_ctx;

static const uint64_t K512[80] = {
    0x428a2f98d728ae22ULL,0x7137449123ef65cdULL,0xb5c0fbcfec4d3b2fULL,0xe9b5dba58189dbbcULL,
    0x3956c25bf348b538ULL,0x59f111f1b605d019ULL,0x923f82a4af194f9bULL,0xab1c5ed5da6d8118ULL,
    0xd807aa98a3030242ULL,0x12835b0145706fbeULL,0x243185be4ee4b28cULL,0x550c7dc3d5ffb4e2ULL,
    0x72be5d74f27b896fULL,0x80deb1fe3b1696b1ULL,0x9bdc06a725c71235ULL,0xc19bf174cf692694ULL,
    0xe49b69c19ef14ad2ULL,0xefbe4786384f25e3ULL,0x0fc19dc68b8cd5b5ULL,0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL,0x4a7484aa6ea6e483ULL,0x5cb0a9dcbd41fbd4ULL,0x76f988da831153b5ULL,
    0x983e5152ee66dfabULL,0xa831c66d2db43210ULL,0xb00327c898fb213fULL,0xbf597fc7beef0ee4ULL,
    0xc6e00bf33da88fc2ULL,0xd5a79147930aa725ULL,0x06ca6351e003826fULL,0x142929670a0e6e70ULL,
    0x27b70a8546d22ffcULL,0x2e1b21385c26c926ULL,0x4d2c6dfc5ac42aedULL,0x53380d139d95b3dfULL,
    0x650a73548baf63deULL,0x766a0abb3c77b2a8ULL,0x81c2c92e47edaee6ULL,0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL,0xa81a664bbc423001ULL,0xc24b8b70d0f89791ULL,0xc76c51a30654be30ULL,
    0xd192e819d6ef5218ULL,0xd69906245565a910ULL,0xf40e35855771202aULL,0x106aa07032bbd1b8ULL,
    0x19a4c116b8d2d0c8ULL,0x1e376c085141ab53ULL,0x2748774cdf8eeb99ULL,0x34b0bcb5e19b48a8ULL,
    0x391c0cb3c5c95a63ULL,0x4ed8aa4ae3418acbULL,0x5b9cca4f7763e373ULL,0x682e6ff3d6b2b8a3ULL,
    0x748f82ee5defb2fcULL,0x78a5636f43172f60ULL,0x84c87814a1f0ab72ULL,0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL,0xa4506cebde82bde9ULL,0xbef9a3f7b2c67915ULL,0xc67178f2e372532bULL,
    0xca273eceea26619cULL,0xd186b8c721c0c207ULL,0xeada7dd6cde0eb1eULL,0xf57d4f7fee6ed178ULL,
    0x06f067aa72176fbaULL,0x0a637dc5a2c898a6ULL,0x113f9804bef90daeULL,0x1b710b35131c471bULL,
    0x28db77f523047d84ULL,0x32caab7b40c72493ULL,0x3c9ebe0a15c9bebcULL,0x431d67c49c100d4cULL,
    0x4cc5d4becb3e42b6ULL,0x597f299cfc657e2aULL,0x5fcb6fab3ad6faecULL,0x6c44198c4a475817ULL
};

#define ROR64(x,n) (((x) >> (n)) | ((x) << (64 - (n))))

static void sha512_block(sha512_ctx *c, const uint8_t *p)
{
    uint64_t w[80];
    for (int i = 0; i < 16; i++) {
        w[i] = 0;
        for (int j = 0; j < 8; j++) w[i] = (w[i] << 8) | p[i * 8 + j];
    }
    for (int i = 16; i < 80; i++) {
        uint64_t s0 = ROR64(w[i-15],1) ^ ROR64(w[i-15],8) ^ (w[i-15] >> 7);
        uint64_t s1 = ROR64(w[i-2],19) ^ ROR64(w[i-2],61) ^ (w[i-2] >> 6);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint64_t a=c->h[0],b=c->h[1],cc=c->h[2],d=c->h[3],e=c->h[4],f=c->h[5],g=c->h[6],h=c->h[7];
    for (int i = 0; i < 80; i++) {
        uint64_t S1 = ROR64(e,14) ^ ROR64(e,18) ^ ROR64(e,41);
        uint64_t ch = (e & f) ^ ((~e) & g);
        uint64_t t1 = h + S1 + ch + K512[i] + w[i];
        uint64_t S0 = ROR64(a,28) ^ ROR64(a,34) ^ ROR64(a,39);
        uint64_t mj = (a & b) ^ (a & cc) ^ (b & cc);
        uint64_t t2 = S0 + mj;
        h=g; g=f; f=e; e=d+t1; d=cc; cc=b; b=a; a=t1+t2;
    }
    c->h[0]+=a; c->h[1]+=b; c->h[2]+=cc; c->h[3]+=d;
    c->h[4]+=e; c->h[5]+=f; c->h[6]+=g; c->h[7]+=h;
}

static void sha384_init(sha512_ctx *c)
{
    static const uint64_t iv[8] = {
        0xcbbb9d5dc1059ed8ULL,0x629a292a367cd507ULL,0x9159015a3070dd17ULL,0x152fecd8f70e5939ULL,
        0x67332667ffc00b31ULL,0x8eb44a8768581511ULL,0xdb0c2e0d64f98fa7ULL,0x47b5481dbefa4fa4ULL
    };
    memcpy(c->h, iv, sizeof iv);
    c->len = 0; c->blen = 0;
}

static void sha384_update(sha512_ctx *c, const void *data, size_t n)
{
    const uint8_t *p = data;
    c->len += n * 8;
    while (n--) {
        c->buf[c->blen++] = *p++;
        if (c->blen == 128) { sha512_block(c, c->buf); c->blen = 0; }
    }
}

static void sha384_final(sha512_ctx *c, uint8_t out[48])
{
    uint8_t pad[256]; size_t padn;
    uint64_t bits = c->len;
    sha384_update(c, "\x80", 1);
    padn = (c->blen <= 112) ? (112 - c->blen) : (240 - c->blen);
    memset(pad, 0, sizeof pad);
    sha384_update(c, pad, padn);
    uint8_t lenb[16];
    memset(lenb, 0, 16);
    for (int i = 0; i < 8; i++) lenb[15 - i] = (uint8_t)(bits >> (8 * i));
    /* 直接处理最后一整块，避免再次 padding */
    uint8_t block[128];
    memcpy(block, c->buf, c->blen);
    memcpy(block + c->blen, lenb, 16);
    sha512_block(c, block);
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 8; j++)
            out[i * 8 + j] = (uint8_t)(c->h[i] >> (56 - 8 * j));
}

static void hmac_sha384(const uint8_t *key, size_t klen,
                        const uint8_t *msg, size_t mlen, uint8_t out[48])
{
    uint8_t k[128];
    memset(k, 0, sizeof k);
    if (klen > 128) {
        sha512_ctx t; sha384_init(&t); sha384_update(&t, key, klen);
        uint8_t d[48]; sha384_final(&t, d); memcpy(k, d, 48);
    } else memcpy(k, key, klen);

    uint8_t ipad[128], opad[128];
    for (int i = 0; i < 128; i++) { ipad[i] = k[i] ^ 0x36; opad[i] = k[i] ^ 0x5c; }

    sha512_ctx c; uint8_t inner[48];
    sha384_init(&c); sha384_update(&c, ipad, 128); sha384_update(&c, msg, mlen);
    sha384_final(&c, inner);
    sha384_init(&c); sha384_update(&c, opad, 128); sha384_update(&c, inner, 48);
    sha384_final(&c, out);
}

/* ---------------- ELF64/ELF32 段布局校验 ---------------- */
typedef struct {
    char name[16];
    uint64_t addr, offset, size, flags, align;
    uint32_t type;
} seg_t;

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint64_t rd64(const uint8_t *p) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = (v << 8) | p[i]; return v; }

static int check_layout(const char *path, uint64_t basis)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "xlayout: 无法打开 %s\n", path); return 2; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)n);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); return 2; }
    fclose(f);

    if (n < 64 || memcmp(b, "\x7f" "ELF", 4) != 0) { fprintf(stderr, "xlayout: 不是 ELF\n"); return 2; }
    int is64 = b[4] == 2;
    int fails = 0;

    if (is64) {
        uint64_t phoff = rd64(b + 32), shoff = rd64(b + 40);
        uint16_t phentsize = (uint16_t)(b[54] | (b[55] << 8));
        uint16_t phnum = (uint16_t)(b[56] | (b[57] << 8));
        uint16_t shentsize = (uint16_t)(b[58] | (b[59] << 8));
        uint16_t shnum = (uint16_t)(b[60] | (b[61] << 8));
        uint64_t lo = ~0ULL, hi = 0, prev_end = 0;
        for (int i = 0; i < phnum; i++) {
            const uint8_t *ph = b + phoff + (uint64_t)i * phentsize;
            if (rd32(ph) != 1) continue; /* 只看 PT_LOAD */
            uint64_t vaddr = rd64(ph + 16), memsz = rd64(ph + 40);
            uint64_t off = rd64(ph + 8), align = rd64(ph + 48);
            if (vaddr < basis) { printf("  [FAIL] 段 vaddr %llx 低于基址 %llx\n",(unsigned long long)vaddr,(unsigned long long)basis); fails++; }
            if (off % 4096 != vaddr % 4096) { printf("  [FAIL] 段 file/mem 偏移不一致\n"); fails++; }
            if (prev_end && vaddr < prev_end) { printf("  [FAIL] 段重叠 @%llx\n",(unsigned long long)vaddr); fails++; }
            prev_end = vaddr + memsz;
            if (align > 0 && (align & (align - 1))) { printf("  [FAIL] 段对齐非 2 的幂\n"); fails++; }
            if (vaddr < lo) lo = vaddr;
            if (vaddr + memsz > hi) hi = vaddr + memsz;
        }
        printf("  TEXT 装载范围 %llx..%llx 大小 %llu\n",(unsigned long long)lo,(unsigned long long)hi,(unsigned long long)(hi-lo));
        if (lo != basis) { printf("  [FAIL] 首段不在基址 %llx\n",(unsigned long long)basis); fails++; }
        /* 节表：.bss 必须可写且不占文件空间 */
        for (int i = 0; i < shnum; i++) {
            const uint8_t *sh = b + shoff + (uint64_t)i * shentsize;
            uint32_t nameoff = rd32(sh);
            (void)nameoff;
            uint64_t type = rd32(sh + 4);
            uint64_t size = rd64(sh + 32), off = rd64(sh + 24);
            /* 只有 SHT_NOBITS(.bss)/SHT_NULL 可以没有文件内容 */
            if (type != 8 && type != 0 && size && off + size > (uint64_t)n) {
                printf("  [FAIL] 节越界\n"); fails++;
            }
        }
    } else {
        uint32_t phoff = rd32(b + 28);
        uint16_t phentsize = (uint16_t)(b[42] | (b[43] << 8));
        uint16_t phnum = (uint16_t)(b[44] | (b[45] << 8));
        uint64_t lo = ~0ULL, hi = 0, prev_end = 0;
        for (int i = 0; i < phnum; i++) {
            const uint8_t *ph = b + phoff + i * phentsize;
            if (rd32(ph) != 1) continue;
            uint64_t vaddr = rd32(ph + 8), memsz = rd32(ph + 20);
            uint64_t off = rd32(ph + 4), align = rd32(ph + 28);
            if (vaddr < basis) { printf("  [FAIL] 段 vaddr %llx 低于基址\n",(unsigned long long)vaddr); fails++; }
            if (off % 4096 != vaddr % 4096) { printf("  [FAIL] 段偏移不一致\n"); fails++; }
            if (prev_end && vaddr < prev_end) { printf("  [FAIL] 段重叠\n"); fails++; }
            prev_end = vaddr + memsz;
            if (align > 0 && (align & (align - 1))) { printf("  [FAIL] 对齐非 2 的幂\n"); fails++; }
            if (vaddr < lo) lo = vaddr;
            if (vaddr + memsz > hi) hi = vaddr + memsz;
        }
        printf("  TEXT 装载范围 %llx..%llx 大小 %llu\n",(unsigned long long)lo,(unsigned long long)hi,(unsigned long long)(hi-lo));
        if (lo != basis) { printf("  [FAIL] 首段不在基址\n"); fails++; }
    }
    printf("xlayout: %s (%d 项失败)\n", fails ? "不通过" : "通过", fails);
    free(b);
    return fails ? 1 : 0;
}

/* ---------------- 启动清单行签名 ---------------- */
static int sign_file(const char *keypath, const char *file, const char *out)
{
    FILE *kf = fopen(keypath, "rb");
    if (!kf) { fprintf(stderr, "xsign: 无法读取密钥\n"); return 2; }
    uint8_t key[64]; size_t klen = fread(key, 1, sizeof key, kf); fclose(kf);
    FILE *f = fopen(file, "rb");
    if (!f) { fprintf(stderr, "xsign: 无法读取 %s\n", file); return 2; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)n);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); return 2; }
    fclose(f);

    uint8_t dg[48];
    hmac_sha384(key, klen, b, (size_t)n, dg);
    free(b);

    FILE *o = fopen(out, "w");
    if (!o) return 2;
    fprintf(o, "DIGEST sha384 ");
    for (int i = 0; i < 48; i++) fprintf(o, "%02x", dg[i]);
    fprintf(o, "\n");
    fclose(o);
    printf("xsign: %s 的 sha384-hmac 已写入 %s\n", file, out);
    return 0;
}

/* ---------------- aarch64 QEMU 需要的 asis 镜像头 ---------------- */
static void put32(uint8_t *p, uint32_t v) { p[0]=v; p[1]=v>>8; p[2]=v>>16; p[3]=v>>24; }
static void put64(uint8_t *p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8*i)); }

static int floatmap(const char *elf, const char *out)
{
    FILE *f = fopen(elf, "rb");
    if (!f) return 2;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)n);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); return 2; }
    fclose(f);

    uint64_t phoff = rd64(b + 32);
    uint16_t phentsize = (uint16_t)(b[54] | (b[55] << 8));
    uint16_t phnum = (uint16_t)(b[56] | (b[57] << 8));

    typedef struct { uint64_t vaddr, paddr, off, filesz; } seg;
    seg s[16]; int ns = 0;
    for (int i = 0; i < phnum && ns < 16; i++) {
        const uint8_t *ph = b + phoff + (uint64_t)i * phentsize;
        if (rd32(ph) != 1) continue;
        s[ns].off = rd64(ph + 8);
        s[ns].paddr = rd64(ph + 24);
        s[ns].filesz = rd64(ph + 32);
        s[ns].vaddr = rd64(ph + 16);
        ns++;
    }
    if (!ns) return 2;
    uint64_t base = s[0].paddr;
    uint64_t hi = 0;
    for (int i = 0; i < ns; i++) if (s[i].paddr + s[i].filesz > hi) hi = s[i].paddr + s[i].filesz;
    uint64_t span = hi - base;

    FILE *o = fopen(out, "wb");
    if (!o) return 2;
    uint8_t hdr[72];
    memset(hdr, 0, sizeof hdr);
    put32(hdr + 0, 0x0ff05a5a);           /* payload magic */
    put32(hdr + 4, 0);                    /* flags */
    put64(hdr + 8, hi - base);
    put64(hdr + 16, span);
    put64(hdr + 24, 0);
    /* 尾部 32 字节保留给加载器签名 */
    fwrite(hdr, 1, sizeof hdr, o);
    uint8_t *img = calloc(1, (size_t)span + 4096);
    for (int i = 0; i < ns; i++)
        memcpy(img + (s[i].paddr - base), b + s[i].off, (size_t)s[i].filesz);
    fwrite(img, 1, (size_t)span, o);
    free(img); free(b); fclose(o);
    printf("xfloatmap: base=%llx span=%llu -> %s\n", (unsigned long long)base,
           (unsigned long long)span, out);
    return 0;
}

/* ---------------- G0 自检 ---------------- */
static int selftest(void)
{
    uint8_t k[32], dg[48];
    for (int i = 0; i < 32; i++) k[i] = (uint8_t)i;
    /* SHA-384("abc") 的标准值 */
    sha512_ctx c; sha384_init(&c); sha384_update(&c, "abc", 3); sha384_final(&c, dg);
    static const uint8_t want[48] = {
        0xcb,0x00,0x75,0x3f,0x45,0xa3,0x5e,0x8b,0xb5,0xa0,0x3d,0x69,
        0x9a,0xc6,0x50,0x07,0x27,0x2c,0x32,0xab,0x0e,0xde,0xd1,0x63,
        0x1a,0x8b,0x60,0x5a,0x43,0xff,0x5b,0xed,0x80,0x86,0x07,0x2b,
        0xa1,0xe7,0xcc,0x23,0x58,0xba,0xec,0xa1,0x34,0xc8,0x25,0xa7
    };
    int ok = memcmp(dg, want, 48) == 0;
    printf("  SHA-384(\"abc\") %s\n", ok ? "符合标准向量" : "不符合");
    hmac_sha384(k, 32, (const uint8_t *)"msg", 3, dg);
    printf("  HMAC-SHA384 可用（首字节 %02x）\n", dg[0]);
    return ok ? 0 : 1;
}

/* ---------------- 入口（旧式参数解析：C 而非 getopt_long） ---------------- */
int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "用法:\n  xlayout <elf> <basis>\n  xsign <key> <file> <out>\n"
                        "  xfloatmap <elf> <out>\n  xtest <case>\n");
        return 2;
    }
    if (!strcmp(argv[1], "xlayout") && argc == 4)
        return check_layout(argv[2], strtoull(argv[3], NULL, 0));
    if (!strcmp(argv[1], "xsign") && argc == 5)
        return sign_file(argv[2], argv[3], argv[4]);
    if (!strcmp(argv[1], "xfloatmap") && argc == 4)
        return floatmap(argv[2], argv[3]);
    if (!strcmp(argv[1], "xtest")) return selftest();
    fprintf(stderr, "参数不匹配\n");
    return 2;
}
