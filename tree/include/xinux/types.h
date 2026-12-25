/* Xinux 基础类型 —— 不依赖任何 libc */
#ifndef XINUX_TYPES_H
#define XINUX_TYPES_H

typedef unsigned char       u8;
typedef unsigned short      u16;
typedef unsigned int        u32;
typedef unsigned long long  u64;
typedef signed char         s8;
typedef signed short        s16;
typedef signed int          s32;
typedef signed long long    s64;

#if defined(XARCH_X86_64) || defined(XARCH_AARCH64) || !defined(__SIZEOF_POINTER__)
typedef unsigned long       usize;   /* 指针宽度 */
typedef signed long         ssize;
#else
typedef unsigned int        usize;
typedef signed int          ssize;
#endif

typedef u64 xaddr_t;   /* 物理地址 */
typedef u64 xvaddr_t;  /* 虚拟地址 */

#define NULL  ((void *)0)
#define true  1
#define false 0
typedef int bool_t;

#ifndef __always_inline
#define __always_inline static inline __attribute__((always_inline))
#endif
#define __noreturn   __attribute__((noreturn))
#define __packed     __attribute__((packed))
#define __aligned(n) __attribute__((aligned(n)))
#define __unused     __attribute__((unused))
#define __used       __attribute__((used))
#define __section(s) __attribute__((section(s)))
#define __likely(x)   __builtin_expect(!!(x), 1)
#define __unlikely(x) __builtin_expect(!!(x), 0)

#define PAGE_SHIFT 12
#define PAGE_SIZE  (1UL << PAGE_SHIFT)
#define PAGE_MASK  (~(PAGE_SIZE - 1))
#define KiB(x) ((u64)(x) * 1024ULL)
#define MiB(x) ((u64)(x) * 1024ULL * 1024ULL)
#define GiB(x) ((u64)(x) * 1024ULL * 1024ULL * 1024ULL)

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))
#define ALIGN_UP(x, a)   (((x) + ((a) - 1)) & ~((u64)(a) - 1))
#define ALIGN_DOWN(x, a) ((x) & ~((u64)(a) - 1))
#define container_of(p, T, m) ((T *)((char *)(p) - __builtin_offsetof(T, m)))

#endif
