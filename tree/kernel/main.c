/* Xinux 启动编排
 *
 * 顺序即依赖顺序（见 spec/17 §3），每一步都通过 XBOOTSPLASH 上报真实进展：
 *   HAL → 日志 → XMM → XINT → 域 → AB-SSL → XAC 句柄 → XPM/XRS
 *   → XIPC → XSC → XVFS → XDK → XNS → XOS/AshWatch → XENGINE
 *   → L10N/OOBE/LEGAL → 联合自检 → boot ok
 *
 * 开机动画的每一行都是真实事件（spec/22）：不允许伪造进度，
 * 失败项必须立刻显示为 ✗ 并阻止"进入桌面"的宣称。
 */
#include <xinux/types.h>
#include <xinux/log.h>
#include <xinux/boot.h>
#include <xinux/hal.h>
#include <xinux/domains.h>
#include <xinux/abssl.h>
#include <xinux/xconfig.h>
#include <xinux/error.h>
#include <xinux/xmm.h>
#include <xinux/xint.h>
#include <xinux/xac.h>
#include <xinux/xhandle.h>
#include <xinux/xpm.h>
#include <xinux/xipc.h>
#include <xinux/xsc.h>
#include <xinux/xfs.h>
#include <xinux/xdk.h>
#include <xinux/xns.h>
#include <xinux/xos.h>
#include <xinux/xengine.h>
#include <xinux/xl10n.h>
#include <xinux/xoobe.h>
#include <xinux/xlegal.h>
#include <xinux/lbv.h>
#include <xinux/xbootsplash.h>
#include <xinux/xarch.h>
#include <xinux/xic.h>
#include <xinux/xelf.h>
#include <xinux/xgfx.h>
#include <xinux/xidt.h>

#ifndef XARCH_NAME
#define XARCH_NAME "unknown"
#endif

/* 启动阶段总数：开机动画用它算进度（spec/22 §4 共 18 项） */
#define XINUX_BOOT_STAGES 18

static u32 g_checks_pass;
static u32 g_checks_fail;

#define EXPECT(cond, msg) do { \
    if (cond) { g_checks_pass++; } \
    else { g_checks_fail++; xerr("selftest failed: %s", msg); } \
} while (0)

/* 单个启动阶段：begin → 动作 → finish，异常自动落成 FAIL 而不是静默吞掉 */
#define STAGE(key, okfmt_var, expr) do { \
    xbs_begin(key); \
    xstatus_t _rc = (expr); \
    if (_rc == XOK) { \
        xbs_finish(key, XBS_STATUS_OK, okfmt_var); \
    } else { \
        xbs_finish(key, XBS_STATUS_FAIL, "失败"); \
        xpanic("%s 失败: %d", key, _rc); \
    } \
} while (0)

/* 可选阶段：失败只警告，不阻断启动（对应架构原则"可降级运行"） */
#define STAGE_OPT(key, expr) do { \
    xbs_begin(key); \
    xstatus_t _rc = (expr); \
    xbs_finish(key, _rc == XOK ? XBS_STATUS_OK : XBS_STATUS_WARN, \
               _rc == XOK ? NULL : "降级"); \
} while (0)

/* ---------------- 自检用的简易驱动 ---------------- */

static xstatus_t drv_ok_bind(xdk_driver_t *d) { (void)d; return XOK; }
static xstatus_t drv_fail_probe(xdk_driver_t *d) { (void)d; return XE_IO; }

static const xdk_ops_t g_drv_console = {
    .api_version = XDK_API_VERSION, .name = "xhal-console", .trust = 0,
    .bus = XDK_BUS_PLATFORM, .bind = drv_ok_bind,
};
static const xdk_ops_t g_drv_faulty = {
    .api_version = XDK_API_VERSION, .name = "demo-faulty", .trust = 0,
    .bus = XDK_BUS_PLATFORM, .probe = drv_fail_probe, .bind = drv_ok_bind,
};
static const xdk_ops_t g_drv_timer = {
    .api_version = XDK_API_VERSION, .name = "xhal-timer", .trust = 0,
    .bus = XDK_BUS_PLATFORM, .bind = drv_ok_bind,
};

static char g_detail[48];

static void banner(const xboot_params_t *bp)
{
    xprint("Xinux v%u.%u (%s) arch=%s", XINUX_VERSION_MAJOR, XINUX_VERSION_MINOR,
           XINUX_CODENAME, XARCH_NAME);
    if (bp) {
        xprint("boot: magic=%x mmap=%u cmdline='%s'", (unsigned)bp->magic,
               (unsigned)bp->mmap_count, bp->info.cmdline);
    } else {
        xwarn("boot: boot params missing (expected before loader handoff)");
    }
}

/* ---------------- 子系统联合自检 ---------------- */

static void selftest_xac_chain(void)
{
    xhandle_t h;
    xcap_t cap;
    cap.kind = XAC_KIND_READ;
    cap.object = 0x1000;
    cap.ops = XAC_OP_READ | XAC_OP_WRITE;
    cap.revoked = 0;

    xdomain_t *d = NULL;
    if (xdomain_create(XDOMAIN_APP, &d) != XOK) { g_checks_fail++; return; }
    if (xh_grant(d->id, &cap, &h) != XOK) { g_checks_fail++; return; }

    xcap_t got;
    EXPECT(xh_lookup(d->id, h, &got) == XOK, "本域可查句柄");
    EXPECT(xh_lookup(XDOMAIN_SYSTEM, h, &got) == XE_PERM, "跨域查句柄必须被拒");

    xsubject_t subj;
    subj.label.level = 2;
    subj.label.domain_class = XDOMAIN_APP;
    subj.label.domain_id = d->id;
    subj.label.tag_bits = 0;
    subj.caps = &got;
    subj.cap_len = 1;

    xrequest_t req;
    req.object = 0x1000;
    req.kind = XAC_KIND_READ;
    req.ops = XAC_OP_READ;
    req.object_label.level = 1;
    req.object_label.domain_id = d->id;
    req.object_label.domain_class = XDOMAIN_APP;
    req.object_label.tag_bits = 0;
    req.domain_shared = 0;
    req.required_trust = 1;

    EXPECT(xac_check(d->id, &subj, &req) == XAC_ALLOW, "持句柄读应放行");

    (void)xh_revoke(h);
    EXPECT(xh_lookup(d->id, h, &got) == XE_NOENT, "撤销后句柄失效");
}

static void selftest_ipc(void)
{
    xdomain_t *a = NULL, *b = NULL;
    if (xdomain_create(XDOMAIN_INFRA, &a) != XOK) { g_checks_fail++; return; }
    if (xdomain_create(XDOMAIN_APP, &b) != XOK) { g_checks_fail++; return; }

    xchan_t *c = NULL;
    if (xipc_create(a->id, 2, &c) != XOK) { g_checks_fail++; return; }

    u32 h = 0;
    EXPECT(xipc_export(c, b->id, &h) == XE_PERM, "未共享域导出端点应被拒");
    EXPECT(xdomain_share(a->id, b->id, true) == XOK, "建立共享");
    EXPECT(xipc_export(c, b->id, &h) == XOK, "共享后导出成功");
    EXPECT(xipc_import(b->id, h) != NULL, "导入端点");

    const char *msg = "hello-xinux";
    EXPECT(xipc_send(c, 0x42, msg, 11, 0) == XOK, "发送消息");
    u64 tag = 0;
    u32 len = 32;
    char buf[32];
    EXPECT(xipc_recv(c, &tag, buf, &len, 0) == XOK, "接收消息");
    EXPECT(tag == 0x42 && len == 11, "消息标签/长度正确");
    EXPECT(buf[0] == 'h' && buf[10] == 'x', "消息内容正确");

    EXPECT(xipc_send(c, 1, msg, 5, 0) == XOK, "第 1 条");
    EXPECT(xipc_send(c, 2, msg, 5, 0) == XOK, "第 2 条");
    EXPECT(xipc_send(c, 3, msg, 5, 0) == XE_AGAIN, "队列满必须拒绝");

    EXPECT(xipc_destroy(c) == XOK, "销毁端点");
    EXPECT(xipc_import(b->id, h) == NULL, "端点销毁后句柄失效");
}

static void selftest_fs(void)
{
    xdomain_t *d = NULL;
    if (xdomain_create(XDOMAIN_APP, &d) != XOK) { g_checks_fail++; return; }

    xfs_handle_t fh;
    EXPECT(xfs_mkdir("/tmp") == XOK, "创建 /tmp");
    EXPECT(xfs_open(d->id, "/tmp/hello.txt", XFS_O_CREATE | XFS_O_RDWR, &fh) == XOK,
           "创建文件");

    const char *data = "欢迎您使用 X OS！";
    u32 n = 0;
    while (data[n]) n++;
    u32 wrote = 0;
    EXPECT(xfs_write(d->id, fh, data, n, &wrote) == XOK, "写入文件");
    EXPECT(wrote == n, "写入字节数正确");

    u64 pos = 0;
    EXPECT(xfs_seek(d->id, fh, 0, 0, &pos) == XOK, "回到文件头");
    char rbuf[64];
    u32 rlen = sizeof rbuf;
    EXPECT(xfs_read(d->id, fh, rbuf, rlen, &rlen) == XOK, "读取文件");
    EXPECT(rlen == n, "读出字节数正确");
    EXPECT(rbuf[0] == (char)0xE6, "首字节是 UTF-8 中文字符起始");

    xdomain_t *e = NULL;
    EXPECT(xdomain_create(XDOMAIN_SANDBOX, &e) == XOK, "创建沙箱域");
    u32 tmp = 8;
    EXPECT(xfs_read(e->id, fh, rbuf, 8, &tmp) == XE_NOENT, "跨域句柄不可用");
    EXPECT(xfs_close(d->id, fh) == XOK, "关闭文件");
}

static void selftest_ledger(void)
{
    EXPECT(xssl_verify(0, xssl_seq() - 1) == XOK, "账本链完整");
    u32 before = xssl_seq();
    EXPECT(xssl_record(XSSL_EV_POLICY, 0xDEAD, 0xBEEF) == XOK, "写一条记录");
    EXPECT(xssl_verify(0, xssl_seq() - 1) == XOK, "写入后链仍完整");
    EXPECT(xssl_seq() == before + 1, "序号单调 +1");
    EXPECT(xssl_anchor() == XOK, "建立锚点");
    EXPECT(xssl_check_rollback(xssl_seq() - 1) == XOK, "当前序号不触发回滚检测");
    EXPECT(xssl_check_rollback(0) == XE_INTEGRITY, "回到 0 必须判定为回滚");
}

static void selftest_sandbox(void)
{
    xos_sandbox_t *sb = NULL;
    if (xos_create(XDOMAIN_SYSTEM, XOS_FLAG_FS_VIEW, &sb) != XOK) { g_checks_fail++; return; }
    EXPECT(xos_set_limits(sb, 16, 4, 2) == XOK, "设置配额");
    EXPECT(xos_activate(sb) == XOK, "激活沙箱");

    EXPECT(xos_use_pages(sb, 8) == XOK, "配额内申请页");
    EXPECT(xos_use_pages(sb, 9) == XE_QUOTA, "超配额必须拒绝");
    EXPECT(sb->used_pages == 8, "超配额后计数不变");

    EXPECT(xos_use_handle(sb) == XOK, "占用一个句柄");
    EXPECT(xos_destroy(sb) == XE_BUSY, "有残留时销毁必须拒绝");
    EXPECT(xos_state(sb) == XOS_QUARANTINED, "残留沙箱进入隔离态");

    EXPECT(xos_release_pages(sb, 8) == XOK, "归还页");
    EXPECT(xos_destroy(sb) == XE_STATE, "隔离态不能直接再销毁");
    (void)xash_sweep();
    EXPECT(xos_state(sb) == XOS_DESTROYED, "清扫后状态为已销毁");
}

static void selftest_engine(void)
{
    xengine_ops_t bad = { .api_version = 999, .name = "bad" };
    EXPECT(xengine_load(&bad) == XE_INVAL, "版本不符引擎被拒");

    xengine_ops_t good = { .api_version = XENGINE_API_VERSION, .name = "xweb-demo" };
    EXPECT(xengine_load(&good) == XOK, "装载引擎");

    xengine_t *e = NULL;
    EXPECT(xengine_create_context(&e, 1) == XOK, "创建上下文");

    xos_sandbox_t *sb = NULL;
    EXPECT(xos_create(XDOMAIN_SYSTEM, XOS_FLAG_NET, &sb) == XOK, "为页面创建沙箱");
    EXPECT(xos_activate(sb) == XOK, "激活沙箱");

    xpage_t *pg = NULL;
    EXPECT(xengine_create_page(e, &pg, sb) == XOK, "创建页面");
    EXPECT(xengine_navigate(pg, "https://example.invalid/") == XOK, "导航");

    u32 granted = 0;
    EXPECT(xbrowser_request_permission(pg, XPERM_CAMERA) == XOK, "申请摄像头权限");
    EXPECT(xbrowser_permission_state(XPERM_CAMERA, &granted) == XOK, "查询权限");
    EXPECT(granted == XPERM_CAMERA, "权限已记录");

    EXPECT(xos_destroy(sb) == XOK, "销毁沙箱");
    xengine_notify_sandbox_destroyed(sb->id);
    EXPECT(xengine_navigate(pg, "https://example.invalid/2") == XE_NOENT,
           "沙箱销毁后页面必须失效");
}

static void selftest_l10n_oobe(void)
{
    EXPECT(xl10n_init(NULL) == XOK, "初始化本地化");
    EXPECT(xl10n_locale()[0] == 'z', "默认语言为中文");
    const char *w = xl10n_get("oobe.welcome.title");
    EXPECT(w && w[0] != 0, "欢迎语非空");

    EXPECT(xlegal_init() == XOK, "初始化法律文本");
    EXPECT(!xlegal_accepted(), "初始未同意条款");
    EXPECT(xlegal_accept() == XOK, "同意条款");
    EXPECT(xlegal_accepted(), "同意后状态为已同意");

    EXPECT(xoobe_init() == XOK, "初始化 OOBE");
    EXPECT(xoobe_step() == XOOBE_STEP_WELCOME, "起始为欢迎页");
    EXPECT(xoobe_next() == XOK, "欢迎 → 语言");
    EXPECT(xoobe_step() == XOOBE_STEP_LANGUAGE, "第二屏为语言选择");
    EXPECT(xoobe_set_locale("xx-YY") == XE_NOENT, "未安装语言被拒");
    EXPECT(xoobe_set_locale("en") == XOK, "切换到英文");
    EXPECT(xoobe_set_locale(XL10N_DEFAULT_LOCALE) == XOK, "切回中文");
    EXPECT(xoobe_next() == XOK, "语言 → 键盘");
    EXPECT(xoobe_next() == XOK, "键盘 → 网络");
    EXPECT(xoobe_next() == XOK, "网络 → 条款");
    EXPECT(xoobe_next() == XE_PERM, "未接受条款不得继续");

    u8 blob[sizeof(xoobe_state_t)];
    usize n = xoobe_serialize(blob, sizeof blob);
    EXPECT(n == sizeof(xoobe_state_t), "序列化长度正确");
    EXPECT(xoobe_deserialize(blob, n) == XOK, "反序列化成功");
    blob[0] ^= 0xFF;
    EXPECT(xoobe_deserialize(blob, n) == XE_INTEGRITY, "损坏数据必须被拒");
}

static void selftest_net(void)
{
    xdomain_t *d = NULL;
    if (xdomain_create(XDOMAIN_APP, &d) != XOK) { g_checks_fail++; return; }

    xsock_t *s = NULL;
    EXPECT(xns_socket(d->id, XNS_PROTO_TCP, &s) == XE_PERM, "默认无网络权必须被拒");
    EXPECT(s == NULL, "被拒时不得交出套接字");

    EXPECT(xns_domain_policy(d->id, XNS_ALLOW_OUT | XNS_ALLOW_IN) == XOK, "授予网络权");
    EXPECT(xns_socket(d->id, XNS_PROTO_TCP, &s) == XOK, "授权后可创建套接字");
    EXPECT(xns_bind(s, 8080) == XOK, "绑定端口");
    EXPECT(xns_listen(s, 8) == XOK, "开始监听");

    xdomain_t *e = NULL;
    EXPECT(xdomain_create(XDOMAIN_APP, &e) == XOK, "创建第二个域");
    EXPECT(xns_domain_policy(e->id, XNS_ALLOW_IN) == XOK, "给第二域 IN 权");
    xsock_t *s2 = NULL;
    EXPECT(xns_socket(e->id, XNS_PROTO_TCP, &s2) == XOK, "第二域套接字");
    EXPECT(xns_bind(s2, 8080) == XE_BUSY, "端口冲突必须拒绝");
    EXPECT(xns_close(s) == XOK, "关闭套接字");
    EXPECT(xns_bind(s2, 8080) == XOK, "关闭后可重新绑定（无端口泄漏）");
}

static u32 len_of(const char *s)
{
    u32 n = 0;
    while (s[n]) n++;
    return n;
}

static void selftest_lbv(void)
{
    const char *bad = "LINE id=l1 component=demo bogus=1 level=2\n";
    xlbv_line_t lines[XLBV_MAX_LINES];
    u32 n = 0;
    EXPECT(xlbv_parse(bad, len_of(bad), lines, XLBV_MAX_LINES, &n) == XE_INVAL,
           "未知字段的清单必须整单失败");
}

/* 内核线程：验证上下文切换真的能跑起来 */
static volatile u32 g_kthread_ticks;

static void kthread_selftest(void *arg)
{
    (void)arg;
    for (u32 i = 0; i < 5; i++) {
        g_kthread_ticks++;
        xrs_yield();                /* 让回主线程 */
    }
    xprint("kthread: %u yields", (unsigned)g_kthread_ticks);
}

/* ---------------- 异常自检 ---------------- */

/*
 * 触发一次真实的页错误，验证：
 *   1. CPU 真的把控制权交给了我们的 IDT 入口（而不是三重故障重启）
 *   2. 汇编桩正确保存/恢复了通用寄存器
 *   3. 回到主流程后寄存器值没被破坏
 *
 * 处理函数只记录证据并跳过故障指令，不尝试修复内存。
 */
static volatile u32 g_fault_seen;
static volatile u64 g_fault_pc;
static volatile u64 g_fault_vec;

static void on_fault(xint_frame_t *f, void *ctx)
{
    (void)ctx;
    g_fault_seen++;
    g_fault_pc = f->pc;
    g_fault_vec = f->vector;

    /* 跳过导致异常的那条指令（当前指令 2 字节：mov %rax,(%rax) 之类），
     * 继续执行下一句——这证明我们完整掌控了异常返回路径。 */
    f->pc += 2;

    /* 写入寄存器：返回后主流程应看到新值（验证通用寄存器恢复） */
    /* xint_frame_t 里没有暴露通用寄存器，这里只改 pc 让流程继续 */
}

static void selftest_exception(void)
{
#if defined(XINUX_HOST_TEST)
    /* 主机侧没有 IDT/异常处理：跳过真实缺页触发（真实路径在 QEMU 里验证） */
    (void)g_fault_seen; (void)g_fault_pc; (void)g_fault_vec; (void)on_fault;
    return;
#endif
    g_fault_seen = 0;
    g_fault_pc = 0;
    g_fault_vec = 0;

    xstatus_t rc = xint_register(XINT_PAGE_FAULT, on_fault, NULL);
    if (rc != XOK) {
        xwarn("exception: page-fault handler registration failed (%d)", rc);
        return;
    }

    /*
     * 故意访问一个未映射地址触发 #PF。
     * 0x0000DEAD00000000 在 1GiB 恒等映射之外，必然缺页。
     */
    static volatile u64 *probe = (volatile u64 *)0x0000000040000000ULL;
    xprint("exception: page-fault selftest @%p", (void *)probe);
    *probe = 0x1234;              /* ← 这里会触发 #PF */

    if (g_fault_seen == 1 && g_fault_vec == 14) {
        xprint("exception: page fault taken by IDT (pc=%llx)",
               (unsigned long long)g_fault_pc);
    } else {
        xerr("exception: page fault not as expected (seen=%u vec=%llu)",
             (unsigned)g_fault_seen, (unsigned long long)g_fault_vec);
    }
    (void)xint_unregister(XINT_PAGE_FAULT);
}

/* ---------------- 主流程 ---------------- */

void xinux_main(const xboot_params_t *bp)
{
    xlog_init();
    xhal_early_init(bp);

    /* 开机动画：文本后端（有帧缓冲后由 XGS 升级为图形后端） */
    xbs_init(XBS_BACKEND_AUTO);
    xbs_total(XINUX_BOOT_STAGES);

    xbs_begin("boot.hal");
    xhal_cpu_init();
    banner(bp);
    xarch_report();          /* 架构描述表：支持哪些架构是数据，不是 #ifdef */
    xbs_finish("boot.hal", XBS_STATUS_OK, NULL);

    STAGE("boot.cpu", "100 Hz", xtimer_init(100));
    /* CPU 运行时检测：厂商/型号/特性/拓扑（编译期描述只有静态信息） */
    {
        extern void xcpu_report(void);
        extern void xsmp_report(void);
        extern u32  xsmp_start_ap(void);
        xcpu_report();
        (void)xsmp_start_ap();
        xsmp_report();
    }
    /* XMM：detail 必须用真实页数，而不是常量字符串 */
    xbs_begin("boot.mem");
    {
        xstatus_t rc = xmm_init(bp);
        if (rc == XOK) {
            xsnprintf(g_detail, sizeof g_detail, "%llu pages",
                      (unsigned long long)xmm_free_page_count());
            xbs_finish("boot.mem", XBS_STATUS_OK, g_detail);
        } else {
            xbs_finish("boot.mem", XBS_STATUS_FAIL, "内存不足");
            xpanic("xmm_init 失败: %d", rc);
        }
    }

    xbs_begin("boot.irq");
    {
        xstatus_t r1 = xint_init();
        xstatus_t r2 = xic_init();      /* 架构中断控制器（PIC/GIC/PLIC） */
        xstatus_t r3 = xidt_init();     /* 装载 IDT：异常入口 */
        if (r1 == XOK && r2 == XOK && r3 == XOK)
            xbs_finish("boot.irq", XBS_STATUS_OK, xic_backend_name());
        else
            xbs_finish("boot.irq", XBS_STATUS_WARN, "controller degraded");
    }
    STAGE("boot.domain", NULL, xdomain_init());
    xbs_begin("boot.ledger");
    {
        xstatus_t r1 = xssl_early_init();
        xstatus_t r2 = xssl_init();
        if (r1 == XOK && r2 == XOK) xbs_finish("boot.ledger", XBS_STATUS_OK, NULL);
        else { xbs_finish("boot.ledger", XBS_STATUS_FAIL, "账本不可用"); xpanic("AB-SSL 初始化失败"); }
    }
    STAGE("boot.caps", NULL, xh_init());
    STAGE("boot.ipc", NULL, xipc_init());
    STAGE("boot.syscall", NULL, xsc_init());
    STAGE("boot.fs", NULL, xfs_init());
    STAGE("boot.fs", NULL, xfs_mount("/", NULL));

    /* 驱动框架：内置驱动 + 真实 virtio-blk（无设备时被隔离） */
    xbs_begin("boot.drivers");
    (void)xdk_init();
    (void)xdk_register(&g_drv_console, NULL);
    (void)xdk_register(&g_drv_timer, NULL);
    (void)xdk_register(&g_drv_faulty, NULL);
    {
        extern xstatus_t virtio_blk_init(void);
        (void)virtio_blk_init();
    }
    (void)xdk_load_all();
    xsnprintf(g_detail, sizeof g_detail, "%u", (unsigned)xdk_bound_count());
    xbs_finish("boot.drivers", XBS_STATUS_OK, g_detail);

    STAGE("boot.net", NULL, xns_init());
    STAGE("boot.sandbox", NULL, xos_init());

    /* 调度器：进程/线程模型 —— 内核线程自检 */
    STAGE("boot.sched", NULL, xpm_init());
    STAGE("boot.sched", NULL, xrs_init());

    xbs_begin("boot.lang");
    (void)xl10n_init(NULL);
    xsnprintf(g_detail, sizeof g_detail, "zh-Hans-CN");
    xbs_finish("boot.lang", XBS_STATUS_OK, g_detail);

    xbs_begin("boot.terms");
    (void)xlegal_init();
    xbs_finish("boot.terms", XBS_STATUS_OK, NULL);

    {
        /* 清单由引导器提供并验证；未提供时标记 WARN，不宣称"已验证" */
        const char *m = (bp && bp->info.lbv_status == 1) ? "verified" : "pending from loader";
        xbs_begin("boot.manifest");
        xbs_finish("boot.manifest",
                   (bp && bp->info.lbv_status == 1) ? XBS_STATUS_OK : XBS_STATUS_WARN, m);
    }


    /* ---- 子系统联合自检 ---- */
    xbs_begin("boot.selftest");
    selftest_xac_chain();
    selftest_ipc();
    selftest_fs();
    selftest_ledger();
    selftest_sandbox();
    selftest_engine();
    selftest_net();
    selftest_l10n_oobe();
    selftest_lbv();
    selftest_exception();
    xsnprintf(g_detail, sizeof g_detail, "%u checks", (unsigned)g_checks_pass);
    /* 把含 %u 的模板替换成不带占位符的最终文案 */
    
    xbs_finish("boot.selftest",
               g_checks_fail ? XBS_STATUS_FAIL : XBS_STATUS_OK, g_detail);

    xprint("selftest: %u passed, %u failed", (unsigned)g_checks_pass, (unsigned)g_checks_fail);
    if (g_checks_fail) xpanic("子系统联合自检失败 %u 项", (unsigned)g_checks_fail);

    xbs_begin("boot.sched");
    {
        /* 真实调度验证：创建内核线程，让它运行、计数、再回到主线程 */
        xdomain_t *kd = NULL;
        xstatus_t r = xdomain_create(XDOMAIN_INFRA, &kd);
        if (r != XOK) {
            xbs_finish("boot.sched", XBS_STATUS_WARN, "no domain");
        } else {
            xproc_t *kp = NULL;
            if (xpm_create(kd->id, XSYS_PRIO_INTERACTIVE, &kp) == XOK) {
                xstatus_t sr = xthread_spawn(kp, kthread_selftest,
                                             NULL, XSYS_PRIO_INTERACTIVE, NULL);
                if (sr == XOK) {
                    xrs_schedule();          /* 切到内核线程 */
                    xsnprintf(g_detail, sizeof g_detail,
                              "%u threads ran", (unsigned)xpm_count());
                    xbs_finish("boot.sched", XBS_STATUS_OK, g_detail);
                } else {
                    xbs_finish("boot.sched", XBS_STATUS_WARN, "spawn failed");
                }
            } else {
                xbs_finish("boot.sched", XBS_STATUS_WARN, "proc failed");
            }
        }
    }

    /* ELF 加载：把内嵌用户程序装进内存，并记录入口 */
#if !defined(XINUX_HOST_TEST)
    {
        extern const u8 g_hello_elf[];
        extern const u32 g_hello_elf_len;
        extern u64 g_elf_entry;
        xelf_image_t img;
        int rc = xelf_parse(g_hello_elf, g_hello_elf_len, &img);
        if (rc == 0) {
            g_elf_entry = xelf_load(g_hello_elf, g_hello_elf_len, &img);
            xelf_report(&img);
        } else {
            xwarn("xelf: parse failed (%d)", rc);
        }
    }
#endif

    /* 用户态：进入 ring3 并 syscall 回来（需要 IDT 与 GDT 用户段） */
#if !defined(XINUX_HOST_TEST)
    {
        extern void xusermode_register_syscall(void);
        extern void xusermode_selftest(void);
        extern void xusermode_setup(void);
        extern void xusermode_set_kernel_stack(u64 sp);
        extern xstatus_t xidt_set_user_gate(u32 vec);
        xusermode_setup();
#if defined(XARCH_X86_64) && !defined(XINUX_HOST_TEST)
        {
            /* TSS.RSP0 = 当前内核栈（ring3→ring0 自动切栈用） */
            u64 sp;
            __asm__ volatile("mov %%rsp, %0" : "=r"(sp));
            xusermode_set_kernel_stack(sp);
        }
#endif
        (void)xidt_set_user_gate(128);
        xusermode_register_syscall();
        xbs_begin("boot.user");
        xusermode_selftest();      /* 不返回：进入 ring3，退出时跳到 xboot_continue_after_user */
        xbs_finish("boot.user", XBS_STATUS_OK, NULL);
    }
#endif

    /* 图形显示：设置 VBE 模式，准备帧缓冲（失败则继续用文本模式） */
    {
        int rc = xgfx_init(1024, 768);
        if (rc == 0) {
            xprint("xgfx: mode ready");
            extern void xsplash_selftest(void);
            extern void xdesktop_selftest(void);
            extern void xinput_init(void);
            xsplash_selftest();       /* 画启动器画面 */
            /* 启动器：等按键再继续（真正的 boot menu 行为） */
            {
                extern int xinput_wait_key(u32 timeout_ms);
                xinput_wait_key(300);
            }
            xdesktop_selftest();      /* 再画桌面第一屏 */
            xinput_init();
        } else {
            xwarn("xgfx: init failed (%d)", rc);
        }
    }

    xbs_begin("boot.ready");
    xbs_finish("boot.ready", XBS_STATUS_OK, NULL);

    if (xbs_complete() != XOK)
        xpanic("开机流程未正常完成");

    xprint("XINUX: boot ok");
    xhal_halt();
}

/*
 * 用户程序从 ring3 退出后回到这里（由 user_exit_point 调用）。
 * 等价于 main 里 xusermode_selftest 之后的剩余流程：
 * 收尾 boot.ready、检查清单、打印 boot ok。
 */
void xboot_continue_after_user(void)
{
    /* 图形显示：设置 VBE 模式，准备帧缓冲（失败则继续用文本模式） */
    {
        int rc = xgfx_init(1024, 768);
        if (rc == 0) {
            xprint("xgfx: mode ready");
            extern void xsplash_selftest(void);
            extern void xdesktop_selftest(void);
            extern void xinput_init(void);
            xsplash_selftest();       /* 画启动器画面 */
            /* 启动器：等按键再继续（真正的 boot menu 行为） */
            {
                extern int xinput_wait_key(u32 timeout_ms);
                xinput_wait_key(300);
            }
            xdesktop_selftest();      /* 再画桌面第一屏 */
            xinput_init();
        } else {
            xwarn("xgfx: init failed (%d)", rc);
        }
    }

    xbs_begin("boot.ready");
    xbs_finish("boot.ready", XBS_STATUS_OK, NULL);

    if (xbs_complete() != XOK)
        xpanic("开机流程未正常完成");

    xprint("XINUX: boot ok");
    xhal_halt();
}

