/* XL10N —— 本地化（冻结接口，见 spec/11）
 *
 * 基准语言：简体中文（zh-Hans-CN），系统默认。
 * 回落链：目标语言 → zh-Hans-CN → en → 键名（永不返回 NULL）。
 */
#ifndef XINUX_XL10N_H
#define XINUX_XL10N_H
#include <xinux/types.h>
#include <xinux/error.h>

#define XL10N_DEFAULT_LOCALE "zh-Hans-CN"
#define XL10N_FALLBACK_LOCALE "en"
#define XL10N_MAX_TABLES 16

typedef struct {
    const char *locale;
    const char *const *keys;
    const char *const *values;
    u32 count;
} xl10n_table_t;

xstatus_t  xl10n_init(const char *preferred);   /* NULL/"" → 默认中文 */
xstatus_t  xl10n_set_locale(const char *locale);
const char *xl10n_locale(void);
const char *xl10n_get(const char *key);
const char *xl10n_get_locale(const char *key, const char *locale);
xstatus_t  xl10n_load(const xl10n_table_t *t);
u32        xl10n_table_count(void);

#endif
