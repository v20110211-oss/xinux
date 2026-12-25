/* XLBV —— 行式启动验证（冻结接口，见 spec/17） */
#ifndef XINUX_LBV_H
#define XINUX_LBV_H
#include <xinux/types.h>
#include <xinux/error.h>

#define XLBV_MAX_LINES 32
#define XLBV_MAX_TEXT  8192

typedef struct {
    char id[24];
    char component[32];
    char version[16];
    u64  load;
    u64  len;
    char alg[16];
    u8   digest[48];
    u8   sign[48];
    u8   level;
    u8   prev[16];
} xlbv_line_t;

typedef enum {
    XLBV_OK = 0,
    XLBV_E_PARSE = 1,
    XLBV_E_DIGEST = 2,
    XLBV_E_SIGN = 3,
    XLBV_E_CHAIN = 4,
    XLBV_E_LOAD = 5,
    XLBV_E_LEVEL = 6,
} xlbv_result_t;

xstatus_t     xlbv_parse(const char *text, u32 len, xlbv_line_t *out, u32 max, u32 *count);
xlbv_result_t xlbv_verify(const xlbv_line_t *lines, u32 count, const u8 *key, u32 klen,
                          const u8 *image_base, u64 image_span);
xstatus_t     xlbv_digest_line(const xlbv_line_t *l, const u8 *data, u64 len, u8 out[48]);
const char   *xlbv_result_name(xlbv_result_t r);

#endif
