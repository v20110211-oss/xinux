/* SHA-384（FIPS 180-4）/ HMAC-SHA384（RFC 2104）
 *
 * 与 tools/xtool.c 中的主机实现保持同一算法与标准向量；内核侧不需要 SHA-512，
 * 因此只实现 384 位输出。
 */
#include <xinux/sha384.h>
#include <xinux/types.h>

static const u64 K[80] = {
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

static const u64 IV[8] = {
    0xcbbb9d5dc1059ed8ULL,0x629a292a367cd507ULL,0x9159015a3070dd17ULL,0x152fecd8f70e5939ULL,
    0x67332667ffc00b31ULL,0x8eb44a8768581511ULL,0xdb0c2e0d64f98fa7ULL,0x47b5481dbefa4fa4ULL
};

#define ROR(x, n) (((x) >> (n)) | ((x) << (64 - (n))))

static void block(xsha384_ctx *c, const u8 *p)
{
    u64 w[80];
    for (int i = 0; i < 16; i++) {
        u64 v = 0;
        for (int j = 0; j < 8; j++) v = (v << 8) | p[i * 8 + j];
        w[i] = v;
    }
    for (int i = 16; i < 80; i++) {
        u64 s0 = ROR(w[i-15], 1) ^ ROR(w[i-15], 8) ^ (w[i-15] >> 7);
        u64 s1 = ROR(w[i-2], 19) ^ ROR(w[i-2], 61) ^ (w[i-2] >> 6);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    u64 a = c->h[0], b = c->h[1], cc = c->h[2], d = c->h[3];
    u64 e = c->h[4], f = c->h[5], g = c->h[6], h = c->h[7];

    for (int i = 0; i < 80; i++) {
        u64 S1 = ROR(e, 14) ^ ROR(e, 18) ^ ROR(e, 41);
        u64 ch = (e & f) ^ ((~e) & g);
        u64 t1 = h + S1 + ch + K[i] + w[i];
        u64 S0 = ROR(a, 28) ^ ROR(a, 34) ^ ROR(a, 39);
        u64 mj = (a & b) ^ (a & cc) ^ (b & cc);
        u64 t2 = S0 + mj;
        h = g; g = f; f = e; e = d + t1;
        d = cc; cc = b; b = a; a = t1 + t2;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
    c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

void xsha384_init(xsha384_ctx *c)
{
    for (int i = 0; i < 8; i++) c->h[i] = IV[i];
    c->bitlen = 0;
    c->blen = 0;
}

void xsha384_update(xsha384_ctx *c, const void *data, usize len)
{
    const u8 *p = (const u8 *)data;
    c->bitlen += (u64)len * 8;
    while (len--) {
        c->buf[c->blen++] = *p++;
        if (c->blen == 128) { block(c, c->buf); c->blen = 0; }
    }
}

void xsha384_final(xsha384_ctx *c, u8 out[48])
{
    u64 bits = c->bitlen;
    u8 one = 0x80;
    xsha384_update(c, &one, 1);

    u8 zero[128];
    for (usize i = 0; i < sizeof zero; i++) zero[i] = 0;

    usize padn = (c->blen <= 112) ? (112 - c->blen) : (240 - c->blen);
    if (padn) xsha384_update(c, zero, padn);

    u8 lenb[16];
    for (int i = 0; i < 16; i++) lenb[i] = 0;
    for (int i = 0; i < 8; i++) lenb[15 - i] = (u8)(bits >> (8 * i));

    /* 最后 16 字节长度字段：手工拼块避免再次触发 padding */
    u8 last[128];
    for (int i = 0; i < 128; i++) last[i] = c->buf[i];
    for (int i = 0; i < 16; i++) last[c->blen + i] = lenb[i];
    block(c, last);

    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 8; j++)
            out[i * 8 + j] = (u8)(c->h[i] >> (56 - 8 * j));
}

void xsha384(const void *data, usize len, u8 out[48])
{
    xsha384_ctx c;
    xsha384_init(&c);
    xsha384_update(&c, data, len);
    xsha384_final(&c, out);
}

void xhmac_sha384(const u8 *key, usize klen, const u8 *msg, usize mlen, u8 out[48])
{
    u8 k[128];
    for (usize i = 0; i < sizeof k; i++) k[i] = 0;
    if (klen > 128) {
        u8 d[48];
        xsha384(key, klen, d);
        for (int i = 0; i < 48; i++) k[i] = d[i];
    } else {
        for (usize i = 0; i < klen; i++) k[i] = key[i];
    }

    u8 ipad[128], opad[128];
    for (int i = 0; i < 128; i++) {
        ipad[i] = (u8)(k[i] ^ 0x36);
        opad[i] = (u8)(k[i] ^ 0x5c);
    }

    u8 inner[48];
    xsha384_ctx c;
    xsha384_init(&c);
    xsha384_update(&c, ipad, 128);
    xsha384_update(&c, msg, mlen);
    xsha384_final(&c, inner);

    xsha384_init(&c);
    xsha384_update(&c, opad, 128);
    xsha384_update(&c, inner, 48);
    xsha384_final(&c, out);
}
