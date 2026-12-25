/* SHA-384 / HMAC-SHA384 —— 仅内核与主机工具共用的最小实现
 * 不提供 SHA-512 完整接口：本项目只用到 384 位的链摘要与清单签名。 */
#ifndef XINUX_SHA384_H
#define XINUX_SHA384_H
#include <xinux/types.h>

typedef struct {
    u64 h[8];
    u64 bitlen;
    u8  buf[128];
    usize blen;
} xsha384_ctx;

void xsha384_init(xsha384_ctx *c);
void xsha384_update(xsha384_ctx *c, const void *data, usize len);
void xsha384_final(xsha384_ctx *c, u8 out[48]);
void xhmac_sha384(const u8 *key, usize klen, const u8 *msg, usize mlen, u8 out[48]);

/* 便捷：字节串直接摘要 */
void xsha384(const void *data, usize len, u8 out[48]);

#endif
