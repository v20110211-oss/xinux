/* 主机侧复用内核的 XAC 判定实现（与内核同一份逻辑，避免两套标准） */
#ifndef XAC_C_INC
#define XAC_C_INC
#include <xinux/types.h>

typedef struct { u8 level; u8 domain_class; u16 domain_id; u32 tag_bits; } xlabel_t;
typedef struct { u32 kind; u32 _pad; u64 object; u32 ops; u32 revoked; } xcap_t;
typedef struct { xlabel_t label; const xcap_t *caps; usize cap_len; } xsubject_t;
typedef struct {
    u64 object; u32 kind; u32 ops;
    xlabel_t object_label; u32 domain_shared; u8 required_trust; u8 _pad[3];
} xrequest_t;

#define XAC_DENY 0
#define XAC_ALLOW 1
#define XAC_CONFIRM 2
#define OP_READ  1u
#define OP_WRITE 2u
#define KIND_READ 1u
#define KIND_WRITE 2u

int  xac_evaluate(const xsubject_t *s, const xrequest_t *r);
int  xac_derive_cap(const xcap_t *p, const xcap_t *c);
#endif
