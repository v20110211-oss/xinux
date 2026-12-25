/* littlefs 配置：内核环境（无 libc）
 *
 * LFS_CONFIG 模式会跳过 lfs_util.h 的所有默认实现，
 * 因此标准类型也必须在这里提供。
 */
#ifndef XINUX_LFS_CONFIG_H
#define XINUX_LFS_CONFIG_H

#include <xinux/types.h>

/* 标准类型别名（内核没有 <stdint.h>） */
typedef u8  uint8_t;
typedef u16 uint16_t;
typedef u32 uint32_t;
typedef u64 uint64_t;
typedef s8  int8_t;
typedef s16 int16_t;
typedef s32 int32_t;
typedef s64 int64_t;
typedef unsigned long uintptr_t;
typedef long intptr_t;
typedef unsigned long size_t;
typedef long ssize_t;
typedef long off_t;
typedef int bool_enabled;

/* 关掉所有会引 libc 的路径 */
#define LFS_NO_ASSERT
#define LFS_NO_DEBUG
#define LFS_NO_WARN
#define LFS_NO_ERROR
#define LFS_NO_MALLOC
#define LFS_NO_ATOMICS
#define LFS_NO_INTRINSICS

/* 内核提供的最小实现（见 tree/kernel/xlfs_glue.c） */
void *memset(void *s, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
int   memcmp(const void *a, const void *b, size_t n);

#endif

/* C 布尔类型 */
#ifndef __cplusplus
#define bool  _Bool
#define true  1
#define false 0
#endif

/* littlefs 的 util 宏（LFS_CONFIG 模式下需自行提供） */
#define lfs_min(a, b)    ((a) < (b) ? (a) : (b))
#define lfs_max(a, b)    ((a) > (b) ? (a) : (b))
#define lfs_min_ret(res, a, b) ((res) = lfs_min((a), (b)))
#define lfs_max_ret(res, a, b) ((res) = lfs_max((a), (b)))
#define lfs_aligndown(a, s) ((a) & ~((s) - 1))
#define lfs_alignup(a, s)   lfs_aligndown((a) + (s) - 1, (s))
#define lfs_npw2(a)      ((a) <= 1 ? 0 : (32 - __builtin_clz((unsigned)(a) - 1)))
#define lfs_ctz(a)       ((a) == 0 ? 32 : __builtin_ctz((unsigned)(a)))
#define lfs_popc(a)      __builtin_popcount((unsigned)(a))
#define lfs_scmp(a, b)   (((a) > (b)) - ((a) < (b)))
#define lfs_crc(crc, buf, size) lfs_crc_(crc, buf, size)
#define lfs_tole32(x)  ((uint32_t)(x))
#define lfs_fromle32(x) ((uint32_t)(x))
#define lfs_tole16(x)  ((uint16_t)(x))
#define lfs_fromle16(x) ((uint16_t)(x))
#define lfs_min_sizeof(t, m) ((t)0)

/* <inttypes.h> 的 PRIx32 等宏（仅用于调试打印，内核里这些路径已关闭） */
#define PRIx32 "x"
#define PRIu32 "u"
#define PRId32 "d"
#define PRIx16 "x"
#define PRIu16 "u"
#define PRIu8 "u"
#define PRIx8 "x"

/* 其余 util 宏（LFS_CONFIG 模式下需自行提供） */
#define LFS_ASSERT(test)          ((void)0)
#define LFS_DEBUG(fmt, ...)       ((void)0)
#define LFS_WARN(fmt, ...)        ((void)0)
#define LFS_ERROR(fmt, ...)       ((void)0)
#define LFS_TRACE(fmt, ...)       ((void)0)
#define lfs_crc_(crc, buf, size)  xinux_lfs_crc(crc, buf, size)
#define lfs_frombe32(x)           xinux_bswap32(x)
#define lfs_tobe32(x)             xinux_bswap32(x)
#define lfs_frombe16(x)           xinux_bswap16(x)
#define lfs_tobe16(x)             xinux_bswap16(x)
#define lfs_fromle64(x)           ((uint64_t)(x))
#define lfs_tole64(x)             ((uint64_t)(x))

static inline uint32_t xinux_bswap32(uint32_t v)
{
    return ((v & 0xFFu) << 24) | ((v & 0xFF00u) << 8) |
           ((v >> 8) & 0xFF00u) | ((v >> 24) & 0xFFu);
}
static inline uint16_t xinux_bswap16(uint16_t v)
{
    return (uint16_t)((v << 8) | (v >> 8));
}

/* strcspn/strspn：路径解析用，内核里极简实现 */
size_t xinux_strcspn(const char *s, const char *reject);
size_t xinux_strspn(const char *s, const char *accept);
#define strcspn xinux_strcspn
#define strspn  xinux_strspn

/* 前置声明（供上面的宏使用） */
uint32_t xinux_lfs_crc(uint32_t crc, const void *buffer, uint32_t size);
void    *lfs_malloc(size_t size);
void     lfs_free(void *p);
char    *strcpy(char *d, const char *s);
char    *strchr(const char *s, int c);

/* 内核没有堆给 littlefs 用：禁用 malloc 路径（LFS_NO_MALLOC 已定义，
 * 这里再显式给出桩，避免 implicit declaration） */
