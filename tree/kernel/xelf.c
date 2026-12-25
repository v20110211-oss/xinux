/* XELF —— 用户态 ELF64 加载器实现
 *
 * 校验顺序（任何一步失败都拒绝，绝不让坏文件进内存）：
 *   1. 魔数 "\x7fELF"
 *   2. 类=64、字节序=小端
 *   3. 类型=ET_EXEC、机器码=当前架构
 *   4. 程序头表在文件范围内
 *   5. 每个 PT_LOAD 的文件区间在文件范围内，且 memsz >= filesz
 *   6. 地址区间在用户地址范围内（不可指向内核）
 */
#include <xinux/xelf.h>
#include <xinux/log.h>
#include <xinux/xmm.h>

#if defined(XINUX_HOST_TEST)
#include <string.h>
#else
void *memcpy(void *d, const void *s, usize n);
void *memset(void *s, int c, usize n);
#endif

/*
 * 用户地址范围下界取 0x400000（与 Linux 的惯例一致）：
 * 内核镜像在 0x100000、页池在 0x200000 起，用户程序若允许加载到
 * 0x1000 就会与内核地址重叠 —— 之前测试里 0x100000 竟然通过了检查。
 */
#define XELF_USER_MIN 0x400000ULL
#define XELF_USER_MAX 0x00007FFFFFFFFFFFULL

static int range_in_user(u64 addr, u64 len)
{
    if (addr < XELF_USER_MIN) return 0;
    if (len == 0) return 1;
    if (addr > XELF_USER_MAX || len > XELF_USER_MAX - addr + 1) return 0;
    return 1;
}

int xelf_parse(const void *data, usize len, xelf_image_t *out)
{
    if (!data || !out || len < sizeof(xelf_ehdr_t)) return -1;
    memset(out, 0, sizeof *out);

    const xelf_ehdr_t *eh = (const xelf_ehdr_t *)data;

    if (eh->e_magic != XELF_MAGIC) return -2;
    if (eh->e_class != XELF_CLASS64) return -3;
    if (eh->e_data != XELF_DATA2LSB) return -4;
    if (eh->e_type != XELF_ET_EXEC) return -5;

#if defined(XARCH_X86_64)
    if (eh->e_machine != XELF_EM_X86_64) return -6;
#elif defined(XARCH_I686)
    if (eh->e_machine != XELF_EM_386) return -6;
#endif

    /* 程序头表必须在文件内 */
    if (eh->e_phoff > len) return -7;
    u64 ph_end = eh->e_phoff + (u64)eh->e_phnum * eh->e_phentsize;
    if (ph_end > len || ph_end < eh->e_phoff) return -7;
    if (eh->e_phentsize < sizeof(xelf_phdr_t)) return -7;

    u64 min_addr = ~0ULL, max_addr = 0;
    u32 segs = 0;

    for (u16 i = 0; i < eh->e_phnum; i++) {
        const xelf_phdr_t *ph =
            (const xelf_phdr_t *)((const u8 *)data + eh->e_phoff +
                                  (u64)i * eh->e_phentsize);
        if (ph->p_type != XELF_PT_LOAD) continue;

        if (ph->p_filesz > ph->p_memsz) return -8;
        if (ph->p_offset > len || ph->p_filesz > len - ph->p_offset) return -9;
        if (!range_in_user(ph->p_vaddr, ph->p_memsz)) return -10;

        if (ph->p_vaddr < min_addr) min_addr = ph->p_vaddr;
        if (ph->p_vaddr + ph->p_memsz > max_addr)
            max_addr = ph->p_vaddr + ph->p_memsz;
        segs++;
    }

    if (segs == 0) return -11;
    if (!range_in_user(eh->e_entry, 1)) return -12;

    out->entry = eh->e_entry;
    out->base = min_addr;
    out->span = max_addr - min_addr;
    out->segments = segs;
    out->machine = eh->e_machine;
    out->phnum = eh->e_phnum;
    return 0;
}

/* 把一段内存清零（bss） */
static void zero_region(u64 base, u64 len)
{
    memset((void *)(unsigned long)base, 0, (usize)len);
}

u64 xelf_load(const void *data, usize len, xelf_image_t *out)
{
    xelf_image_t img;
    int rc = xelf_parse(data, len, &img);
    if (rc != 0) {
        xerr("xelf: parse failed (%d)", rc);
        return 0;
    }

    const xelf_ehdr_t *eh = (const xelf_ehdr_t *)data;

    /* 逐段装载：从 buddy 分配页，拷数据，清零 bss */
    for (u16 i = 0; i < eh->e_phnum; i++) {
        const xelf_phdr_t *ph =
            (const xelf_phdr_t *)((const u8 *)data + eh->e_phoff +
                                  (u64)i * eh->e_phentsize);
        if (ph->p_type != XELF_PT_LOAD) continue;

        /*
         * 当前实现：恒等映射，把 ELF 要求的虚拟地址直接当作物理地址
         * 使用（内核页表覆盖了 0..1GiB，其中包含 0x400000 起的用户区）。
         * 这样做的代价是"用户空间"并不是隔离的 —— 真隔离需要另建页表，
         * 属于后续阶段。这里先把装载流程跑通。
         */
        u64 vaddr = ph->p_vaddr;
        if (ph->p_memsz > 0) {
            /* 先清零整个 memsz 区域（含 bss） */
            zero_region(vaddr, ph->p_memsz);
            /* 再拷文件内容 */
            memcpy((void *)(unsigned long)vaddr,
                   (const u8 *)data + ph->p_offset,
                   (usize)ph->p_filesz);
        }

        xprint("xelf: seg %u vaddr=%llx off=%llx filesz=%llu memsz=%llu",
               (unsigned)i,
               (unsigned long long)ph->p_vaddr,
               (unsigned long long)ph->p_offset,
               (unsigned long long)ph->p_filesz,
               (unsigned long long)ph->p_memsz);
    }

    if (out) *out = img;
    return img.entry;
}

u64 g_elf_entry;      /* 最近一次装载的 ELF 入口（供 usermode 切换用） */

void xelf_report(const xelf_image_t *img)
{
    if (!img) return;
    xprint("xelf: entry=%llx base=%llx span=%llu segs=%u machine=%d",
           (unsigned long long)img->entry,
           (unsigned long long)img->base,
           (unsigned long long)img->span,
           (unsigned)img->segments,
           img->machine);
}
