/* XAC 能力与安全标签：唯一的 C ABI 定义 */
#ifndef XINUX_XAC_H
#define XINUX_XAC_H
#include <xinux/types.h>
#include <xinux/domains.h>

typedef struct {
    u8  level;          /* 安全等级 0..3 */
    u8  domain_class;   /* XDOMAIN_* */
    u16 domain_id;
    u32 tag_bits;       /* MAC 标签位图 */
} xlabel_t;

typedef struct {
    u32 kind;           /* XAC_KIND_* */
    u32 _pad;
    u64 object;         /* 作用对象 ID */
    u32 ops;            /* XAC_OP_* */
    u32 revoked;        /* 非 0 = 已撤销 */
} xcap_t;

typedef struct {
    xlabel_t label;
    const xcap_t *caps;
    usize cap_len;      /* 上限 XAC_MAX_CAPS */
} xsubject_t;

typedef struct {
    u64 object;
    u32 kind;
    u32 ops;
    xlabel_t object_label;
    u32 domain_shared;  /* 主体域与客体域是否已授权共享 */
    u8  required_trust;
    u8  _pad[3];
} xrequest_t;

#define XAC_DENY    0
#define XAC_ALLOW   1
#define XAC_CONFIRM 2

#define XAC_KIND_READ         1u
#define XAC_KIND_WRITE        2u
#define XAC_KIND_EXEC         3u
#define XAC_KIND_CROSS_DOMAIN 4u
#define XAC_KIND_RESOURCE     5u

#define XAC_OP_READ  (1u << 0)
#define XAC_OP_WRITE (1u << 1)
#define XAC_OP_EXEC  (1u << 2)
#define XAC_OP_ADMIN (1u << 3)

#define XAC_MAX_CAPS 32

/* 两条都是纯函数：无全局状态、可重入 */
int xac_evaluate(const xsubject_t *s, const xrequest_t *r);
int xac_derive_cap(const xcap_t *p, const xcap_t *c);

/* 便捷封装：跨域位由域表决定，避免调用者自行传错 */
int xac_check(xdomain_id_t subj_domain, const xsubject_t *s, const xrequest_t *r);

#endif
