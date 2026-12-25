/* XVFS —— 虚拟文件系统与块设备（冻结接口，见 spec/10） */
#ifndef XINUX_XFS_H
#define XINUX_XFS_H
#include <xinux/types.h>
#include <xinux/error.h>
#include <xinux/domains.h>

#define XFS_NAME_MAX   64
#define XFS_PATH_MAX   256
#define XFS_MAX_NODES  256
#define XFS_MAX_HANDLES 128
#define XFS_MAX_MOUNTS 8

/* 打开标志 */
#define XFS_O_RDONLY 0x01
#define XFS_O_WRONLY 0x02
#define XFS_O_RDWR   0x03
#define XFS_O_CREATE 0x04
#define XFS_O_TRUNC  0x08
#define XFS_O_DIRECTORY 0x10
#define XFS_O_ACCMODE   0x03   /* 访问模式掩码：0=RDONLY 1=WRONLY 2=RW */

#define XFS_MODE_FILE  0x1
#define XFS_MODE_DIR   0x2
#define XFS_MODE_DEV   0x4

typedef struct {
    u32 mode;
    u32 uid_domain;
    u64 size;
    u64 mtime_tick;
    u32 nlink;
    u32 _pad;
} xfs_stat_t;

typedef struct {
    u32 seq;       /* 打开序号：同一节点的多个句柄通过它区分 */
    u32 node;
    u32 gen;
    u32 flags;
    u8  live;
    u8  _pad[3];
} xfs_handle_t;

typedef struct {
    u64 block_size;
    u64 block_count;
    void *ctx;
    xstatus_t (*read)(void *ctx, u64 lba, u32 n, void *buf);
    xstatus_t (*write)(void *ctx, u64 lba, u32 n, const void *buf);
} xblk_dev_t;

xstatus_t xfs_init(void);
xstatus_t xfs_mount(const char *path, void *fsdata);
xstatus_t xfs_unmount(const char *path);
u32       xfs_mount_count(void);

xstatus_t xfs_mkdir(const char *path);
xstatus_t xfs_unlink(const char *path);
xstatus_t xfs_open(xdomain_id_t domain, const char *path, u32 flags, xfs_handle_t *out);
xstatus_t xfs_close(xdomain_id_t domain, xfs_handle_t h);
xstatus_t xfs_read(xdomain_id_t domain, xfs_handle_t h, void *buf, u32 len, u32 *out_len);
xstatus_t xfs_write(xdomain_id_t domain, xfs_handle_t h, const void *buf, u32 len, u32 *out_len);
xstatus_t xfs_seek(xdomain_id_t domain, xfs_handle_t h, u64 off, u8 whence, u64 *new_off);
xstatus_t xfs_stat(xdomain_id_t domain, xfs_handle_t h, xfs_stat_t *st);
xstatus_t xfs_readdir(xdomain_id_t domain, xfs_handle_t h, u32 idx,
                      char *name, u32 cap, xfs_stat_t *st);

xstatus_t xblk_register(u32 id, const xblk_dev_t *dev);
xstatus_t xblk_read(u32 id, u64 lba, u32 n, void *buf);
xstatus_t xblk_write(u32 id, u64 lba, u32 n, const void *buf);
u64       xblk_block_size(u32 id);

#endif
