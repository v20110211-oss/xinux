/* XOOBE —— 首次开机设置（冻结接口，见 spec/12） */
#ifndef XINUX_XOOBE_H
#define XINUX_XOOBE_H
#include <xinux/types.h>
#include <xinux/error.h>
#include <xinux/xl10n.h>

typedef enum {
    XOOBE_STEP_WELCOME = 0,
    XOOBE_STEP_LANGUAGE,
    XOOBE_STEP_KEYBOARD,
    XOOBE_STEP_NETWORK,
    XOOBE_STEP_LICENSE,
    XOOBE_STEP_USER,
    XOOBE_STEP_SECURITY,
    XOOBE_STEP_DISK,
    XOOBE_STEP_INSTALLING,
    XOOBE_STEP_FINISHED,
    XOOBE_STEP_ERROR,
    XOOBE_STEP_MAX
} xoobe_step_t;

typedef enum {
    XOOBE_UNLOCK_LOCKED = 0,
    XOOBE_UNLOCK_TEMP = 1,
    XOOBE_UNLOCK_PERMANENT = 2,
} xoobe_unlock_t;

#define XOOBE_LOCALE_LEN   32
#define XOOBE_KEYBOARD_LEN 32
#define XOOBE_TZ_LEN       48
#define XOOBE_USER_LEN     64
#define XOOBE_HASH_LEN     32

typedef struct {
    u32 step;
    char locale[XOOBE_LOCALE_LEN];
    char keyboard[XOOBE_KEYBOARD_LEN];
    char timezone[XOOBE_TZ_LEN];
    u32 license_accepted;
    char username[XOOBE_USER_LEN];
    u8   user_secret_hash[XOOBE_HASH_LEN];
    u8   unlock_mode;
    u8   progress_pct;
    u8   _pad[2];
    u64  target_disk_bytes;
    u32 crc;
} xoobe_state_t;

xstatus_t      xoobe_init(void);
xoobe_state_t *xoobe_state(void);
xoobe_step_t   xoobe_step(void);
xstatus_t      xoobe_next(void);
xstatus_t      xoobe_back(void);
xstatus_t      xoobe_set_locale(const char *locale);
xstatus_t      xoobe_set_keyboard(const char *kb);
xstatus_t      xoobe_set_username(const char *name);
xstatus_t      xoobe_accept_license(void);
xstatus_t      xoobe_set_unlock_mode(u8 mode);
xstatus_t      xoobe_set_disk(u64 bytes);
xstatus_t      xoobe_set_progress(u8 pct);
xstatus_t      xoobe_fail(void);
xstatus_t      xoobe_retry(void);
bool_t         xoobe_can_skip(xoobe_step_t s);
const char    *xoobe_step_key(xoobe_step_t s);
const char    *xoobe_step_title_key(xoobe_step_t s);

/* 序列化（断电续做） */
usize     xoobe_serialize(u8 *buf, usize cap);
xstatus_t xoobe_deserialize(const u8 *buf, usize len);

#endif
