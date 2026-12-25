/* XELF —— 用户态 ELF64 加载器
 *
 * 目标：把磁盘上的 ELF 可执行文件装进内存，按程序头建立映射，
 * 最后给出入口地址与栈，让内核能跳进去跑真正的用户程序。
 *
 * 支持：
 *   * ET_EXEC（固定虚拟地址）
 *   * EM_X86_64 / EM_386
 *   * PT_LOAD（按段映射，含 BSS 清零）
 *   * PT_INTERP（记录解释器路径，供动态链接扩展）
 *
 * 明确不做的：
 *   * 动态链接（需要 ld-linux 解析重定位，超出当前阶段）
 *   * 页级权限（先按“全可读写”映射，再做只读/可执行细分）
 */
#ifndef XINUX_XELF_H
#define XINUX_XELF_H

#include <xinux/types.h>

#define XELF_MAGIC      0x464C457Fu          /* "\x7fELF" 小端 */
#define XELF_CLASS64    2
#define XELF_DATA2LSB   1
#define XELF_ET_EXEC    2
#define XELF_EM_X86_64  62
#define XELF_EM_386     3
#define XELF_PT_LOAD    1
#define XELF_PT_INTERP  3

/* ELF64 头（只用到的字段） */
typedef struct {
    u32 e_magic;
    u8  e_class;
    u8  e_data;
    u8  e_version;
    u8  e_osabi;
    u8  e_pad[8];
    u16 e_type;
    u16 e_machine;
    u32 e_version2;
    u64 e_entry;
    u64 e_phoff;
    u64 e_shoff;
    u32 e_flags;
    u16 e_ehsize;
    u16 e_phentsize;
    u16 e_phnum;
    u16 e_shentsize;
    u16 e_shnum;
    u16 e_shstrndx;
} xelf_ehdr_t;

typedef struct {
    u32 p_type;
    u32 p_flags;
    u64 p_offset;
    u64 p_vaddr;
    u64 p_paddr;
    u64 p_filesz;
    u64 p_memsz;
    u64 p_align;
} xelf_phdr_t;

/* 装载结果 */
typedef struct {
    u64 entry;          /* 入口地址 */
    u64 base;           /* 最低装载地址 */
    u64 span;           /* 覆盖长度（base..base+span-1） */
    u32 segments;       /* PT_LOAD 段数 */
    int machine;        /* EM_* */
    u16 phnum;          /* 程序头数量 */
} xelf_image_t;

/*
 * 装载 ELF。成功返回 0，失败返回负错误码。
 * 说明：这里只做「校验 + 计算布局」，实际页面映射由 xelf_map 做。
 */
int xelf_parse(const void *data, usize len, xelf_image_t *out);

/*
 * 把 ELF 装进当前地址空间（内核对自身页表操作）并返回入口。
 * 内存从哪里来：内核用 xmm_alloc_pages 分配的物理页，
 * 物理地址在此处被当作虚拟地址使用（当前是恒等映射）。
 *
 * 成功返回入口地址（>0），失败返回 0。
 */
u64 xelf_load(const void *data, usize len, xelf_image_t *out);

/* 打印镜像摘要 */
void xelf_report(const xelf_image_t *img);

#endif
