/* XLEGAL —— 使用条款与隐私声明（冻结接口，见 spec/19）
 *
 * 文本中文为基准（spec/11）。同意的对象是 (版本, 摘要)：文本一改，旧同意立即失效。
 */
#ifndef XINUX_XLEGAL_H
#define XINUX_XLEGAL_H
#include <xinux/types.h>
#include <xinux/error.h>

#define XLEGAL_TEXT_VERSION 1u
#define XLEGAL_DIGEST_LEN   16

typedef struct {
    u32  text_version;
    const char *locale;
    const char *terms;
    const char *privacy;
    u8   digest[XLEGAL_DIGEST_LEN];
} xlegal_doc_t;

xstatus_t xlegal_init(void);
const xlegal_doc_t *xlegal_get(const char *locale);
xstatus_t xlegal_accept(void);
bool_t    xlegal_accepted(void);
u32       xlegal_accepted_version(void);
xstatus_t xlegal_revoke(void);
const char *xlegal_welcome(void);       /* 欢迎语（中文基准） */

#endif
