/* Xinux 引导协议：XBA（引导器）→ 内核 的唯一 ABI。
 * 该结构由引导器在物理内存中建立，内核启动后只读访问，随后在 XMM 接管后复制。 */
#ifndef XINUX_BOOT_H
#define XINUX_BOOT_H

#include <xinux/types.h>

#define XBOOT_MAGIC   0x584F4F54u   /* "XOOT" */
#define XBOOT_VERSION 1u

/* 引导器可提供的信息位图 */
#define XBOOT_FB_MASK   (1u << 0)   /* 帧缓冲可用 */
#define XBOOT_RTC_MASK  (1u << 1)   /* RTC 基线可用 */
#define XBOOT_LBV_MASK  (1u << 2)   /* LBV 已验证（行式启动验证） */

typedef struct {
    u64 base;        /* 物理地址 */
    u64 size;        /* 字节 */
    u32 type;        /* XBOOT_MEM_* */
    u32 _pad;
} xboot_mmap_ent_t;

#define XBOOT_MEM_USABLE     1
#define XBOOT_MEM_RESERVED   2
#define XBOOT_MEM_ACPI       3
#define XBOOT_MEM_RECLAIM    4   /* 可回收：引导器自身的临时页表/清单 */

typedef struct {
    u16 width, height;
    u16 pitch;        /* 每行字节 */
    u16 bpp;          /* 位每像素：16/24/32 */
    u32 phys;         /* 帧缓冲物理地址（32 位内） */
    u32 _pad;
} xboot_fb_t;

typedef struct {
    char cmdline[256];        /* 内核命令行（ASCII） */
    u32  cmdline_len;
    u32  e820_count;          /* i686 兼容字段，保留 0 */
    u64  rtc_unix;            /* 引导时刻（秒，UTC），无则为 0 */
    u16  lbv_status;          /* 0=未验证 1=已验证 2=验证失败 */
    u16  lbv_lines_ok;
    u16  lbv_lines_bad;
    u16  _pad;
} xboot_info_v1_t;

typedef struct {
    u32 magic;                /* XBOOT_MAGIC */
    u32 version;              /* XBOOT_VERSION */
    u32 flags;                /* XBOOT_*_MASK */
    u32 mmap_count;
    u64 mmap_phys;            /* xboot_mmap_ent_t 数组物理地址 */
    u64 kernel_phys;          /* 内核装载基址 */
    u64 kernel_size;
    u64 acpi_rsdp;
    u64 heap_hint;            /* 引导器建议的内核堆起始物理地址 */
    xboot_fb_t   fb;
    xboot_info_v1_t info;
} xboot_params_t;

/* 每架构由 boot 脚手架调用：xboot_params_t* 为引导协议指针（RDI/RSI/x0 传入） */
typedef void (*kentry_fn)(const xboot_params_t *);

#endif
