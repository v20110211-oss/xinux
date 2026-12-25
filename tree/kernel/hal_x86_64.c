/* XHAL —— x86_64 实现
 *
 * 目标平台：QEMU q35 / UEFI 兼容 PC（串口 COM1，8250/16550 兼容）。
 * 共享的端口/串口原语在 include/xinux/arch_x86_common.h。
 */
#include <xinux/types.h>
#include <xinux/hal.h>
#include <xinux/log.h>
#include <xinux/arch_x86_common.h>

#define XARCH_NAME "x86_64"

static u64 g_ticks = 0;

/* ---------------- VGA 文本模式输出 ----------------
 *
 * 0xB8000 是 80x25 文本缓冲（每字符 2 字节：字符 + 属性）。
 * 内核输出走串口，但"屏幕"要有画面才能截图，所以同时写一份到 VGA。
 * 属性 0x07 = 黑底浅灰字（BIOS 默认）。
 */
#define VGA_COLS 80
#define VGA_ROWS 25
#define VGA_MEM  ((volatile u16 *)0xB8000)

static u32 g_vga_col = 0;
static u32 g_vga_row = 0;

/* 标题行（第 0 行）常驻：滚动时重绘，避免被日志顶掉 */
static const char *g_vga_title = " XINUX 0.1";
static const char *g_vga_sub   = "(serial console: full log)";

static void vga_draw_title(void)
{
    for (u32 i = 0; i < VGA_COLS; i++)
        VGA_MEM[i] = (u16)((u8)' ' | 0x7000);
    for (u32 i = 0; g_vga_title[i]; i++)
        VGA_MEM[i] = (u16)((u8)g_vga_title[i] | 0x7000);
    for (u32 i = 0; g_vga_sub[i] && 40 + i < VGA_COLS; i++)
        VGA_MEM[40 + i] = (u16)((u8)g_vga_sub[i] | 0x7000);
}

static void vga_scroll(void)
{
    /* 向上滚一行：把第 1..ROWS-1 行搬到 0..ROWS-2，最后一行清空 */
    for (u32 i = VGA_COLS; i < VGA_COLS * VGA_ROWS; i++)
        VGA_MEM[i - VGA_COLS] = VGA_MEM[i];
    for (u32 i = (VGA_ROWS - 1) * VGA_COLS; i < VGA_COLS * VGA_ROWS; i++)
        VGA_MEM[i] = (u16)((u8)' ' | 0x0700);

    /* 但标题要常驻第 0 行，所以滚动后补画 */
    vga_draw_title();
    /* 标题占掉第 0 行后，正文从第 1 行开始 */
    for (u32 i = VGA_COLS; i < 2 * VGA_COLS; i++)
        VGA_MEM[i - VGA_COLS] = VGA_MEM[i];   /* 再上滚一行，腾出正文从 1 开始 */
    for (u32 i = VGA_COLS; i < 2 * VGA_COLS; i++)
        VGA_MEM[i] = (u16)((u8)' ' | 0x0700);
}

static void vga_putc(char c)
{
    if (c == '\n') {
        g_vga_col = 0;
        if (++g_vga_row >= VGA_ROWS) { g_vga_row = VGA_ROWS - 1; vga_scroll(); }
        return;
    }
    if (c == '\r') { g_vga_col = 0; return; }

    if (g_vga_row < 1) g_vga_row = 1;      /* 第 0 行留给标题 */
    VGA_MEM[g_vga_row * VGA_COLS + g_vga_col] = (u16)((u8)c | 0x0700);
    if (++g_vga_col >= VGA_COLS) {
        g_vga_col = 0;
        if (++g_vga_row >= VGA_ROWS) { g_vga_row = VGA_ROWS - 1; vga_scroll(); }
    }
}

/*
 * VGA 文本模式只有 8 位字符集：中文 UTF-8 字节直接写会变成乱码。
 * 因此 VGA 只显示 ASCII，非 ASCII 字节一律跳过（串口保留完整 UTF-8 输出）。
 */
static void console_both(char c)
{
    serial_putc(c);
    if ((unsigned char)c < 0x80) vga_putc(c);
}

void xhal_early_init(const xboot_params_t *bp)
{
    (void)bp;
    serial_init();
    console_register(console_both);

    /* 清屏并把光标归位 */
    for (u32 i = 0; i < VGA_COLS * VGA_ROWS; i++)
        VGA_MEM[i] = (u16)((u8)' ' | 0x0700);
    g_vga_col = g_vga_row = 0;

    vga_draw_title();
    g_vga_col = 0;
    g_vga_row = 1;
}

void xhal_cpu_init(void) { g_ticks = 1; }

u32 xhal_cpu_id(void) { return 0; }      /* G4 由 LAPIC ID 取代 */
u64 xhal_cpu_count(void) { return 1; }
u64 xhal_ticks(void) { return g_ticks++; }
u64 xhal_cpu_hz(void) { return 0; }

void xhal_irq_init(void) { }
void xhal_irq_enable(void) { __asm__ volatile("sti"); }
void xhal_irq_disable(void) { __asm__ volatile("cli"); }
void xhal_wfi(void) { __asm__ volatile("hlt"); }

void xhal_mmu_init(void) { }
xaddr_t xhal_p2v(xaddr_t pa) { return pa; }
xaddr_t xhal_v2p(xvaddr_t va) { return va; }
void xhal_tlb_flush(void)
{
    __asm__ volatile("mov %%cr3, %%rax; mov %%rax, %%cr3" ::: "rax", "memory");
}

__noreturn void xhal_halt(void)
{
    for (;;) __asm__ volatile("cli; hlt");
}

__noreturn void xhal_reboot(void)
{
    int guard = 100000;
    while ((inb(0x64) & 0x02) && guard-- > 0) { }
    outb(0x64, 0xFE);
    xhal_halt();
}

__noreturn void xpanic_halt(void)
{
    xlog_printf(XLOG_FATAL, "系统停机：安全停机状态");
    for (;;) __asm__ volatile("cli; hlt");
}
