/* XOOBE —— 首次开机设置实现
 *
 * 单列 10 步向导，默认语言简体中文（spec/11、spec/12）。
 * 状态可序列化以支持断电续做：CRC 校验失败则整包作废，回到第一步。
 */
#include <xinux/xoobe.h>
#include <xinux/xl10n.h>
#include <xinux/log.h>
#include <xinux/abssl.h>

static xoobe_state_t g_st;
static bool_t g_inited;

/* ---------------- 小工具 ---------------- */

static void str_copy(char *dst, usize cap, const char *src)
{
    usize i = 0;
    if (!cap) return;
    if (src) for (; src[i] && i + 1 < cap; i++) dst[i] = src[i];
    dst[i] = 0;
}

static u32 crc32(const u8 *p, usize n)
{
    u32 crc = 0xFFFFFFFFu;
    for (usize i = 0; i < n; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (u32)(-(s32)(crc & 1)));
    }
    return ~crc;
}

static u32 state_crc(const xoobe_state_t *s)
{
    return crc32((const u8 *)s, __builtin_offsetof(xoobe_state_t, crc));
}

/* ---------------- 步骤元数据 ---------------- */

static const char *const STEP_KEY[XOOBE_STEP_MAX] = {
    "welcome", "language", "keyboard", "network", "license",
    "user", "security", "disk", "installing", "finished", "error"
};

static const char *const STEP_TITLE[XOOBE_STEP_MAX] = {
    "oobe.welcome.title", "oobe.language.title", "oobe.keyboard.title",
    "oobe.network.title", "oobe.license.title", "oobe.user.title",
    "oobe.security.title", "oobe.disk.title", "oobe.installing.title",
    "oobe.finished.title", "oobe.error.title"
};

const char *xoobe_step_key(xoobe_step_t s)
{
    if ((u32)s >= XOOBE_STEP_MAX) return "error";
    return STEP_KEY[s];
}

const char *xoobe_step_title_key(xoobe_step_t s)
{
    if ((u32)s >= XOOBE_STEP_MAX) return "oobe.error.title";
    return STEP_TITLE[s];
}

bool_t xoobe_can_skip(xoobe_step_t s)
{
    return s == XOOBE_STEP_KEYBOARD || s == XOOBE_STEP_NETWORK;
}

/* ---------------- 生命周期 ---------------- */

xstatus_t xoobe_init(void)
{
    for (usize i = 0; i < sizeof g_st; i++) ((u8 *)&g_st)[i] = 0;
    g_st.step = XOOBE_STEP_WELCOME;
    /* 第一优先级：默认中文 */
    str_copy(g_st.locale, sizeof g_st.locale, XL10N_DEFAULT_LOCALE);
    str_copy(g_st.keyboard, sizeof g_st.keyboard, "pinyin + us-qwerty");
    str_copy(g_st.timezone, sizeof g_st.timezone, "Asia/Shanghai");
    g_st.license_accepted = 0;
    g_st.unlock_mode = XOOBE_UNLOCK_LOCKED;
    g_st.progress_pct = 0;
    g_st.crc = state_crc(&g_st);
    g_inited = true;
    xl10n_init(g_st.locale);
    return XOK;
}

xoobe_state_t *xoobe_state(void) { return g_inited ? &g_st : NULL; }
xoobe_step_t xoobe_step(void) { return (xoobe_step_t)g_st.step; }

static void touch(void) { g_st.crc = state_crc(&g_st); }

/* 前进：按"必须满足的前置条件"逐条校验，任何一条不满足都停在原步 */
xstatus_t xoobe_next(void)
{
    if (!g_inited) return XE_STATE;
    xoobe_step_t s = (xoobe_step_t)g_st.step;

    switch (s) {
    case XOOBE_STEP_WELCOME:
    case XOOBE_STEP_LANGUAGE:
    case XOOBE_STEP_KEYBOARD:
    case XOOBE_STEP_NETWORK:
        break;
    case XOOBE_STEP_LICENSE:
        if (!g_st.license_accepted) return XE_PERM;   /* 未同意不得继续 */
        break;
    case XOOBE_STEP_USER:
        if (!g_st.username[0]) return XE_INVAL;
        break;
    case XOOBE_STEP_SECURITY:
        if (g_st.unlock_mode > XOOBE_UNLOCK_PERMANENT) return XE_INVAL;
        break;
    case XOOBE_STEP_DISK:
        if (!g_st.target_disk_bytes) return XE_INVAL;
        break;
    case XOOBE_STEP_INSTALLING:
    case XOOBE_STEP_FINISHED:
    case XOOBE_STEP_ERROR:
        /* 进入安装后不再由用户推进 */
        return XE_STATE;
    default:
        return XE_STATE;
    }

    g_st.step = (u32)s + 1;
    touch();
    xssl_record(XSSL_EV_POLICY, 0x4F00 | g_st.step, 1);
    return XOK;
}

/* 回退：仅 security 及之前允许；安装开始后不可回退 */
xstatus_t xoobe_back(void)
{
    if (!g_inited) return XE_STATE;
    xoobe_step_t s = (xoobe_step_t)g_st.step;
    if (s == XOOBE_STEP_WELCOME) return XE_STATE;
    if (s >= XOOBE_STEP_INSTALLING) return XE_PERM;
    g_st.step = (u32)s - 1;
    touch();
    return XOK;
}

xstatus_t xoobe_set_locale(const char *locale)
{
    if (!g_inited) return XE_STATE;
    if (!locale || !locale[0]) return XE_INVAL;
    /* 语言只能在本步或之前设置：之后切换会让已确认的界面文本突变 */
    if (g_st.step > XOOBE_STEP_LANGUAGE) return XE_PERM;
    xstatus_t rc = xl10n_set_locale(locale);
    if (rc != XOK) return rc;                 /* 未安装的语言不静默替换 */
    str_copy(g_st.locale, sizeof g_st.locale, locale);
    touch();
    return XOK;
}

xstatus_t xoobe_set_keyboard(const char *kb)
{
    if (!g_inited) return XE_STATE;
    if (!kb || !kb[0]) return XE_INVAL;
    if (g_st.step > XOOBE_STEP_KEYBOARD) return XE_PERM;
    str_copy(g_st.keyboard, sizeof g_st.keyboard, kb);
    touch();
    return XOK;
}

xstatus_t xoobe_set_username(const char *name)
{
    if (!g_inited) return XE_STATE;
    if (g_st.step != XOOBE_STEP_USER && g_st.step != XOOBE_STEP_LICENSE) return XE_STATE;
    if (!name || !name[0]) return XE_INVAL;
    usize n = 0;
    while (name[n]) n++;
    if (n >= XOOBE_USER_LEN) return XE_RANGE;
    str_copy(g_st.username, sizeof g_st.username, name);
    touch();
    return XOK;
}

xstatus_t xoobe_accept_license(void)
{
    if (!g_inited) return XE_STATE;
    if (g_st.step != XOOBE_STEP_LICENSE) return XE_STATE;
    g_st.license_accepted = 1;
    touch();
    return XOK;
}

xstatus_t xoobe_set_unlock_mode(u8 mode)
{
    if (!g_inited) return XE_STATE;
    if (mode > XOOBE_UNLOCK_PERMANENT) return XE_INVAL;
    if (g_st.step != XOOBE_STEP_SECURITY) return XE_STATE;
    g_st.unlock_mode = mode;
    touch();
    return XOK;
}

xstatus_t xoobe_set_disk(u64 bytes)
{
    if (!g_inited) return XE_STATE;
    if (g_st.step != XOOBE_STEP_DISK) return XE_STATE;
    if (!bytes) return XE_INVAL;
    g_st.target_disk_bytes = bytes;
    touch();
    return XOK;
}

xstatus_t xoobe_set_progress(u8 pct)
{
    if (!g_inited) return XE_STATE;
    if (g_st.step != XOOBE_STEP_INSTALLING) return XE_STATE;
    if (pct > 100) return XE_INVAL;
    if (pct < g_st.progress_pct) return XE_INVAL;   /* 进度不得倒退 */
    g_st.progress_pct = pct;
    touch();
    if (pct == 100) g_st.step = XOOBE_STEP_FINISHED;
    return XOK;
}

xstatus_t xoobe_fail(void)
{
    if (!g_inited) return XE_STATE;
    if (g_st.step != XOOBE_STEP_INSTALLING) return XE_STATE;
    g_st.step = XOOBE_STEP_ERROR;
    touch();
    xssl_record(XSSL_EV_ANOMALY, 0x4FEE, 0);
    return XOK;
}

xstatus_t xoobe_retry(void)
{
    if (!g_inited) return XE_STATE;
    if (g_st.step != XOOBE_STEP_ERROR) return XE_STATE;
    g_st.step = XOOBE_STEP_DISK;      /* 重试回到磁盘确认，不跳过校验 */
    g_st.progress_pct = 0;
    touch();
    return XOK;
}

/* ---------------- 序列化 ---------------- */

usize xoobe_serialize(u8 *buf, usize cap)
{
    if (!buf || cap < sizeof g_st) return 0;
    touch();
    const u8 *src = (const u8 *)&g_st;
    for (usize i = 0; i < sizeof g_st; i++) buf[i] = src[i];
    return sizeof g_st;
}

xstatus_t xoobe_deserialize(const u8 *buf, usize len)
{
    if (!buf || len != sizeof(xoobe_state_t)) return XE_INVAL;
    xoobe_state_t tmp;
    const u8 *src = buf;
    u8 *d = (u8 *)&tmp;
    for (usize i = 0; i < sizeof tmp; i++) d[i] = src[i];
    if (state_crc(&tmp) != tmp.crc) return XE_INTEGRITY;   /* 损坏：整包作废 */
    if (tmp.step >= XOOBE_STEP_MAX) return XE_RANGE;
    if (tmp.locale[0] == 0) return XE_INVAL;
    g_st = tmp;
    g_inited = true;
    xl10n_set_locale(g_st.locale);
    return XOK;
}
