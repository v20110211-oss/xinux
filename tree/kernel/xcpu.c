/* XCPU —— 运行时 CPU 检测（x86_64 走 CPUID；其他架构走最小实现）
 *
 * 为什么需要它：
 *   编译期的 xarch_desc_t 只能写死"我是 x86_64"，运行时才知道：
 *   这是 Intel 还是 AMD、有没有 AVX2、有几个核、支持不支持 x2APIC。
 *   多核调度必须先知道拓扑，否则无从分配。
 */
#include <xinux/xcpu.h>
/* 内核没有 <string.h>：只在非主机测试里声明（主机侧由 libc 提供） */
#if defined(XINUX_HOST_TEST)
#include <string.h>
#else
void *memset(void *s, int c, usize n);
void *memcpy(void *d, const void *s, usize n);
#endif
#include <xinux/log.h>


/* ---------------- CPUID 原语 ---------------- */

#if defined(XARCH_X86_64) || defined(XARCH_I686)

typedef struct { u32 eax, ebx, ecx, edx; } cpuid_regs_t;

static cpuid_regs_t cpuid(u32 leaf, u32 sub)
{
    cpuid_regs_t r;
    __asm__ volatile("cpuid"
                     : "=a"(r.eax), "=b"(r.ebx), "=c"(r.ecx), "=d"(r.edx)
                     : "a"(leaf), "c"(sub));
    return r;
}

static void copy_pad(char *dst, usize cap, const char *src, usize n)
{
    usize i = 0;
    for (; i < n && i + 1 < cap; i++) dst[i] = src[i];
    dst[i] = 0;
}

int xcpu_detect(xcpu_info_t *out)
{
    if (!out) return -1;
    memset(out, 0, sizeof *out);

    cpuid_regs_t r0 = cpuid(0, 0);
    out->max_leaf = r0.eax;

    /* 厂商串：EBX-EDX-ECX 顺序拼 */
    u32 v[3] = { r0.ebx, r0.edx, r0.ecx };
    char vendor[13];
    memcpy(vendor, v, 12);
    vendor[12] = 0;
    copy_pad(out->vendor, sizeof out->vendor, vendor, 12);

    cpuid_regs_t r1 = cpuid(1, 0);
    out->stepping = r1.eax & 0xF;
    out->model    = (r1.eax >> 4) & 0xF;
    out->family   = (r1.eax >> 8) & 0xF;

    /* 特性位 */
    if (r1.edx & (1u << 23)) out->features |= XCPU_F_MMX;
    if (r1.edx & (1u << 25)) out->features |= XCPU_F_SSE;
    if (r1.edx & (1u << 26)) out->features |= XCPU_F_SSE2;
    if (r1.ecx & (1u << 0))  out->features |= XCPU_F_SSE3;
    if (r1.ecx & (1u << 9))  out->features |= XCPU_F_SSSE3;
    if (r1.ecx & (1u << 19)) out->features |= XCPU_F_SSE41;
    if (r1.ecx & (1u << 20)) out->features |= XCPU_F_SSE42;
    if (r1.ecx & (1u << 28)) out->features |= XCPU_F_AVX;
    if (r1.ecx & (1u << 23)) out->features |= XCPU_F_POPCNT;
    if (r1.ecx & (1u << 21)) out->features |= XCPU_F_X2APIC;
    if (r1.ecx & (1u << 31)) out->features |= XCPU_F_HYPERVISOR;

    /* 拓扑：叶 0xB（扩展拓扑）优先，没有就用 0x1 的 HTT 位 */
    u32 logical = 1;
    if (out->max_leaf >= 0xB) {
        cpuid_regs_t t = cpuid(0xB, 0);
        if (t.ebx) logical = t.ebx & 0xFFFF;
    }
    if (logical == 1 && (r1.edx & (1u << 28)))
        logical = (r1.ebx >> 16) & 0xFF;
    if (logical == 0) logical = 1;

    out->logical_per_pkg = logical;
    out->cores_per_pkg = logical;
    out->smt_width = 1;

    /* 品牌串：叶 0x80000002..4 */
    cpuid_regs_t ext = cpuid(0x80000000, 0);
    if (ext.eax >= 0x80000004) {
        u32 b[12];
        for (u32 i = 0; i < 3; i++) {
            cpuid_regs_t b1 = cpuid(0x80000002 + i, 0);
            b[i * 4 + 0] = b1.eax;
            b[i * 4 + 1] = b1.ebx;
            b[i * 4 + 2] = b1.ecx;
            b[i * 4 + 3] = b1.edx;
        }
        char brand[49];
        memcpy(brand, b, 48);
        brand[48] = 0;
        /* 去掉前导空格 */
        usize s = 0;
        while (brand[s] == ' ') s++;
        copy_pad(out->brand, sizeof out->brand, brand + s, 48 - s);
    }
    return 0;
}

#else  /* 非 x86：返回最小信息 */

int xcpu_detect(xcpu_info_t *out)
{
    if (!out) return -1;
    memset(out, 0, sizeof *out);
    out->logical_per_pkg = 1;
    out->cores_per_pkg = 1;
    out->smt_width = 1;
    return 0;
}

#endif

u32 xcpu_count_logical(u32 *ids, u32 max)
{
    (void)ids; (void)max;
    return 1;       /* 暂未实现 APIC/ACPI 枚举，回退到单核 */
}

void xcpu_report(void)
{
    xcpu_info_t info;
    if (xcpu_detect(&info) != 0) return;
    xprint("xcpu: %s %s family=%u model=%u logical=%u",
           info.vendor[0] ? info.vendor : "unknown",
           info.brand[0] ? info.brand : "-",
           (unsigned)info.family, (unsigned)info.model,
           (unsigned)info.logical_per_pkg);
}
