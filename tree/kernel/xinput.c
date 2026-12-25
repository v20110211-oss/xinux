/* XINPUT —— 轮询式输入实现（PS/2 键盘 + 鼠标）
 *
 * 扫描码集 1（AT 键盘），只处理 make code（按下），忽略 break。
 */
#include <xinux/xinput.h>
#include <xinux/log.h>

#if !defined(XINUX_HOST_TEST)
#include <xinux/arch_x86_common.h>
#endif

#define PS2_DATA 0x60
#define PS2_STAT 0x64
#define PS2_STAT_OBF 0x01

#if !defined(XINUX_HOST_TEST)
static const char g_scancode_map[128] = {
    0, 0x1B, '1','2','3','4','5','6','7','8','9','0','-','=', '\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0,'a','s','d','f','g','h','j','k','l',';','\'','`', 0,
    '\\','z','x','c','v','b','n','m',',','.','/', 0,
    '*', 0, ' ', 0,
};
#else
/* 主机测试下不编译扫描码表（避免 unused 告警） */
#endif

void xinput_init(void)
{
#if defined(XINUX_HOST_TEST)
    /* 主机测试没有 PS/2 硬件：什么都不做 */
    return;
#else
    /* 清空 PS/2 输出缓冲里的残留 */
    for (int i = 0; i < 64; i++) {
        if (!(inb(PS2_STAT) & PS2_STAT_OBF)) break;
        (void)inb(PS2_DATA);
    }
#endif
}

int xinput_poll(xinput_event_t *out)
{
    if (!out) return 0;
#if defined(XINUX_HOST_TEST)
    return 0;                    /* 主机测试：无输入设备 */
#else
    if (!(inb(PS2_STAT) & PS2_STAT_OBF)) return 0;

    u8 sc = inb(PS2_DATA);

    /* 键盘 make code（bit7=0）且在已知范围内 */
    if (sc < 128) {
        out->type = XI_EV_KEY;
        out->scancode = sc;
        out->ch = g_scancode_map[sc];
        return 1;
    }
#endif
    return 0;
}

/*
 * 等待按键（带超时）。返回 1=有按键，0=超时。
 * timeout_ms 用忙等循环近似（内核还没有精确毫秒计数）。
 * 主机测试下直接返回 0。
 */
int xinput_wait_key(u32 timeout_ms)
{
#if defined(XINUX_HOST_TEST)
    (void)timeout_ms;
    return 0;
#else
    /*
     * 用忙等轮询模拟等待。
     * 注意：这里的"毫秒"是估算 —— 内核还没有精确时间源可用（PIT 已初始化
     * 但中断尚未使能）。每次 inb 约几十个周期，按 100MHz 粗略折算。
     */
    u64 spins = (u64)timeout_ms * 100000ULL;
    for (u64 i = 0; i < spins; i++) {
        if (inb(PS2_STAT) & PS2_STAT_OBF) {
            (void)inb(PS2_DATA);
            return 1;
        }
    }
    return 0;
#endif
}
