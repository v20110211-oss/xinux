/* XINPUT —— 输入设备
 *
 * 当前实现：轮询式输入（不依赖中断，先跑通链路）
 *   * 键盘：PS/2 控制器端口 0x60/0x64，扫描码集 1
 *   * 鼠标：PS/2 鼠标（端口同样走 0x60/0x64），3 字节报文
 *
 * 为什么轮询：中断需要 IDT 门 + PIC 使能 + EOI，链路长；
 * 轮询能把"输入 → 事件"这条链路先验证通，中断接入是后续优化。
 */
#ifndef XINUX_XINPUT_H
#define XINUX_XINPUT_H

#include <xinux/types.h>

/* 事件类型 */
#define XI_EV_KEY   1
#define XI_EV_MOUSE 2

typedef struct {
    u32 type;
    /* 键盘 */
    u32 scancode;
    char ch;              /* ASCII（可打印时），否则 0 */
    /* 鼠标 */
    u32 x, y;
    u8  buttons;
} xinput_event_t;

/* 初始化输入设备 */
void xinput_init(void);

/* 轮询：有事件则填入 out 并返回 1，无事件返回 0 */
int  xinput_poll(xinput_event_t *out);

#endif
