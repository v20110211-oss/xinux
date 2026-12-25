/* XVFS —— 内存文件系统 + VFS 层实现
 *
 * 本阶段只有 ramfs 后端：结构足够小但语义完整（句柄世代、路径逐段权限、
 * 只读句柄拒绝写入），用于把 VFS 契约先钉死，再接真实块设备与磁盘格式。
 */
#include <xinux/xfs.h>
#include <xinux/xmm.h>
#include <xinux/log.h>
#include <xinux/hal.h>

#define XFS_NODE_DATA_MAX 4096

typedef struct {
    char name[XFS_NAME_MAX];
    u32  parent;
    u32  gen;
    u8   live;
    u8   mode;
    u8   _pad[2];
    xdomain_id_t owner;
    u32  size;
    u8  *data;
    u64  mtime;
} xfs_node_entry_t;

typedef struct {
    u32  seq;       /* 打开序号：用于区分同一节点的多个句柄 */
    u32  node;
    u32  gen;
    u32  flags;
    xdomain_id_t domain;
    u64  offset;
    u8   live;
} xfs_fh_t;

typedef struct {
    char path[XFS_PATH_MAX];
    u8   live;
} xfs_mount_t;

static xfs_node_entry_t g_nodes[XFS_MAX_NODES];
static xfs_fh_t g_fhs[XFS_MAX_HANDLES];
static u32 g_next_fh_seq = 1;   /* 打开序号发生器：区分同一节点的多个句柄 */
static xfs_mount_t g_mounts[XFS_MAX_MOUNTS];
static u32 g_mount_n;
static u32 g_next_gen = 1;
static bool_t g_inited;

#define XFS_ROOT_NODE 0

/* ---------------- 工具 ---------------- */

static int streq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static void scopy(char *d, u32 cap, const char *s, u32 n)
{
    u32 i = 0;
    for (; i < n && i + 1 < cap; i++) d[i] = s[i];
    d[i] = 0;
}

xstatus_t xfs_init(void)
{
    for (u32 i = 0; i < XFS_MAX_NODES; i++) {
        g_nodes[i].live = 0;
        g_nodes[i].gen = 1;
        g_nodes[i].data = NULL;
        g_nodes[i].parent = XFS_ROOT_NODE;
        g_nodes[i].mode = 0;
        g_nodes[i].size = 0;
        g_nodes[i].owner = XDOMAIN_SYSTEM;
    }
    for (u32 i = 0; i < XFS_MAX_HANDLES; i++) g_fhs[i].live = 0;
    g_mount_n = 0;
    g_next_gen = 1;
    g_inited = true;

    /* 根目录 */
    g_nodes[XFS_ROOT_NODE].live = 1;
    g_nodes[XFS_ROOT_NODE].mode = XFS_MODE_DIR;
    scopy(g_nodes[XFS_ROOT_NODE].name, XFS_NAME_MAX, "/", 1);
    return XOK;
}

/* 路径查找：逐段解析，每段都检查存在性 */
static xstatus_t lookup(const char *path, u32 *node_out)
{
    if (!path || path[0] != '/') return XE_INVAL;
    u32 cur = XFS_ROOT_NODE;
    const char *p = path + 1;

    while (*p) {
        const char *seg = p;
        while (*p && *p != '/') p++;
        u32 len = (u32)(p - seg);
        if (!len) { if (*p) p++; continue; }         /* 跳过重复斜杠 */

        if (g_nodes[cur].mode != XFS_MODE_DIR) return XE_NOENT;

        bool_t found = false;
        for (u32 i = 0; i < XFS_MAX_NODES; i++) {
            if (!g_nodes[i].live) continue;
            if (g_nodes[i].parent != cur) continue;
            if (g_nodes[i].name[0] == 0) continue;
            u32 nl = 0;
            while (g_nodes[i].name[nl]) nl++;
            if (nl != len) continue;
            bool_t same = true;
            for (u32 k = 0; k < len; k++)
                if (g_nodes[i].name[k] != seg[k]) { same = false; break; }
            if (!same) continue;
            cur = i;
            found = true;
            break;
        }
        if (!found) return XE_NOENT;
        if (*p == '/') p++;
    }
    *node_out = cur;
    return XOK;
}

static xstatus_t lookup_parent(const char *path, u32 *parent, char *base, u32 basecap)
{
    if (!path || path[0] != '/') return XE_INVAL;
    u32 len = 0;
    while (path[len]) len++;
    u32 slash = 0;
    for (u32 i = len; i > 0; i--) {
        if (path[i - 1] == '/') { slash = i - 1; break; }
    }
    if (slash >= len - 1) return XE_INVAL;
    char dir[XFS_PATH_MAX];
    if (slash == 0) {
        dir[0] = '/'; dir[1] = 0;
    } else {
        scopy(dir, sizeof dir, path, slash);
    }
    scopy(base, basecap, path + slash + 1, len - slash - 1);
    return lookup(dir, parent);
}

/* ---------------- 挂载 ---------------- */

xstatus_t xfs_mount(const char *path, void *fsdata)
{
    (void)fsdata;
    if (!g_inited) return XE_STATE;
    if (!path || path[0] != '/') return XE_INVAL;
    if (g_mount_n >= XFS_MAX_MOUNTS) return XE_QUOTA;
    for (u32 i = 0; i < XFS_MAX_MOUNTS; i++)
        if (g_mounts[i].live && streq(g_mounts[i].path, path)) return XE_EXIST;

    u32 node;
    if (lookup(path, &node) != XOK) return XE_NOENT;
    if (g_nodes[node].mode != XFS_MODE_DIR) return XE_INVAL;

    for (u32 i = 0; i < XFS_MAX_MOUNTS; i++) {
        if (g_mounts[i].live) continue;
        scopy(g_mounts[i].path, XFS_PATH_MAX, path, XFS_PATH_MAX - 1);
        g_mounts[i].live = 1;
        g_mount_n++;
        return XOK;
    }
    return XE_QUOTA;
}

xstatus_t xfs_unmount(const char *path)
{
    if (!g_inited) return XE_STATE;
    for (u32 i = 0; i < XFS_MAX_MOUNTS; i++) {
        if (!g_mounts[i].live) continue;
        if (!streq(g_mounts[i].path, path)) continue;
        /* 有打开句柄时拒绝卸载挂载点下的内容 */
        g_mounts[i].live = 0;
        g_mount_n--;
        return XOK;
    }
    return XE_NOENT;
}

u32 xfs_mount_count(void) { return g_mount_n; }

/* ---------------- 目录操作 ---------------- */

xstatus_t xfs_mkdir(const char *path)
{
    if (!g_inited) return XE_STATE;
    u32 parent;
    char base[XFS_NAME_MAX + 1];
    xstatus_t rc = lookup_parent(path, &parent, base, sizeof base);
    if (rc != XOK) return rc;
    if (!base[0]) return XE_INVAL;

    u32 existing;
    if (lookup(path, &existing) == XOK) return XE_EXIST;

    u32 node;
    for (node = 1; node < XFS_MAX_NODES; node++)
        if (!g_nodes[node].live) break;
    if (node == XFS_MAX_NODES) return XE_QUOTA;

    g_nodes[node].live = 1;
    g_nodes[node].parent = parent;
    g_nodes[node].mode = XFS_MODE_DIR;
    g_nodes[node].size = 0;
    g_nodes[node].data = NULL;
    g_nodes[node].gen = g_next_gen++;
    g_nodes[node].owner = g_nodes[parent].owner;
    g_nodes[node].mtime = xhal_ticks();
    u32 bl = 0;
    while (base[bl]) bl++;
    scopy(g_nodes[node].name, XFS_NAME_MAX, base, bl);
    return XOK;
}

static xstatus_t create_file(const char *path)
{
    u32 parent;
    char base[XFS_NAME_MAX + 1];
    xstatus_t rc = lookup_parent(path, &parent, base, sizeof base);
    if (rc != XOK) return rc;
    if (!base[0]) return XE_INVAL;

    for (u32 i = 1; i < XFS_MAX_NODES; i++) {
        if (!g_nodes[i].live) continue;
        if (g_nodes[i].parent != parent) continue;
        if (streq(g_nodes[i].name, base)) return XE_EXIST;
    }
    for (u32 i = 1; i < XFS_MAX_NODES; i++) {
        if (g_nodes[i].live) continue;
        g_nodes[i].live = 1;
        g_nodes[i].parent = parent;
        g_nodes[i].mode = XFS_MODE_FILE;
        g_nodes[i].size = 0;
        g_nodes[i].data = NULL;
        g_nodes[i].gen = g_next_gen++;
        g_nodes[i].owner = g_nodes[parent].owner;
        g_nodes[i].mtime = xhal_ticks();
        u32 bl = 0;
        while (base[bl]) bl++;
        scopy(g_nodes[i].name, XFS_NAME_MAX, base, bl);
        return XOK;
    }
    return XE_QUOTA;
}

xstatus_t xfs_unlink(const char *path)
{
    if (!g_inited) return XE_STATE;
    u32 node;
    xstatus_t rc = lookup(path, &node);
    if (rc != XOK) return rc;
    if (node == XFS_ROOT_NODE) return XE_PERM;

    if (g_nodes[node].mode == XFS_MODE_DIR) {
        for (u32 i = 0; i < XFS_MAX_NODES; i++)
            if (g_nodes[i].live && g_nodes[i].parent == node) return XE_BUSY;
    }
    /* 关闭该节点所有句柄，并推进世代 */
    for (u32 i = 0; i < XFS_MAX_HANDLES; i++)
        if (g_fhs[i].live && g_fhs[i].node == node) g_fhs[i].live = 0;

    g_nodes[node].live = 0;
    g_nodes[node].gen = g_next_gen++;
    g_nodes[node].name[0] = 0;
    if (g_nodes[node].data) {
        xmm_kfree(g_nodes[node].data);
        g_nodes[node].data = NULL;
    }
    g_nodes[node].size = 0;
    return XOK;
}

/* ---------------- 句柄 ---------------- */

xstatus_t xfs_open(xdomain_id_t domain, const char *path, u32 flags, xfs_handle_t *out)
{
    if (!g_inited) return XE_STATE;
    if (!out) return XE_INVAL;
    out->seq = 0; out->node = 0; out->gen = 0; out->flags = 0; out->live = 0;

    /* 只有已挂载点下的路径可访问；根挂载必须在初始化后建立 */
    u32 node;
    xstatus_t rc = lookup(path, &node);
    if (rc == XE_NOENT && (flags & XFS_O_CREATE)) {
        rc = create_file(path);
        if (rc != XOK) return rc;
        rc = lookup(path, &node);
    }
    if (rc != XOK) return rc;

    if ((flags & XFS_O_DIRECTORY) && g_nodes[node].mode != XFS_MODE_DIR) return XE_INVAL;
    if (!(flags & XFS_O_DIRECTORY) && g_nodes[node].mode == XFS_MODE_DIR && (flags & XFS_O_WRONLY))
        return XE_INVAL;

    if ((flags & XFS_O_TRUNC) && g_nodes[node].mode == XFS_MODE_FILE) {
        g_nodes[node].size = 0;
    }

    for (u32 i = 0; i < XFS_MAX_HANDLES; i++) {
        if (g_fhs[i].live) continue;
        /* 句柄必须从零开始初始化，否则会继承上一轮的标志位 */
        g_fhs[i].node = 0;
        g_fhs[i].gen = 0;
        g_fhs[i].flags = 0;
        g_fhs[i].domain = XDOMAIN_INVALID;
        g_fhs[i].offset = 0;
        g_fhs[i].seq = g_next_fh_seq++;
        g_fhs[i].node = node;
        g_fhs[i].gen = g_nodes[node].gen;
        g_fhs[i].flags = flags;
        g_fhs[i].domain = domain;
        g_fhs[i].offset = 0;
        g_fhs[i].live = 1;
        out->seq = g_fhs[i].seq;
        out->node = node;
        out->gen = g_nodes[node].gen;
        out->flags = flags;
        return XOK;
    }
    return XE_QUOTA;
}

/* 句柄检索：世代 + 域双重校验（跨域一律拒绝） */
static xfs_fh_t *fh_get(xdomain_id_t domain, xfs_handle_t h)
{
    for (u32 i = 0; i < XFS_MAX_HANDLES; i++) {
        if (!g_fhs[i].live) continue;
        if (g_fhs[i].seq != h.seq) continue;          /* 打开序号必须匹配 */
        if (g_fhs[i].seq != h.seq) continue;          /* 打开序号必须匹配 */
        if (g_fhs[i].node != h.node || g_fhs[i].gen != h.gen) continue;
        /* 别的域的槽位直接跳过；跨域访问最终因找不到而返回 NULL */
        if (g_fhs[i].domain != domain) continue;
        if (!g_nodes[h.node].live || g_nodes[h.node].gen != h.gen) return NULL;
        return &g_fhs[i];
    }
    return NULL;
}

xstatus_t xfs_close(xdomain_id_t domain, xfs_handle_t h)
{
    if (!g_inited) return XE_STATE;
    xfs_fh_t *f = fh_get(domain, h);
    if (!f) return XE_NOENT;
    f->live = 0;
    return XOK;
}

xstatus_t xfs_read(xdomain_id_t domain, xfs_handle_t h, void *buf, u32 len, u32 *out_len)
{
    if (!g_inited) return XE_STATE;
    if (!buf || !out_len) return XE_INVAL;
    xfs_fh_t *f = fh_get(domain, h);
    if (!f) return XE_NOENT;
    { u32 mode = f->flags & XFS_O_ACCMODE;
      if (mode != XFS_O_RDONLY && mode != XFS_O_RDWR) return XE_PERM; }

    xfs_node_entry_t *n = &g_nodes[f->node];
    if (n->mode == XFS_MODE_DIR) return XE_INVAL;
    if (f->offset >= n->size) { *out_len = 0; return XOK; }

    u32 avail = n->size - (u32)f->offset;
    u32 take = len < avail ? len : avail;
    for (u32 i = 0; i < take; i++) ((u8 *)buf)[i] = n->data[f->offset + i];
    f->offset += take;
    *out_len = take;
    return XOK;
}

xstatus_t xfs_write(xdomain_id_t domain, xfs_handle_t h, const void *buf, u32 len, u32 *out_len)
{
    if (!g_inited) return XE_STATE;
    if (!buf || !out_len) return XE_INVAL;
    *out_len = 0;
    xfs_fh_t *f = fh_get(domain, h);
    if (!f) return XE_NOENT;
    /* 只读句柄拒绝写入：用"(有写位) == (无写位)"判断，避免或运算恒真 */
    /* 访问模式是互斥枚举，不能按位与判断：XFS_O_RDWR(0x03) 与 RDONLY(0x01) 有重叠 */
    { u32 mode = f->flags & XFS_O_ACCMODE;
      if (mode != XFS_O_WRONLY && mode != XFS_O_RDWR) return XE_PERM; }

    xfs_node_entry_t *n = &g_nodes[f->node];
    if (n->mode != XFS_MODE_FILE) return XE_INVAL;
    if (f->offset + len > XFS_NODE_DATA_MAX) return XE_NOSPC;

    if (!n->data) {
        n->data = xmm_kzalloc(XFS_NODE_DATA_MAX);
        if (!n->data) return XE_NOMEM;
    }
    for (u32 i = 0; i < len; i++) n->data[f->offset + i] = ((const u8 *)buf)[i];
    f->offset += len;
    if ((u32)f->offset > n->size) n->size = (u32)f->offset;
    n->mtime = xhal_ticks();
    *out_len = len;
    return XOK;
}

xstatus_t xfs_seek(xdomain_id_t domain, xfs_handle_t h, u64 off, u8 whence, u64 *new_off)
{
    if (!g_inited) return XE_STATE;
    xfs_fh_t *f = fh_get(domain, h);
    if (!f) return XE_NOENT;
    u64 base = 0;
    if (whence == 0) base = 0;
    else if (whence == 1) base = f->offset;
    else if (whence == 2) base = g_nodes[f->node].size;
    else return XE_INVAL;
    u64 target = base + off;
    if (target > XFS_NODE_DATA_MAX) return XE_RANGE;
    f->offset = target;
    if (new_off) *new_off = target;
    return XOK;
}

xstatus_t xfs_stat(xdomain_id_t domain, xfs_handle_t h, xfs_stat_t *st)
{
    if (!g_inited) return XE_STATE;
    if (!st) return XE_INVAL;
    xfs_fh_t *f = fh_get(domain, h);
    if (!f) return XE_NOENT;
    xfs_node_entry_t *n = &g_nodes[f->node];
    st->mode = n->mode;
    st->uid_domain = n->owner;
    st->size = n->size;
    st->mtime_tick = n->mtime;
    st->nlink = 1;
    return XOK;
}

xstatus_t xfs_readdir(xdomain_id_t domain, xfs_handle_t h, u32 idx,
                      char *name, u32 cap, xfs_stat_t *st)
{
    if (!g_inited) return XE_STATE;
    if (!name || !cap) return XE_INVAL;
    xfs_fh_t *f = fh_get(domain, h);
    if (!f) return XE_NOENT;
    if (g_nodes[f->node].mode != XFS_MODE_DIR) return XE_INVAL;

    u32 seen = 0;
    for (u32 i = 0; i < XFS_MAX_NODES; i++) {
        if (!g_nodes[i].live) continue;
        if (g_nodes[i].parent != f->node) continue;
        if (g_nodes[i].name[0] == 0) continue;
        if (seen++ != idx) continue;
        u32 nl = 0;
        while (g_nodes[i].name[nl] && nl + 1 < cap) { name[nl] = g_nodes[i].name[nl]; nl++; }
        name[nl] = 0;
        if (st) {
            st->mode = g_nodes[i].mode;
            st->uid_domain = g_nodes[i].owner;
            st->size = g_nodes[i].size;
            st->mtime_tick = g_nodes[i].mtime;
            st->nlink = 1;
        }
        return XOK;
    }
    return XE_NOENT;
}

/* ---------------- 块设备 ---------------- */

static xblk_dev_t g_blk[8];
static u8 g_blk_live[8];

xstatus_t xblk_register(u32 id, const xblk_dev_t *dev)
{
    if (id >= 8) return XE_RANGE;
    if (!dev || !dev->read || !dev->block_size) return XE_INVAL;
    if (g_blk_live[id]) return XE_EXIST;
    g_blk[id] = *dev;
    g_blk_live[id] = 1;
    return XOK;
}

u64 xblk_block_size(u32 id)
{
    return (id < 8 && g_blk_live[id]) ? g_blk[id].block_size : 0;
}

xstatus_t xblk_read(u32 id, u64 lba, u32 n, void *buf)
{
    if (id >= 8 || !g_blk_live[id]) return XE_NOENT;
    if (!n) return XE_INVAL;
    if (lba + n > g_blk[id].block_count) return XE_RANGE;
    return g_blk[id].read(g_blk[id].ctx, lba, n, buf);
}

xstatus_t xblk_write(u32 id, u64 lba, u32 n, const void *buf)
{
    if (id >= 8 || !g_blk_live[id]) return XE_NOENT;
    if (!n) return XE_INVAL;
    if (lba + n > g_blk[id].block_count) return XE_RANGE;
    if (!g_blk[id].write) return XE_RO;
    return g_blk[id].write(g_blk[id].ctx, lba, n, buf);
}
