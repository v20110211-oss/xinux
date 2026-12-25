/* XLEGAL —— 实现
 *
 * 隐私声明里每一条承诺都必须能在代码里找到对应模块（见 spec/19 §3），
 * 写不出实现的承诺不写进文本。
 */
#include <xinux/xlegal.h>
#include <xinux/sha384.h>
#include <xinux/xl10n.h>
#include <xinux/abssl.h>
#include <xinux/log.h>

static const char *const TERMS_ZH =
    "Xinux 使用条款（v1）\n"
    "\n"
    "一、许可\n"
    "1. 本系统按原样提供。您可以在自己的设备上安装、使用、修改与再分发本系统。\n"
    "2. 我们不对本系统作任何明示或默示担保，包括但不限于适销性、特定用途适用性"
    "与不侵权担保。\n"
    "\n"
    "二、您的责任\n"
    "1. 您对在系统中安装的软件与数据负责。\n"
    "2. 不得利用本系统从事侵害他人合法权益的活动。\n"
    "\n"
    "三、安全特性说明\n"
    "1. 启动验证、域隔离与能力控制各自只能解决特定问题，不能单独保证整机安全。\n"
    "2. 解锁启动验证会降低启动链的可信程度，是否解锁由您自行决定并承担后果。\n"
    "3. 请在解除安全限制前理解相关提示。\n"
    "\n"
    "四、更新\n"
    "1. 更新包经过签名验证后才会安装；安装失败可回滚到旧版本。\n";

static const char *const PRIVACY_ZH =
    "Xinux 隐私声明（v1）\n"
    "\n"
    "我们尽量少地处理您的个人数据。以下承诺均可在系统内验证：\n"
    "\n"
    "1. 默认不收集任何遥测数据。遥测默认关闭；关闭时不产生任何外发请求。\n"
    "2. 不上传您的文件内容。本系统不提供强制云端同步；浏览器数据保存在本机。\n"
    "3. 网络访问需要授权。普通应用默认没有任何网络访问权限。\n"
    "4. 权限可以随时撤回。撤回即时生效，无需重启。\n"
    "5. 诊断数据由您主动导出。系统不会后台上传日志。\n"
    "6. 加密密钥不离开设备。主密钥保存在设备的安全区域内。\n"
    "7. 我们不建立用户画像，也不向第三方出售任何数据。\n"
    "\n"
    "如果您在安装时选择了离线模式，本系统在完成安装前不会发起任何网络连接。\n";

static const char *const WELCOME_ZH = "欢迎您使用 X OS！";

static xlegal_doc_t g_doc;
static u32 g_accepted_version;
static u8  g_accepted_digest[XLEGAL_DIGEST_LEN];
static bool_t g_inited;

static u32 slen(const char *s) { u32 n = 0; while (s[n]) n++; return n; }

xstatus_t xlegal_init(void)
{
    g_doc.text_version = XLEGAL_TEXT_VERSION;
    g_doc.locale = XL10N_DEFAULT_LOCALE;
    g_doc.terms = TERMS_ZH;
    g_doc.privacy = PRIVACY_ZH;

    /* 摘要覆盖两份正文，用来证明"同意的是这一版" */
    u32 tl = slen(TERMS_ZH), pl = slen(PRIVACY_ZH);
    u8 full[48];
    /* 简单串联：先条款后隐私，中间不插入分隔符以外的内容，避免歧义 */
    static u8 buf[8192];
    u32 n = 0;
    for (u32 i = 0; i < tl && n < sizeof buf - 1; i++) buf[n++] = (u8)TERMS_ZH[i];
    buf[n++] = 0x00;
    for (u32 i = 0; i < pl && n < sizeof buf - 1; i++) buf[n++] = (u8)PRIVACY_ZH[i];
    xsha384(buf, n, full);
    for (u32 i = 0; i < XLEGAL_DIGEST_LEN; i++) g_doc.digest[i] = full[i];

    g_accepted_version = 0;
    for (u32 i = 0; i < XLEGAL_DIGEST_LEN; i++) g_accepted_digest[i] = 0;
    g_inited = true;
    return XOK;
}

/* 未安装的语言回落到中文基准正文，永不返回空指针 */
const xlegal_doc_t *xlegal_get(const char *locale)
{
    (void)locale;
    if (!g_inited) xlegal_init();
    return &g_doc;
}

xstatus_t xlegal_accept(void)
{
    if (!g_inited) return XE_STATE;
    g_accepted_version = g_doc.text_version;
    for (u32 i = 0; i < XLEGAL_DIGEST_LEN; i++) g_accepted_digest[i] = g_doc.digest[i];
    xssl_record(XSSL_EV_POLICY, g_accepted_version, 0x1E64A1);
    return XOK;
}

bool_t xlegal_accepted(void)
{
    if (!g_inited) return false;
    if (g_accepted_version != g_doc.text_version) return false;   /* 文本变更即失效 */
    for (u32 i = 0; i < XLEGAL_DIGEST_LEN; i++)
        if (g_accepted_digest[i] != g_doc.digest[i]) return false;
    return true;
}

u32 xlegal_accepted_version(void) { return g_accepted_version; }

xstatus_t xlegal_revoke(void)
{
    if (!g_inited) return XE_STATE;
    g_accepted_version = 0;
    for (u32 i = 0; i < XLEGAL_DIGEST_LEN; i++) g_accepted_digest[i] = 0;
    return XOK;
}

const char *xlegal_welcome(void) { return WELCOME_ZH; }
