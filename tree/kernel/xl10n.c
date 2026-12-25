/* XL10N —— 实现
 *
 * 中文为基准表：所有键先落在 zh-Hans-CN，其他语言按其补齐。
 * 未命中时按 zh → en → 键名 依次回落，保证调用方永远拿到可显示文本。
 */
#include <xinux/xl10n.h>
#include <xinux/log.h>

#define XL10N_MAX_KEYS 512

/* ---------------- 基准表：简体中文 ---------------- */
static const char *const zh_keys[] = {
    "boot.welcome",
    "boot.loading",
    "boot.failed",
    "installer.title",
    "installer.disk.select",
    "installer.disk.confirm_erase",
    "installer.install_now",
    "installer.reboot",
    "desktop.dock.launcher",
    "desktop.dock.settings",
    "desktop.dock.files",
    "settings.language.title",
    "settings.language.default_is_zh",
    "error.permission_denied",
    "error.out_of_memory",
    "error.not_supported",
    "recovery.title",
    "recovery.scan_manifest",
    "recovery.restore",
    "oobe.welcome.title",
    "oobe.welcome.subtitle",
    "oobe.start",
    "oobe.next",
    "oobe.back",
    "oobe.language.title",
    "oobe.language.subtitle",
    "oobe.license.agree",
    "oobe.license.tab_terms",
    "oobe.license.tab_privacy",
    "oobe.license.must_agree",
    "splash.title",
    "splash.subtitle",
    "splash.ok",
    "splash.fail",
    "splash.recovery",
    "boot.hal",
    "boot.cpu",
    "boot.mem",
    "boot.irq",
    "boot.domain",
    "boot.ledger",
    "boot.caps",
    "boot.ipc",
    "boot.syscall",
    "boot.fs",
    "boot.drivers",
    "boot.net",
    "boot.sandbox",
    "boot.lang",
    "boot.terms",
    "boot.manifest",
    "boot.selftest",
    "boot.ready",
    "boot.sched",
    "boot.user",
};

static const char *const zh_values[] = {
    "欢迎使用 Xinux",
    "正在启动……",
    "启动失败，将进入恢复环境",
    "安装 Xinux",
    "选择安装磁盘",
    "确认清除该磁盘上的全部数据？此操作不可撤销。",
    "立即安装",
    "重新启动",
    "启动器",
    "设置",
    "文件",
    "语言",
    "简体中文是系统默认语言",
    "权限不足，操作被拒绝",
    "内存不足",
    "当前系统不支持该操作",
    "恢复环境",
    "正在校验启动清单",
    "恢复可信组件",
    "欢迎您使用 X OS！",
    "开始之前，请先完成几项设置",
    "开始",
    "下一步",
    "上一步",
    "选择你的语言",
    "系统默认使用简体中文，随时可以在设置中更改",
    "我已阅读并同意上述条款与隐私声明",
    "使用条款",
    "隐私声明",
    "请先勾选同意条款才能继续",
    "XINUX",
    "正在启动系统",
    "系统已就绪",
    "启动过程中出现问题",
    "按任意键进入恢复环境",
    "硬件抽象层初始化",
    "CPU 与定时器就绪",
    "内存管理：%llu 页可用",
    "中断与异常向量装载",
    "安全域建立",
    "加密状态账本接管",
    "能力与访问控制就绪",
    "进程间通信就绪",
    "系统调用入口就绪",
    "文件系统挂载",
    "设备驱动绑定 %u 个",
    "网络栈就绪",
    "沙箱服务就绪",
    "语言与本地化：%s",
    "法律条款校验",
    "校验启动清单",
    "子系统联合自检 %u 项",
    "正在进入桌面",
    "调度器与内核线程",
    "用户态入口",
};

/* ---------------- 英文对照表 ---------------- */
static const char *const en_keys[] = {
    "boot.welcome",
    "boot.loading",
    "boot.failed",
    "installer.title",
    "installer.disk.select",
    "installer.disk.confirm_erase",
    "installer.install_now",
    "installer.reboot",
    "desktop.dock.launcher",
    "desktop.dock.settings",
    "desktop.dock.files",
    "settings.language.title",
    "settings.language.default_is_zh",
    "error.permission_denied",
    "error.out_of_memory",
    "error.not_supported",
    "recovery.title",
    "recovery.scan_manifest",
    "recovery.restore",
    "oobe.welcome.title",
    "oobe.welcome.subtitle",
    "oobe.start",
    "oobe.next",
    "oobe.back",
    "oobe.language.title",
    "oobe.language.subtitle",
    "oobe.license.agree",
    "oobe.license.tab_terms",
    "oobe.license.tab_privacy",
    "oobe.license.must_agree",
    "splash.title",
    "splash.subtitle",
    "splash.ok",
    "splash.fail",
    "splash.recovery",
    "boot.hal",
    "boot.cpu",
    "boot.mem",
    "boot.irq",
    "boot.domain",
    "boot.ledger",
    "boot.caps",
    "boot.ipc",
    "boot.syscall",
    "boot.fs",
    "boot.drivers",
    "boot.net",
    "boot.sandbox",
    "boot.lang",
    "boot.terms",
    "boot.manifest",
    "boot.selftest",
    "boot.ready",
    "boot.sched",
    "boot.user",
};

static const char *const en_values[] = {
    "Welcome to Xinux",
    "Starting...",
    "Boot failed, entering recovery environment",
    "Install Xinux",
    "Select install disk",
    "Erase all data on this disk? This cannot be undone.",
    "Install now",
    "Restart",
    "Launcher",
    "Settings",
    "Files",
    "Language",
    "Simplified Chinese is the system default",
    "Permission denied",
    "Out of memory",
    "Operation not supported on this system",
    "Recovery environment",
    "Verifying boot manifest",
    "Restoring trusted components",
    "Welcome to X OS!",
    "Before we begin, let us set a few things up",
    "Get started",
    "Next",
    "Back",
    "Choose your language",
    "Simplified Chinese is the default; you can change it in Settings",
    "I have read and agree to the Terms of Use and Privacy Statement",
    "Terms of Use",
    "Privacy Statement",
    "Please accept the terms to continue",
    "XINUX",
    "Starting up",
    "System ready",
    "A problem occurred during startup",
    "Press any key to enter recovery",
    "Initializing hardware abstraction",
    "CPU and timers ready",
    "Memory: %llu pages available",
    "Exception and IRQ vectors installed",
    "Security domains established",
    "Encrypted state ledger engaged",
    "Capabilities and access control ready",
    "Inter-process communication ready",
    "System call entry ready",
    "File system mounted",
    "%u device drivers bound",
    "Network stack ready",
    "Sandbox services ready",
    "Language: %s",
    "Validating legal terms",
    "Verifying boot manifest",
    "%u subsystem checks passed",
    "Entering desktop",
    "scheduler and kernel threads",
    "user mode entry",
};

static const xl10n_table_t g_builtin_zh = {
    XL10N_DEFAULT_LOCALE, zh_keys, zh_values, (u32)(sizeof zh_keys / sizeof zh_keys[0])
};
static const xl10n_table_t g_builtin_en = {
    XL10N_FALLBACK_LOCALE, en_keys, en_values, (u32)(sizeof en_keys / sizeof en_keys[0])
};

static const xl10n_table_t *g_tables[XL10N_MAX_TABLES];
static u32 g_ntables;
static const xl10n_table_t *g_current;

static int strcmp_c(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static const xl10n_table_t *find_table(const char *locale)
{
    if (!locale) return NULL;
    for (u32 i = 0; i < g_ntables; i++) {
        if (strcmp_c(g_tables[i]->locale, locale) == 0) return g_tables[i];
    }
    return NULL;
}

xstatus_t xl10n_load(const xl10n_table_t *t)
{
    if (!t || !t->locale || !t->keys || !t->values) return XE_INVAL;
    if (t->count > XL10N_MAX_KEYS) return XE_RANGE;
    if (g_ntables >= XL10N_MAX_TABLES) return XE_QUOTA;
    g_tables[g_ntables++] = t;
    return XOK;
}

xstatus_t xl10n_init(const char *preferred)
{
    g_ntables = 0;
    g_current = NULL;

    /* 中文基准表强制首先加载：即便调用方指定英文，中文仍是源语言 */
    xl10n_load(&g_builtin_zh);
    xl10n_load(&g_builtin_en);

    const char *want = (preferred && preferred[0]) ? preferred : XL10N_DEFAULT_LOCALE;
    const xl10n_table_t *t = find_table(want);
    if (!t) {
        /* 请求的语言未安装：回落默认中文，并提示（不报错，保证可用） */
        t = find_table(XL10N_DEFAULT_LOCALE);
        xlog_printf(XLOG_WARN, "l10n: 未安装 %s，使用 %s", want, XL10N_DEFAULT_LOCALE);
    }
    g_current = t;
    return XOK;
}

xstatus_t xl10n_set_locale(const char *locale)
{
    const xl10n_table_t *t = find_table(locale);
    if (!t) return XE_NOENT;
    g_current = t;
    return XOK;
}

const char *xl10n_locale(void)
{
    return g_current ? g_current->locale : XL10N_DEFAULT_LOCALE;
}

u32 xl10n_table_count(void) { return g_ntables; }

const char *xl10n_get_locale(const char *key, const char *locale)
{
    if (!key) return "";
    const xl10n_table_t *t = find_table(locale);
    if (t) {
        for (u32 i = 0; i < t->count; i++)
            if (!strcmp_c(t->keys[i], key)) return t->values[i];
    }
    return NULL;
}

const char *xl10n_get(const char *key)
{
    if (!key) return "";
    /* 1) 当前语言  2) 基准中文  3) 英文  4) 键名 */
    if (g_current) {
        for (u32 i = 0; i < g_current->count; i++)
            if (!strcmp_c(g_current->keys[i], key)) return g_current->values[i];
    }
    const xl10n_table_t *zh = find_table(XL10N_DEFAULT_LOCALE);
    if (zh) for (u32 i = 0; i < zh->count; i++)
        if (!strcmp_c(zh->keys[i], key)) return zh->values[i];
    const xl10n_table_t *en = find_table(XL10N_FALLBACK_LOCALE);
    if (en) for (u32 i = 0; i < en->count; i++)
        if (!strcmp_c(en->keys[i], key)) return en->values[i];
    return key;
}
