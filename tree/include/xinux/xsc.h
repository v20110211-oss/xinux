/* XSC —— 系统调用接口（冻结接口，见 spec/06） */
#ifndef XINUX_XSC_H
#define XINUX_XSC_H
#include <xinux/types.h>
#include <xinux/error.h>

#define XSC_MAX_ARGS 6
#define XSC_MAX_NR   128

/* 编号空间 */
#define XSC_PROC_BASE   0x00
#define XSC_MEM_BASE    0x10
#define XSC_IPC_BASE    0x20
#define XSC_CAP_BASE    0x30
#define XSC_FS_BASE     0x40
#define XSC_NET_BASE    0x50
#define XSC_TIME_BASE   0x60
#define XSC_SANDBOX_BASE 0x70

/* 已冻结的编号（后续阶段只增不改） */
#define XSC_NR_YIELD     0x00
#define XSC_NR_GETPID    0x01
#define XSC_NR_EXIT      0x02
#define XSC_NR_SLEEP     0x03
#define XSC_NR_MMAP      0x10
#define XSC_NR_MUNMAP    0x11
#define XSC_NR_IPC_SEND  0x20
#define XSC_NR_IPC_RECV  0x21
#define XSC_NR_CAP_GRANT 0x30
#define XSC_NR_CAP_REVOKE 0x31
#define XSC_NR_OPEN      0x40
#define XSC_NR_READ      0x41
#define XSC_NR_WRITE     0x42
#define XSC_NR_CLOSE     0x43
#define XSC_NR_CLOCK     0x60
#define XSC_NR_TRACE     0x61

typedef s64 (*xsc_fn)(u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5);

xstatus_t xsc_init(void);
xstatus_t xsc_register(u32 nr, xsc_fn fn, const char *name);
xstatus_t xsc_unregister(u32 nr);

/* 唯一入口：架构汇编 trap 后调用 */
s64 xsc_dispatch(u32 nr, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5);

u64 xsc_nosys_count(void);
u64 xsc_fault_count(void);
u64 xsc_perm_count(void);
u64 xsc_call_count(u32 nr);
const char *xsc_name(u32 nr);

/* 用户内存访问：唯一允许触碰用户地址的通道 */
xstatus_t xsc_copy_from_user(void *dst, const void *usrc, usize len);
xstatus_t xsc_copy_to_user(void *udst, const void *src, usize len);
bool_t    xsc_user_range_ok(const void *uptr, usize len);

#endif
