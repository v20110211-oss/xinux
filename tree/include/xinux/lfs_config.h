/* littlefs 适配配置（spec/29）
 *
 * littlefs 默认依赖 libc（stdlib.h/string.h/stdio.h/assert.h）。
 * 内核里没有 libc，因此：
 *   * 用 LFS_NO_ASSERT 关掉 assert
 *   * 用 LFS_NO_DEBUG / LFS_NO_WARN / LFS_NO_ERROR 关掉 printf 路径
 *   * 用 LFS_NO_MALLOC 关掉内建分配器（改用 XMM 的静态缓冲）
 *   * 自己提供 memset/memcpy/memcmp/strlen
 */
#ifndef XINUX_LFS_CONFIG_H
#define XINUX_LFS_CONFIG_H

#include <xinux/types.h>

/* 关掉所有会引 libc 的路径 */
#define LFS_NO_ASSERT
#define LFS_NO_DEBUG
#define LFS_NO_WARN
#define LFS_NO_ERROR
#define LFS_NO_MALLOC
#define LFS_NO_ATOMICS

/* littlefs 用到的标准类型别名 */
typedef unsigned int lfs_size_t_dummy;

#endif
