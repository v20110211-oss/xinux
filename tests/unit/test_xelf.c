/* XELF 单元测试：只测解析（不涉及内存分配） */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

typedef unsigned long long u64;
typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef unsigned long usize;

/* 直接包含头文件里的结构定义 */
#define XELF_MAGIC      0x464C457Fu
#define XELF_CLASS64    2
#define XELF_DATA2LSB   1
#define XELF_ET_EXEC    2
#define XELF_EM_X86_64  62
#define XELF_PT_LOAD    1

typedef struct {
    u32 e_magic; u8 e_class; u8 e_data; u8 e_version; u8 e_osabi;
    u8 e_pad[8]; u16 e_type; u16 e_machine; u32 e_version2;
    u64 e_entry; u64 e_phoff; u64 e_shoff; u32 e_flags;
    u16 e_ehsize; u16 e_phentsize; u16 e_phnum;
    u16 e_shentsize; u16 e_shnum; u16 e_shstrndx;
} ehdr_t;

typedef struct {
    u32 p_type; u32 p_flags; u64 p_offset; u64 p_vaddr;
    u64 p_paddr; u64 p_filesz; u64 p_memsz; u64 p_align;
} phdr_t;

typedef struct {
    u64 entry; u64 base; u64 span; u32 segments;
    int machine; u16 phnum;
} image_t;

extern int xelf_parse(const void *data, usize len, image_t *out);

static int g_pass, g_fail;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; \
    printf("   FAIL %s (line %d)\n", #c, __LINE__); } } while (0)

/* 构造一个最小合法 ELF */
static size_t make_elf(u8 *buf, u32 entry, u64 vaddr, u64 filesz, u64 memsz)
{
    memset(buf, 0, 4096);
    ehdr_t *eh = (ehdr_t *)buf;
    eh->e_magic = XELF_MAGIC;
    eh->e_class = XELF_CLASS64;
    eh->e_data = XELF_DATA2LSB;
    eh->e_type = XELF_ET_EXEC;
    eh->e_machine = XELF_EM_X86_64;
    eh->e_entry = entry;
    eh->e_phoff = sizeof(ehdr_t);
    eh->e_phentsize = sizeof(phdr_t);
    eh->e_phnum = 1;
    eh->e_ehsize = sizeof(ehdr_t);

    phdr_t *ph = (phdr_t *)(buf + eh->e_phoff);
    ph->p_type = XELF_PT_LOAD;
    ph->p_offset = 0x200;
    ph->p_vaddr = vaddr;
    ph->p_filesz = filesz;
    ph->p_memsz = memsz;
    ph->p_flags = 5;
    return 0x200 + filesz;
}

int main(void)
{
    u8 buf[4096];
    image_t img;

    printf("XELF 解析测试\n============\n");

    size_t n = make_elf(buf, 0x401000, 0x400000, 0x100, 0x200);
    CHECK(xelf_parse(buf, n, &img) == 0);
    CHECK(img.entry == 0x401000);
    CHECK(img.base == 0x400000);
    CHECK(img.segments == 1);
    CHECK(img.machine == XELF_EM_X86_64);

    /* 坏魔数 */
    size_t n2 = make_elf(buf, 0x401000, 0x400000, 0x100, 0x200);
    buf[0] = 0;
    CHECK(xelf_parse(buf, n2, &img) != 0);

    /* 非 64 位 */
    make_elf(buf, 0x401000, 0x400000, 0x100, 0x200);
    buf[4] = 1;
    CHECK(xelf_parse(buf, 4096, &img) != 0);

    /* filesz > memsz */
    make_elf(buf, 0x401000, 0x400000, 0x100, 0x50);
    CHECK(xelf_parse(buf, 4096, &img) != 0);

    /* 内核地址（越界） */
    make_elf(buf, 0x100000, 0x100000, 0x100, 0x200);
    CHECK(xelf_parse(buf, 4096, &img) != 0);

    /* 文件被截断 */
    make_elf(buf, 0x401000, 0x400000, 0x100, 0x200);
    CHECK(xelf_parse(buf, 100, &img) != 0);

    printf("合计: %d 通过, %d 失败\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
