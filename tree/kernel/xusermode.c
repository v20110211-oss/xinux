/* Xingux 用户态入口
 *
 * 把 CPU 从 ring 0 切到 ring 3 执行一组用户指令，再通过 syscall 回到内核。
 * 这是操作系统真正的分水岭：内核不再"自己跟自己玩"。
 *
 * 需要的四件事：
 *   1. GDT 有用户段（0x18 代码 / 0x20 数据，DPL=3）
 *   2. TSS 的 RSP0 指向内核栈（中断/异常从 ring3 回来时用于恢复内核栈）
 *   3. iretq 到 ring3（cs=0x1B, ss=0x23）
 *   4. syscall 入口（MSR 配置）
 */
#include <xinux/types.h>
#include <xinux/log.h>
#include <xinux/hal.h>
#include <xinux/error.h>
#include <xinux/xint.h>
#if !defined(XINUX_HOST_TEST)
#include <xinux/arch_x86_common.h>
#endif

/* syscall 入口用到的内核栈顶（asm 里直接读这个符号） */
u64 g_kernel_stack_top;

#define SEL_KCODE 0x08
#define SEL_KDATA 0x10
#define SEL_UCODE 0x18     /* DPL3 */
#define SEL_UDATA 0x20     /* DPL3 */
#define SEL_TSS   0x28

static void on_int80(xint_frame_t *f, void *ctx);

/* 64 位 TSS 的最小形态（只用到 rsp0） */
typedef struct {
    u32 reserved0;
    u64 rsp0;
    u64 rsp1;
    u64 rsp2;
    u64 reserved1;
    u64 ist[7];
    u64 reserved2;
    u16 reserved3;
    u16 iomap_base;
} __attribute__((packed)) xtss_t;

static xtss_t g_tss;
static u64 g_kernel_rsp0;

extern void tss_load(u16 sel);

/* 用户程序要执行的字节码（手工汇编，放在下面的数据区） */
static u8 g_user_code[] = {
    /* mov eax, 1      ; syscall 号 1 = 测试调用 */
    0xB8, 0x01, 0x00, 0x00, 0x00,
    /* syscall         ; 触发内核 */
    0x0F, 0x05,
    /* hlt             ; 不应该到达这里（内核会直接结束） */
    0xF4,
};

/*
 * GDT 里的 TSS 描述符（选择子 0x28）在 boot.S 中是占位的 0。
 * 这里把它改成真正的描述符：
 *   基址 = &g_tss，限长 = sizeof(g_tss)-1，type = 0x9（可用 64 位 TSS）
 * 必须 ltr 加载之后，CPU 才能从 TSS 读到 rsp0（ring3→ring0 时自动切栈）。
 */
static void tss_fill_descriptor(u64 base, u32 limit)
{
    u64 desc_lo, desc_hi;
    desc_lo = (limit & 0xFFFFULL)
            | ((base & 0xFFFFFFULL) << 16)
            | (0x89ULL << 40)                       /* type=0x9 | P=1 */
            | (((limit >> 16) & 0xFULL) << 48)
            | (((base >> 24) & 0xFFULL) << 56);
    desc_hi = (base >> 32) & 0xFFFFFFFFULL;

    /* gdt64 在可写的 .data 区（见 boot.S 的 .data 段） */
    extern u64 gdt64[];
    gdt64[5] = desc_lo;    /* 0x28 / 8 = 5 */
    gdt64[6] = desc_hi;    /* 0x30 / 8 = 6 */
}

void xusermode_setup(void)
{
    g_tss.reserved0 = 0;
    g_tss.rsp0 = 0;             /* 由 set_kernel_stack 填入 */
    g_tss.reserved1 = 0;
    g_tss.reserved2 = 0;
    g_tss.reserved3 = 0;
    g_tss.iomap_base = sizeof(g_tss);

#if defined(XARCH_X86_64) && !defined(XINUX_HOST_TEST)
    tss_fill_descriptor((u64)(unsigned long)&g_tss, (u32)sizeof(g_tss) - 1);
    tss_load(SEL_TSS);
#endif
}

void xusermode_set_kernel_stack(u64 sp)
{
    g_kernel_rsp0 = sp;
    g_tss.rsp0 = sp;            /* 中断/异常从 ring3 回来时的内核栈 */
}

const u8 *xusermode_code(void) { return g_user_code; }
u64 xusermode_code_size(void) { return sizeof(g_user_code); }
u64 xusermode_kernel_stack(void) { return g_kernel_rsp0; }

/*
 * 进入用户态测试：把一段 ring3 代码跑起来。
 *
 * 这里先只做"能进能回"的最小闭环：
 *   1. 用户代码执行几条普通指令
 *   2. 调用 syscall（编号 0x7f = 测试调用）
 *   3. 内核 sx 处理完后返回用户态
 *
 * 真正的用户程序装载（ELF 解析、页表映射）留给后续阶段。
 */
extern void usermode_enter(u64 rip) __noreturn;
extern void usermode_init_syscall(void);

/* 用户态能用的最小指令序列：写入一个标记位后 syscall 退出 */
static u8 g_probe_code[] = {
    /* mov eax, 2     ; syscall 号：2 = 退出用户程序 */
    0xB8, 0x02, 0x00, 0x00, 0x00,
    /* int 0x80（走 IDT，DPL=3 门） */
    0xCD, 0x80,
    /* 如果从 syscall 返回了，再循环等待（不应执行到） */
    0xEB, 0xFE,
};

extern void xboot_continue_after_user(void);

void xusermode_selftest(void)
{
    /* 记录内核栈顶：syscall 进入时 asm 用它切换栈 */
#if defined(XARCH_X86_64) && !defined(XINUX_HOST_TEST)
    {
        u64 sp;
        __asm__ volatile("mov %%rsp, %0" : "=r"(sp));
        g_kernel_stack_top = sp - 0x2000;   /* 留出一段空间作为 syscall 栈 */
    }
#else
    g_kernel_stack_top = 0;
#endif
    xprint("usermode: kernel stack top=%llx", (unsigned long long)g_kernel_stack_top);
    xprint("usermode: entering ring3");
#if defined(XARCH_X86_64) && !defined(XINUX_HOST_TEST)
    usermode_init_syscall();
    xprint("usermode: syscall MSRs configured");
    {
        extern u64 lstar_readback;
        xprint("usermode: LSTAR readback=%llx", (unsigned long long)lstar_readback);
    }
#endif
    xprint("usermode: jump to user code @%p", (void *)g_probe_code);
#if defined(XARCH_X86_64) && !defined(XINUX_HOST_TEST)
    {
        u64 sp;
        __asm__ volatile("mov %%rsp, %0" : "=r"(sp));
        xprint("usermode: rsp=%llx user stack will be=%llx",
               (unsigned long long)sp, (unsigned long long)(sp - 0x1000));
    }
#endif
#if defined(XARCH_X86_64) && !defined(XINUX_HOST_TEST)
    {
        /* 若已装载 ELF，则进入其入口；否则退回手写字节码 */
        extern u64 g_elf_entry;
        if (g_elf_entry) {
            xprint("usermode: entering ELF @%llx", (unsigned long long)g_elf_entry);
            usermode_enter(g_elf_entry);
        }
        usermode_enter((u64)(unsigned long)g_probe_code);
    }
#endif
    /* 不应到达；若到达说明 iretq 返回了内核 */
    xprint("usermode: after return xint_unhandled=%llu", (unsigned long long)xint_unhandled());
    /* usermode_enter 不会返回：ring3 要么 syscall 回来，要么异常进 IDT */
}

const u8 *xusermode_probe_code(void) { return g_probe_code; }

/* syscall 0x7f：用户态测试调用，标记"用户代码执行成功" */
static volatile u32 g_user_syscall_count;

static s64 syscall_usermode_probe(u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5)
{
    (void)a0; (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    g_user_syscall_count++;
    return 0x5A5A;      /* 返回一个可识别值 */
}

u32 xusermode_syscall_count(void) { return g_user_syscall_count; }
/*
 * 用户程序结束后的回收点（保留给后续用户态装载阶段使用）。
 * 当前退出路径在 on_int80 里直接调用 xboot_continue_after_user。
 */
void user_exit_point(void)
{
    for (;;) { }
}

void xusermode_register_syscall(void)
{
    extern xstatus_t xsc_register(u32 nr, s64 (*fn)(u64,u64,u64,u64,u64,u64),
                                  const char *name);
    (void)xsc_register(0x7f, syscall_usermode_probe, "usermode_probe");

    /* 软件中断 0x80：用户态系统调用入口 */
    xprint("usermode: registering int 0x80");
    {
        xstatus_t r = xint_register(0x80, on_int80, NULL);
        xprint("usermode: int 0x80 handler = %d", (int)r);
    }
}

void xusermode_set_syscall_stack(u64 top)
{
    g_kernel_stack_top = top;
}

/* ---------------- int 0x80 处理 ---------------- */

/* 处理函数：记录调用并跳到"用户态结束"标记 */
static volatile u32 g_user_int80_count;
/* 用户态通过 int 0x80 传入的调用号（在 handler 里从帧读出） */
volatile u64 g_user_syscall_nr;

/*
 * 用户态测试结束后的回收点：把 iretq 的目标设成内核代码（CPL0），
 * 从而把控制权从 ring3 交回内核。
 * 说明：系统调用的语义是"用户态调用 → 内核处理 → **返回用户态**继续执行"。
 * 因此这里只记录调用次数，不动 iretq 的目标：处理器返回后，iretq 会把
 * 控制权交还用户段（cs=0x1b, ss=0x23, cpl=3），用户代码从下一条指令继续。
 * 用户代码末尾用 jmp $ 自旋，表示"用户程序运行结束、等待调度"。
 */
static void on_int80(xint_frame_t *f, void *ctx)
{
    (void)ctx;
    g_user_int80_count++;
    xprint("usermode: int 0x80 hit (#%u)", (unsigned)g_user_int80_count);

    if (g_user_syscall_nr == 2) {
        /*
         * 用户程序请求退出：不在这里切栈，直接调用收尾函数。
         * （之前用 iretq 跳到 user_exit_point 会失去调用栈，C 函数无法正常返回。）
         * 完成后由 xboot_continue_after_user 接管，不会回到用户态。
         */
        xprint("usermode: user program requested exit, back to kernel");
        /* 这条路径不返回，先清掉 in_progress，否则后续 int 0x80 会被当成重入丢弃 */
        extern void xint_clear_in_progress(u32 vector);
        xint_clear_in_progress(0x80);
        xboot_continue_after_user();     /* 不返回 */
    }
}

u32 xusermode_int80_count(void) { return g_user_int80_count; }


