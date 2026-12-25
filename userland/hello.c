/* Xinux 用户程序示例：用 int 0x80 发起系统调用后退出
 *
 * 不依赖任何 libc：编译时用 -nostdlib -static 生成裸 ELF。
 */
#define SYS_EXIT 2

static inline void syscall(int nr)
{
    __asm__ volatile("int $0x80" :: "a"(nr) : "memory");
}

void _start(void)
{
    syscall(SYS_EXIT);
    for (;;) { }
}
