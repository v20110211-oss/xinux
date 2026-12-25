/* XSMP —— 多核启动（x86_64 BSP 侧）
 *
 * 本文件实现 BSP 视角的 AP 启动：
 *   1. 枚举可用 APIC ID（MP 浮点指针 / ACPI MADT；没有就返回 1 核）
 *   2. 给每个 AP 分配栈
 *   3. 通过 LAPIC 发送 INIT-SIPI-SIPI 唤醒
 *   4. 等待 AP 报到（超时也继续，不阻塞启动）
 *
 * AP 侧的入口在 asm/x86_64/smp.S（实模式 → 保护模式 → 长模式 → C）。
 */
#include <xinux/xsmp.h>
#include <xinux/xcpu.h>
#include <xinux/log.h>
#include <xinux/xmm.h>
#include <xinux/xarch.h>

static xsmp_cpu_t g_cpus[XSMP_MAX_CPUS];
static u32 g_ncpu = 1;              /* BSP 算一个 */

/* ---------------- MP 浮点指针（BDA 0x40:0x0F 指向它） ---------------- */

typedef struct {
    u32 signature;      /* "_MP_" */
    u32 phys_addr;      /* MP 配置表地址 */
    u8  length;
    u8  spec;
    u8  checksum;
    u8  feature[5];
} mp_fp_t;

static int checksum_ok(const void *p, usize n)
{
    const u8 *b = (const u8 *)p;
    u8 sum = 0;
    for (usize i = 0; i < n; i++) sum = (u8)(sum + b[i]);
    return sum == 0;
}

/*
 * 读取 MP 配置表的处理器数量。
 * 结构较复杂，这里只取表头的本地 APIC 数（偏移 0x22 的关键字段：
 * MP 配置表有 nentries 个条目，逐条按 type 分类数出 processor 条目）。
 */
static u32 mp_count_cpus(void)
{
#if defined(XINUX_HOST_TEST)
    return 1;
#endif
    /* 通过 0x40:0x0F 找到 MP 浮点指针（简化：仅在低内存内有效） */
    /* 从绝对地址 0x400 读 MP 浮点指针：用内联汇编，避免编译器按数组越界丢弃 */
    u32 mp_ptr_val = 0;
    __asm__ volatile("movl 0x400, %0" : "=r"(mp_ptr_val));
    if (mp_ptr_val == 0) return 1;

    mp_fp_t *fp = (mp_fp_t *)(unsigned long)mp_ptr_val;
    if (fp->signature != 0x5F504D5F) return 1;   /* "_MP_" */
    if (!checksum_ok(fp, fp->length)) return 1;

    u8 *cfg = (u8 *)(unsigned long)fp->phys_addr;
    if (!cfg || cfg[0] != 'P' || cfg[1] != 'C' || cfg[2] != 'M' || cfg[3] != 'P') return 1;
    if (!checksum_ok(cfg, cfg[4] * 16)) return 1;

    u16 nentries = *(u16 *)(cfg + 0x22);
    u8 *entry = cfg + 0x2C;
    u32 count = 0;
    for (u16 i = 0; i < nentries; i++) {
        u8 type = entry[0];
        if (type == 0) count++;        /* processor 条目 */
        entry += entry[1] * 16;
    }
    return count ? count : 1;
}

u32 xsmp_cpu_count_from_mp(void)
{
    return mp_count_cpus();
}

/* ---------------- LAPIC 访问 ---------------- */

/* 默认 LAPIC 物理地址（未做 ACPI MADT 解析时用这个） */
#define LAPIC_BASE_DEFAULT 0xFEE00000u
#define LAPIC_ID    0x020
#define LAPIC_ICR_LOW  0x300
#define LAPIC_ICR_HIGH 0x310

static volatile u32 *g_lapic;

__attribute__((unused))
static u32 lapic_read(u32 reg)
{
    (void)reg;
    return g_lapic ? g_lapic[reg / 4] : 0;
}
static void lapic_write(u32 reg, u32 v)
{
    if (g_lapic) g_lapic[reg / 4] = v;
}

/*
 * 发送 INIT-SIPI-SIPI 唤醒一个 AP。
 *   - INIT：把 AP 复位到实模式等待状态
 *   - SIPI：给 AP 一个启动向量（这里固定 0x8000，见 smp_trampoline）
 */
__attribute__((unused))
static void lapic_send_sipi(u32 apic_id, u32 vec)
{
    lapic_write(LAPIC_ICR_HIGH, apic_id << 24);
    lapic_write(LAPIC_ICR_LOW, vec | 0x40 | 0x000C0000);   /* level assert, INIT */
}

__attribute__((unused))
/* 等 ICR 投递空闲（bit 12 delivery status = 0） */
static void lapic_wait_idle(void)
{
    for (u32 i = 0; i < 20000; i++) {
        u32 v = lapic_read(LAPIC_ICR_LOW);
        if (!(v & 0x1000)) return;
    }
    xprint("xsmp: ICR delivery busy, giving up");
    return;
}

static void lapic_send_init(u32 apic_id)
{
    lapic_wait_idle();
    lapic_write(LAPIC_ICR_HIGH, (u32)apic_id << 24);
    /* INIT：delivery_mode=5(bits 10:8), level=1(bit14), trigger=1(bit15)
     *   = (5<<8) | (1<<14) | (1<<15) = 0xC500
     * 之前写成 0x4500（level/trigger 位反了），AP 收不到。 */
    lapic_write(LAPIC_ICR_LOW, 0x0000C500);
    for (volatile u32 i = 0; i < 10000; i++) { }
}

__attribute__((unused))
static void lapic_send_startup(u32 apic_id, u32 vec)
{
    lapic_wait_idle();
    lapic_write(LAPIC_ICR_HIGH, (u32)apic_id << 24);
    /* STARTUP：delivery_mode=6（bits 10:8），level/trigger 应为 0
     *   = (6<<8) | vector = 0x600 | vec
     * 之前写成 0x4600（多了 level 位），同样无效。 */
    lapic_write(LAPIC_ICR_LOW, 0x00000600 | (vec & 0xFF));
    for (volatile u32 i = 0; i < 10000; i++) { }
}

/* ---------------- 启动流程 ---------------- */

void xsmp_ap_ready(u32 apic_id)
{
    for (u32 i = 0; i < g_ncpu; i++) {
        if (g_cpus[i].apic_id == apic_id) {
            g_cpus[i].online = 1;
            return;
        }
    }
    if (g_ncpu < XSMP_MAX_CPUS) {
        g_cpus[g_ncpu].cpu_id = g_ncpu;
        g_cpus[g_ncpu].apic_id = apic_id;
        g_cpus[g_ncpu].online = 1;
        g_ncpu++;
    }
}

u32 xsmp_online_count(void)
{
    u32 n = 0;
    for (u32 i = 0; i < g_ncpu; i++) if (g_cpus[i].online) n++;
    return n;
}

u32 xsmp_cpu_id(void) { return 0; }   /* BSP 视角；AP 侧待实现 */

const xsmp_cpu_t *xsmp_cpu(u32 id)
{
    if (id >= g_ncpu) return NULL;
    return &g_cpus[id];
}

void xsmp_report(void)
{
    u32 net = 0;
    for (u32 i = 0; i < g_ncpu; i++) if (g_cpus[i].online) net++;
    xprint("xsmp: %u cpu(s) online, %u detected", (unsigned)net, (unsigned)g_ncpu);
}

/* ---------------- LAPIC 初始化与 AP 启动 ---------------- */
#if !defined(XINUX_HOST_TEST)

#define LAPIC_BASE_MSR  0x1B
#define LAPIC_SVR       0xF0
#define LAPIC_EOI       0xB0
#define LAPIC_TPR       0x80

/* 读取/写入 MSR 的小工具 */
static u64 rdmsr(u32 msr)
{
    u32 lo, hi;
    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((u64)hi << 32) | lo;
}

__attribute__((unused))
static void wrmsr_smp(u32 msr, u64 v)
{
    __asm__ volatile("wrmsr" :: "a"((u32)v), "d"((u32)(v >> 32)), "c"(msr));
}

/* 把 LAPIC 映射到内核可访问的虚拟地址（这里直接用物理地址，恒等映射） */
static int lapic_setup(void)
{
    u64 base = rdmsr(LAPIC_BASE_MSR);
    base &= ~0xFFFULL;
    if ((base & 0xFEE00000ULL) == 0) return -1;   /* 没启用 LAPIC */

    g_lapic = (volatile u32 *)(unsigned long)base;

    /* 打开 APIC（SVR bit 8）+ 新装中断向量 0xFF */
    lapic_write(LAPIC_SVR, 0x100 | 0xFF);
    /* 清 TPR：允许所有中断 */
    lapic_write(LAPIC_TPR, 0);
    return 0;
}

/* 读取本核 APIC ID */
static u32 lapic_id(void)
{
    if (!g_lapic) return 0;
    return (lapic_read(LAPIC_ID) >> 24) & 0xFF;
}

/* SIPI 的目标向量：AP 从物理地址 vec*4096 开始执行 */
#define AP_STARTUP_ADDR 0x8000u

u32 xsmp_start_ap(void)
{
    g_cpus[0].cpu_id = 0;
    g_cpus[0].apic_id = 0;
    g_cpus[0].online = 1;
    g_ncpu = 1;

    /* 先看 CPUID 报告的逻辑核数（比 MP 表更可靠），再看 MP 表 */
    u32 want = mp_count_cpus();
    if (want <= 1) {
        xcpu_info_t info;
        if (xcpu_detect(&info) == 0 && info.logical_per_pkg > want)
            want = info.logical_per_pkg;
    }
    if (want <= 1) return 0;

    if (lapic_setup() != 0) {
        xprint("xsmp: LAPIC unavailable, staying single-core");
        return 0;
    }
    g_cpus[0].apic_id = lapic_id();
    xprint("xsmp: lapic svr=%x id=%x ver=%x",
           (unsigned)lapic_read(0xF0), (unsigned)lapic_read(LAPIC_ID),
           (unsigned)lapic_read(0x30));
    if (g_cpus[0].apic_id == 0) g_cpus[0].apic_id = 0;

    /* 把 AP 引导代码拷到 0x8000（SIPI 向量 0x8） */
    extern u8 smp_trampoline[];

    /*
     * 拷贝引导块到 0x8000。
     * trampoline 用 .org 0x800 把 GDT 放在偏移 0x800（即 0x8800）处，
     * 所以这里按「从 trampoline 到 gdt 结束」整段拷贝，
     * 不能只拷到 trampoline_end（那样 GDT 不在 0x8800，lgdt 读到垃圾 → #GP）。
     */
    {
        extern u8 smp_gdt_ptr_end[];
        u8 *dst = (u8 *)(unsigned long)0x8000;
        for (u8 *src = smp_trampoline; src < smp_gdt_ptr_end; src++)
            *dst++ = *src;
    }

    /* AP 引导需要的三个地址（约定在 0x8900/0x8910）：
     *   0x8900 = BSP 的 PML4 物理地址（AP 的 CR3）
     *   0x8910 = AP 的栈顶 */
    {
        u64 cr3;
        __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
        *(volatile u32 *)(0x8900) = (u32)cr3;

        static u8 ap_stack[8192] __attribute__((aligned(16)));
        u64 top = (u64)(unsigned long)&ap_stack[sizeof ap_stack];
        *(volatile u64 *)(0x8910) = top;
    }

    xprint("xsmp: LAPIC ready, apic_id=%u, want=%u", (unsigned)lapic_id(),
           (unsigned)want);

    /* 依次唤醒 AP：INIT → SIPI → SIPI（标准序列，见 Intel SDM 8.4） */
    u32 started = 0;
    for (u32 id = 0; id < want; id++) {
        if (id == g_cpus[0].apic_id) continue;

        g_cpus[g_ncpu].cpu_id = g_ncpu;
        g_cpus[g_ncpu].apic_id = id;
        g_cpus[g_ncpu].online = 0;
        g_ncpu++;

        xprint("xsmp: sending INIT to apic %u", (unsigned)id);
        lapic_send_init(id);
        xprint("xsmp: sending SIPI to apic %u", (unsigned)id);
        lapic_send_startup(id, AP_STARTUP_ADDR >> 12);
        xprint("xsmp: SIPI #1 sent, sending #2");
        lapic_send_startup(id, AP_STARTUP_ADDR >> 12);
        xprint("xsmp: SIPI #2 sent");

        /* 等 AP 报到（最多等一小会；不阻塞启动） */
        for (volatile u32 spin = 0; spin < 200000; spin++) {
            if (g_cpus[g_ncpu - 1].online) break;
        }
        if (g_cpus[g_ncpu - 1].online) started++;
    }
    return started;
}

/* ---------------- AP 侧入口 ---------------- */

static volatile u32 g_ap_online_count;

void xsmp_ap_entry(void)
{
    /* 到达这里的 AP 已经在长模式、跑在 BSP 的页表上。
     * 读取自己的 LAPIC ID 报到。 */
    extern u64 rdmsr_ap(u32 msr);
    u32 id = 0;
    if (g_lapic) id = (g_lapic[LAPIC_ID / 4] >> 24) & 0xFF;

    g_ap_online_count++;
    xsmp_ap_ready(id);

    /* 冒烟测试：把 AP 的到达信息打到串口（用直接写，不排队） */
    extern void console_puts(const char *s);
    console_puts("[ap] online\n");

    /* AP 进入空闲循环：等待调度器接管 */
    for (;;) {
        __asm__ volatile("hlt");
    }
}

u32 xsmp_ap_count(void) { return g_ap_online_count; }

#else
u32 xsmp_start_ap(void) { return 0; }
#endif /* !XINUX_HOST_TEST */
