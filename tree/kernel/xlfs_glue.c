/* littlefs → Xinux 适配层（spec/29）
 *
 * 只做三件事：
 *   1. 提供 littlefs 需要的 memset/memcpy/memcmp/strlen（内核无 libc）
 *   2. 把块设备读写接到 XBLK
 *   3. 把 lfs_dir_* 映射成 XVFS 的目录操作
 */
#ifndef LFS_CONFIG
#define LFS_CONFIG xinux_lfs_config.h
#endif
#include <lfs.h>
#include <xinux/xfs.h>
#include <xinux/xmm.h>
#include <xinux/log.h>

/* 主机侧测试时宿主已有 libc，避免与 string.h 冲突：
 * 这些替身只在真正的内核构建（无 libc）里生效。 */
#ifndef XINUX_HOST_TEST

/* ---- 1. 最小 libc 替身（littlefs 内部使用） ---- */

void *memset(void *s, int c, usize n)
{
    u8 *p = (u8 *)s;
    for (usize i = 0; i < n; i++) p[i] = (u8)c;
    return s;
}

void *memcpy(void *d, const void *s, usize n)
{
    u8 *dp = (u8 *)d;
    const u8 *sp = (const u8 *)s;
    for (usize i = 0; i < n; i++) dp[i] = sp[i];
    return d;
}

int memcmp(const void *a, const void *b, usize n)
{
    const u8 *x = (const u8 *)a, *y = (const u8 *)b;
    for (usize i = 0; i < n; i++)
        if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    return 0;
}

usize strlen(const char *s)
{
    usize n = 0;
    while (s[n]) n++;
    return n;
}
#endif  /* XINUX_HOST_TEST */


/* ---- 2. 块设备后端 ---- */

typedef struct {
    u32 blk_id;          /* XBLK 设备号 */
    u32 block_size;
    u32 block_count;
    u8 *cache;           /* 单块缓存：littlefs 要求 read-once 语义 */
    u32 cache_block;
    u8  cache_valid;
} xlfs_bd_t;

static xlfs_bd_t g_bd;

static int bd_read(const struct lfs_config *c, lfs_block_t block,
                   lfs_off_t off, void *buffer, lfs_size_t size)
{
    xlfs_bd_t *bd = (xlfs_bd_t *)c->context;
    if (!bd) return -1;
    if (block >= bd->block_count) return -1;

    u8 *dst = (u8 *)buffer;
    u32 blk = (u32)block;
    u32 o = (u32)off;
    u32 remain = (u32)size;

    while (remain) {
        u32 take = bd->block_size - o;
        if (take > remain) take = remain;

        if (!bd->cache_valid || bd->cache_block != blk) {
            if (xblk_read(bd->blk_id, blk, 1, bd->cache) != XOK) return -1;
            bd->cache_block = blk;
            bd->cache_valid = 1;
        }
        for (u32 i = 0; i < take; i++) dst[i] = bd->cache[o + i];
        dst += take;
        remain -= take;
        o = 0;
        blk++;
    }
    return 0;
}

static int bd_prog(const struct lfs_config *c, lfs_block_t block,
                   lfs_off_t off, const void *buffer, lfs_size_t size)
{
    xlfs_bd_t *bd = (xlfs_bd_t *)c->context;
    if (!bd || block >= bd->block_count) return -1;

    /* 先读后改：littlefs 的 prog 是局部写 */
    if (bd_read(c, block, 0, bd->cache, bd->block_size) != 0) return -1;
    const u8 *src = (const u8 *)buffer;
    for (u32 i = 0; i < (u32)size; i++) bd->cache[(u32)off + i] = src[i];

    if (xblk_write(bd->blk_id, (u64)block, 1, bd->cache) != XOK) return -1;
    bd->cache_block = (u32)block;
    bd->cache_valid = 1;
    return 0;
}

static int bd_erase(const struct lfs_config *c, lfs_block_t block)
{
    xlfs_bd_t *bd = (xlfs_bd_t *)c->context;
    if (!bd || block >= bd->block_count) return -1;

    xlfs_bd_t *b = bd;
    for (u32 i = 0; i < b->block_size; i++) b->cache[i] = 0xFF;
    if (xblk_write(b->blk_id, (u64)block, 1, b->cache) != XOK) return -1;
    b->cache_block = (u32)block;
    b->cache_valid = 1;
    return 0;
}

static int bd_sync(const struct lfs_config *c) { (void)c; return 0; }

/* ---- 3. 对外：挂载一个 XBLK 设备为 littlefs 根 ---- */

static struct lfs_config g_cfg;
static lfs_t g_lfs;
static bool_t g_mounted;

xstatus_t xlfs_mount(u32 blk_id, u32 block_size, u32 block_count, u8 *cache_buf)
{
    if (g_mounted) return XE_BUSY;
    if (!cache_buf || !block_size) return XE_INVAL;

    g_bd.blk_id = blk_id;
    g_bd.block_size = block_size;
    g_bd.block_count = block_count;
    g_bd.cache = cache_buf;
    g_bd.cache_block = 0xFFFFFFFFu;
    g_bd.cache_valid = 0;

    g_cfg.context = &g_bd;
    g_cfg.read = bd_read;
    g_cfg.prog = bd_prog;
    g_cfg.erase = bd_erase;
    g_cfg.sync = bd_sync;
    g_cfg.read_size = block_size;
    g_cfg.prog_size = block_size;
    g_cfg.block_size = block_size;
    g_cfg.block_count = block_count;
    g_cfg.cache_size = block_size;
    g_cfg.lookahead_size = block_size;
    g_cfg.block_cycles = 500;

    int rc = lfs_mount(&g_lfs, &g_cfg);
    if (rc) {
        /* 首次使用：格式化后重试 */
        rc = lfs_format(&g_lfs, &g_cfg);
        if (rc) {
            xwarn("xlfs: format failed (%d)", rc);
            return XE_IO;
        }
        rc = lfs_mount(&g_lfs, &g_cfg);
        if (rc) return XE_IO;
    }
    g_mounted = true;
    xprint("xlfs: littlefs mounted (%u blocks x %u bytes)",
           (unsigned)block_count, (unsigned)block_size);
    return XOK;
}

xstatus_t xlfs_unmount(void)
{
    if (!g_mounted) return XE_STATE;
    lfs_unmount(&g_lfs);
    g_mounted = false;
    return XOK;
}

bool_t xlfs_mounted(void) { return g_mounted; }

/* ---- littlefs 需要的 CRC 与字符串辅助 ---- */

uint32_t xinux_lfs_crc(uint32_t crc, const void *buffer, uint32_t size)
{
    static const u32 table[2] = { 0x00000000u, 0x1DB71064u };
    const u8 *data = (const u8 *)buffer;
    crc = ~crc;
    for (u32 i = 0; i < size; i++) {
        crc ^= data[i];
        crc = (crc >> 4) ^ table[crc & 0xF];
        crc = (crc >> 4) ^ table[crc & 0xF];
    }
    return ~crc;
}

unsigned long xinux_strcspn(const char *s, const char *reject)
{
    usize n = 0;
    while (s[n]) {
        for (usize i = 0; reject[i]; i++)
            if (s[n] == reject[i]) return n;
        n++;
    }
    return n;
}

unsigned long xinux_strspn(const char *s, const char *accept)
{
    usize n = 0;
    while (s[n]) {
        int found = 0;
        for (usize i = 0; accept[i]; i++)
            if (s[n] == accept[i]) { found = 1; break; }
        if (!found) return n;
        n++;
    }
    return n;
}

/* strcpy / strchr：littlefs 路径处理用 */
char *strcpy(char *d, const char *s)
{
    char *r = d;
    while ((*d++ = *s++)) { }
    return r;
}

char *strchr(const char *s, int c)
{
    while (*s) {
        if (*s == (char)c) return (char *)s;
        s++;
    }
    return (c == 0) ? (char *)s : NULL;
}


/* ---- littlefs 需要但内核没有堆：分配请求一律失败 ----
 * 上层必须通过 lfs_config 提供静态缓冲（当前 XLFS 只用单块缓存）。 */
void *lfs_malloc(unsigned long size) { (void)size; return NULL; }
void  lfs_free(void *p) { (void)p; }
