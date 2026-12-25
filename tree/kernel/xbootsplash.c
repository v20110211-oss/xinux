/* XBOOTSPLASH —— 开机动画实现（纯终端风格，spec/22 + spec/23）
 *
 * 形态：顶部大号 XINUX 字符画 + 下方英文自检日志。无玻璃、无模糊、无进度条。
 *
 * 设计要点：
 *   * 一行 = 一个真实内核事件；同一 key 只允许出现一次，防止重复计数。
 *   * 进行中的行原地覆写标记，不重复打印新行（终端里更易读）。
 *   * 失败项立即显示 [FAIL] 并置位 xbs_failed()，之后不得宣称 boot complete。
 *   * 文案固定英文：开机阶段 XL10N 尚未初始化（boot.lang 本身就在序列中间），
 *     此时无法安全取到目标语言表。桌面/OOBE 阶段由 XL10N 接管（默认简体中文）。
 */
#include <xinux/xbootsplash.h>
#include <xinux/log.h>
#include <xinux/hal.h>
#include <xinux/xconfig.h>

typedef struct {
    char key[24];
    char text[64];
    char detail[XBS_MAX_DETAIL];
    u8   status;
    u8   used;
    u16  _pad;
} xbs_line_t;

static xbs_line_t g_lines[XBS_MAX_LINES];
static u32 g_count;
static u32 g_capacity;
static u32 g_done;
static bool_t g_failed;
static bool_t g_inited;
static bool_t g_complete;
static bool_t g_pending;      /* 当前行已打印但未换行（等待覆写标记） */
static xbs_render_fn g_render;

/* ---------------- 英文文案（开机阶段固定英文，见 spec/23 §5） ---------------- */

static const struct { const char *key; const char *text; } g_boot_text[] = {
    { "boot.hal",      "hardware abstraction layer" },
    { "boot.cpu",      "cpu and timers ready" },
    { "boot.mem",      "memory" },
    { "boot.irq",      "exception and irq vectors installed" },
    { "boot.domain",   "security domains established" },
    { "boot.ledger",   "encrypted state ledger engaged" },
    { "boot.caps",     "capabilities and access control ready" },
    { "boot.ipc",      "inter-process communication ready" },
    { "boot.syscall",  "system call entry ready" },
    { "boot.fs",       "file system mounted" },
    { "boot.drivers",  "device drivers bound" },
    { "boot.net",      "network stack ready" },
    { "boot.sandbox",  "sandbox services ready" },
    { "boot.lang",     "language" },
    { "boot.terms",    "legal terms loaded" },
    { "boot.manifest", "boot manifest" },
    { "boot.selftest", "subsystem self-test" },
    { "boot.ready",    "entering desktop" },
};

/* ---------------- 小工具 ---------------- */

static int seq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static void scopy(char *d, usize cap, const char *s)
{
    usize i = 0;
    if (!cap) return;
    if (s) for (; s[i] && i + 1 < cap; i++) d[i] = s[i];
    d[i] = 0;
}

static const char *boot_text(const char *key)
{
    for (usize i = 0; i < sizeof g_boot_text / sizeof g_boot_text[0]; i++)
        if (!seq(g_boot_text[i].key, key)) return g_boot_text[i].text;
    return key;      /* 未登记的键直接显示键名，绝不留空 */
}

/* 状态标记固定 6 列，保证日志列对齐 */
static const char *mark(xbs_status_t st)
{
    switch (st) {
    case XBS_STATUS_OK:   return "[ OK ]";
    case XBS_STATUS_WARN: return "[WARN]";
    case XBS_STATUS_FAIL: return "[FAIL]";
    default:              return "[ .. ]";
    }
}

/* 复写当前行：不换行输出前缀，由调用方补正文与换行 */
static void print_prefix(xbs_status_t st)
{
    console_puts("  ");
    console_puts(mark(st));
    console_puts(" ");
}

/* ---------------- 字符画 ---------------- */

static void print_logo(void)
{
    /* 大号块字符字符画：5 行高，80 列内可完整显示 */
    console_puts("\r\n");
    console_puts("  ██   ██ ██ ███    ██ ██   ██ ██   ██\r\n");
    console_puts("   ██ ██  ██ ████   ██ ██   ██  ██ ██\r\n");
    console_puts("    ███   ██ ██ ██  ██ ██   ██   ███\r\n");
    console_puts("   ██ ██  ██ ██  ██ ██ ██   ██  ██ ██\r\n");
    console_puts("  ██   ██ ██ ██   ████  █████  ██   ██\r\n");
    console_puts("\r\n");
    console_puts("            Xinux 0.1  (draft)\r\n");
    console_puts("  ────────────────────────────────────────────────\r\n");
    console_puts("\r\n");
}

/* 纯 ASCII 版字符画（串口/无块字符支持时使用） */
void xbs_logo_ascii(void)
{
    console_puts("\r\n");
    console_puts("   #   # ### #   # #   # #   #\r\n");
    console_puts("    # #   #  ##  # #   #  # #\r\n");
    console_puts("     #    #  # # # #   #   #\r\n");
    console_puts("    # #   #  #  ## #   #  # #\r\n");
    console_puts("   #   # ### #   #  # #  #   #\r\n");
    console_puts("\r\n");
}

/* ---------------- 初始化 ---------------- */

xstatus_t xbs_init(xbs_backend_t backend)
{
    for (u32 i = 0; i < XBS_MAX_LINES; i++)
        for (usize k = 0; k < sizeof g_lines[i]; k++) ((u8 *)&g_lines[i])[k] = 0;
    g_count = 0;
    g_capacity = 0;
    g_done = 0;
    g_failed = false;
    g_complete = false;
    g_pending = false;
    g_inited = true;
    (void)backend;      /* 只有终端后端；图形后端留待 XGS */

    print_logo();
    return XOK;
}

xstatus_t xbs_total(u32 count)
{
    if (!g_inited) return XE_STATE;
    if (!count || count > XBS_MAX_LINES) return XE_RANGE;
    g_capacity = count;
    return XOK;
}

xbs_backend_t xbs_backend(void) { return XBS_BACKEND_TEXT; }
void xbs_set_renderer(xbs_render_fn fn) { g_render = fn; }

/* ---------------- 行管理 ---------------- */

static xbs_line_t *find(const char *key)
{
    for (u32 i = 0; i < g_count; i++)
        if (g_lines[i].used && !seq(g_lines[i].key, key)) return &g_lines[i];
    return NULL;
}

static xbs_line_t *append(const char *key)
{
    if (g_count >= XBS_MAX_LINES) return NULL;
    xbs_line_t *l = &g_lines[g_count++];
    for (usize k = 0; k < sizeof *l; k++) ((u8 *)l)[k] = 0;
    l->used = 1;
    l->status = XBS_STATUS_RUN;
    scopy(l->key, sizeof l->key, key);
    return l;
}

static xstatus_t begin_text(const char *key, const char *text)
{
    if (!g_inited) return XE_STATE;
    if (g_complete) return XE_STATE;
    if (!key || !text) return XE_INVAL;
    if (find(key)) return XE_EXIST;

    xbs_line_t *l = append(key);
    if (!l) return XE_QUOTA;
    scopy(l->text, sizeof l->text, text);

    /* 开始：整行打印（含换行），完成时通过 detail 追加结果行 */
    print_prefix(XBS_STATUS_RUN);
    console_puts(l->text);
    console_puts("\r\n");
    return XOK;
}

xstatus_t xbs_begin(const char *key)
{
    if (!key) return XE_INVAL;
    return begin_text(key, boot_text(key));
}

xstatus_t xbs_begin_fmt(const char *key, const char *fmt, ...)
{
    if (!g_inited) return XE_STATE;
    if (!key || !fmt) return XE_INVAL;
    if (g_complete) return XE_STATE;

    char text[64];
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    xvsnprintf(text, sizeof text, fmt, ap);
    __builtin_va_end(ap);

    xbs_line_t *l = find(key);
    if (l) {
        if (l->status != XBS_STATUS_RUN) return XE_STATE;
        scopy(l->text, sizeof l->text, text);
        return XOK;
    }
    return begin_text(key, text);
}

xstatus_t xbs_rename(const char *key, const char *fmt, ...)
{
    if (!g_inited) return XE_STATE;
    if (!key || !fmt) return XE_INVAL;
    xbs_line_t *l = find(key);
    if (!l) return XE_NOENT;
    if (l->status != XBS_STATUS_RUN) return XE_STATE;

    char text[64];
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    xvsnprintf(text, sizeof text, fmt, ap);
    __builtin_va_end(ap);
    scopy(l->text, sizeof l->text, text);
    return XOK;
}

xstatus_t xbs_finish(const char *key, xbs_status_t st, const char *detail)
{
    if (!g_inited) return XE_STATE;
    if (!key) return XE_INVAL;
    if (st > XBS_STATUS_FAIL) return XE_INVAL;

    xbs_line_t *l = find(key);
    if (!l) return XE_NOENT;                 /* 未 begin 就 finish：调用方 bug */
    if (l->status != XBS_STATUS_RUN) return XE_STATE;   /* 已终结项不得改写 */

    l->status = (u8)st;
    scopy(l->detail, sizeof l->detail, detail);

    if (st != XBS_STATUS_FAIL) g_done++;
    else g_failed = true;

    /* 结果行：标记 + 文案 + 可选 detail */
    print_prefix(st);
    console_puts(l->text);
    if (l->detail[0]) {
        console_puts(": ");
        console_puts(l->detail);
    }
    console_puts("\r\n");
    g_pending = false;

    if (g_render) g_render();
    return XOK;
}

/* ---------------- 查询 ---------------- */

u32 xbs_progress_pct(void)
{
    if (!g_capacity) {
        if (!g_count) return 0;
        u32 pct = (g_done * 100u) / g_count;
        return pct > 99u ? 99u : pct;
    }
    u32 pct = (g_done * 100u) / g_capacity;
    return pct > 100u ? 100u : pct;
}

u32 xbs_line_count(void) { return g_count; }

const char *xbs_line_text(u32 idx)
{
    if (idx >= g_count) return NULL;
    return g_lines[idx].text;
}

xbs_status_t xbs_line_status(u32 idx)
{
    if (idx >= g_count) return XBS_STATUS_FAIL;
    return (xbs_status_t)g_lines[idx].status;
}

bool_t xbs_failed(void) { return g_failed; }

u32 xbs_visible_lines(void)
{
    return g_count < XBS_VISIBLE_LINES ? g_count : XBS_VISIBLE_LINES;
}

/* 失败的阶段名（用于 boot failed at: ...） */
const char *xbs_failed_stage(void)
{
    for (u32 i = 0; i < g_count; i++)
        if (g_lines[i].status == XBS_STATUS_FAIL) return g_lines[i].text;
    return NULL;
}

xstatus_t xbs_complete(void)
{
    if (!g_inited) return XE_STATE;
    if (g_failed) {
        const char *st = xbs_failed_stage();
        console_puts("\r\n  boot failed at: ");
        console_puts(st ? st : "unknown stage");
        console_puts("\r\n  entering recovery\r\n");
        return XE_STATE;
    }
    g_complete = true;
    console_puts("\r\n  boot complete\r\n\r\n");
    if (g_render) g_render();
    return XOK;
}
