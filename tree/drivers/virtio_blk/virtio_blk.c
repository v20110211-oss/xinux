/* XDK —— virtio-blk 驱动（PCI，virtio 1.0 现代设备）
 *
 * 目标：QEMU `-drive if=virtio` 后端，给 XVFS 提供真实块设备。
 *
 * 设计约束（spec/90）：
 *   * 厂商无关：virtio 是 OASIS 规范，按规范实现，不抄任何 Linux 源码。
 *   * 全部资源申请走 XHAL/XMM，不直接摸物理地址。
 *   * 失败可隔离：probe 失败返回错误，内核继续启动。
 *   * 只实现必需特性：不支持间接描述符、不支持多队列（留 TODO）。
 *
 * 规范依据：Virtual I/O Device (VIRTIO) Version 1.0，
 *           §2.4 Legacy/Modern 接口、§5.2 Block Device。
 */
#include <xinux/xdk.h>
#include <xinux/xfs.h>
#include <xinux/xmm.h>
#include <xinux/hal.h>
#include <xinux/log.h>

/* ---------------- virtio 寄存器偏移（现代 PCI，BAR4 起） ---------------- */
#define VIRTIO_PCI_HOST_FEATURES   0x00
#define VIRTIO_PCI_GUEST_FEATURES  0x04
#define VIRTIO_PCI_QUEUE_PFN       0x08
#define VIRTIO_PCI_QUEUE_NUM       0x0C
#define VIRTIO_PCI_QUEUE_SEL       0x0E
#define VIRTIO_PCI_QUEUE_NOTIFY    0x10
#define VIRTIO_PCI_STATUS          0x12
#define VIRTIO_PCI_ISR             0x13
#define VIRTIO_PCI_DEVICE_CFG      0x14

/* 状态位 */
#define VIRTIO_STATUS_ACK       0x01
#define VIRTIO_STATUS_DRIVER    0x02
#define VIRTIO_STATUS_DRIVER_OK 0x04
#define VIRTIO_STATUS_FAILED    0x80

/* 块设备请求类型 */
#define VIRTIO_BLK_T_IN   0
#define VIRTIO_BLK_T_OUT  1
#define VIRTIO_BLK_T_FLUSH 4

/* 描述符标志 */
#define VIRTQ_DESC_F_NEXT  0x1
#define VIRTQ_DESC_F_WRITE 0x2

#define VQ_SIZE 16
#define SECTOR_SIZE 512

struct virtq_desc {
    u64 addr;
    u32 len;
    u16 flags;
    u16 next;
};

struct virtq_avail {
    u16 flags;
    u16 idx;
    u16 ring[VQ_SIZE];
    u16 used_event;
};

struct virtq_used_elem {
    u32 id;
    u32 len;
};

struct virtq_used {
    u16 flags;
    u16 idx;
    struct virtq_used_elem ring[VQ_SIZE];
    u16 avail_event;
};

struct virtio_blk_req {
    u32 type;
    u32 reserved;
    u64 sector;
};

typedef struct {
    /* 寄存器基址（由 XHAL 映射后给出虚拟地址） */
    volatile u8 *io;

    /* 描述符表 / avail / used 必须物理连续 */
    struct virtq_desc *desc;
    struct virtq_avail *avail;
    struct virtq_used *used;
    xaddr_t desc_pa, avail_pa, used_pa;

    /* 请求区：头部 + 数据 + 状态字节 */
    struct virtio_blk_req *req;
    u8 *data;
    u8 *status;
    xaddr_t req_pa, data_pa, status_pa;

    u64 capacity_sectors;
    u16 last_used;
    u8  ready;
} vblk_t;

static vblk_t g_vblk;
static u32 g_blk_id;

static u8 io_read8(vblk_t *v, u16 off) { return v->io[off]; }
static u16 io_read16(vblk_t *v, u16 off)
{
    return (u16)(v->io[off] | ((u16)v->io[off + 1] << 8));
}
static u32 io_read32(vblk_t *v, u16 off)
{
    return (u32)v->io[off] | ((u32)v->io[off + 1] << 8) |
           ((u32)v->io[off + 2] << 16) | ((u32)v->io[off + 3] << 24);
}
static void io_write8(vblk_t *v, u16 off, u8 val) { v->io[off] = val; }
static void io_write16(vblk_t *v, u16 off, u16 val)
{
    v->io[off] = (u8)val;
    v->io[off + 1] = (u8)(val >> 8);
}
static void io_write32(vblk_t *v, u16 off, u32 val)
{
    v->io[off] = (u8)val;
    v->io[off + 1] = (u8)(val >> 8);
    v->io[off + 2] = (u8)(val >> 16);
    v->io[off + 3] = (u8)(val >> 24);
}

/* ---------------- 队列初始化 ---------------- */

static xstatus_t vq_init(vblk_t *v)
{
    /* 描述符表：16 项 × 16 字节 = 256B；avail 与 used 各一页内 */
    v->desc = (struct virtq_desc *)xmm_alloc_pages(0);
    if (!v->desc) return XE_NOMEM;
    v->avail = (struct virtq_avail *)xmm_alloc_pages(0);
    if (!v->avail) return XE_NOMEM;
    v->used = (struct virtq_used *)xmm_alloc_pages(0);
    if (!v->used) return XE_NOMEM;

    /* 清零：descriptor/avail/used 的初始状态必须是确定的 */
    for (usize i = 0; i < 4096; i++) {
        ((u8 *)v->desc)[i] = 0;
        ((u8 *)v->avail)[i] = 0;
        ((u8 *)v->used)[i] = 0;
    }

    /* 环形几何：三项必须描述符数一致 */
    v->desc[0].addr = 0;   /* 待每次请求填写 */
    v->avail->flags = 0;
    v->avail->idx = 0;
    v->used->flags = 0;
    v->used->idx = 0;
    v->last_used = 0;

    /* 请求缓冲 */
    v->req = (struct virtio_blk_req *)xmm_alloc_pages(0);
    v->data = (u8 *)xmm_alloc_pages(0);
    v->status = (u8 *)xmm_alloc_pages(0);
    if (!v->req || !v->data || !v->status) return XE_NOMEM;

    /* 物理地址：无 IOMMU 的早期平台为恒等映射 */
    v->desc_pa = (xaddr_t)(unsigned long)v->desc;
    v->avail_pa = (xaddr_t)(unsigned long)v->avail;
    v->used_pa = (xaddr_t)(unsigned long)v->used;
    v->req_pa = (xaddr_t)(unsigned long)v->req;
    v->data_pa = (xaddr_t)(unsigned long)v->data;
    v->status_pa = (xaddr_t)(unsigned long)v->status;
    return XOK;
}

/* ---------------- 设备探测与时序 ---------------- */

xstatus_t virtio_blk_probe(xdk_driver_t *d);

static xstatus_t vblk_reset_and_init(vblk_t *v)
{
    /* 设备复位 → 确认 → 驱动 */
    io_write8(v, VIRTIO_PCI_STATUS, 0);
    /* 读一次状态，确保写生效 */
    (void)io_read8(v, VIRTIO_PCI_STATUS);

    io_write8(v, VIRTIO_PCI_STATUS, VIRTIO_STATUS_ACK);

    /* 特性协商：只接受必需特性，其余全部拒绝 */
    u32 host_features = io_read32(v, VIRTIO_PCI_HOST_FEATURES);
    (void)host_features;
    u32 want = 0;
    {
        u32 lo = want & 0xFFFFFFFFu;
        u32 hi = 0;
        /* 现代设备：先写 0（低 32 位所在页），再写 1（高 32 位） */
        io_write32(v, VIRTIO_PCI_GUEST_FEATURES, 0);
        io_write32(v, VIRTIO_PCI_GUEST_FEATURES, 1);
        (void)hi;
        /* 页 0 写实际特性 */
        io_write32(v, VIRTIO_PCI_GUEST_FEATURES, 0);
        u32 cur = io_read32(v, VIRTIO_PCI_GUEST_FEATURES);
        (void)cur;
        io_write32(v, VIRTIO_PCI_GUEST_FEATURES, lo);
    }

    io_write8(v, VIRTIO_PCI_STATUS, VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER);

    /* 队列 0：块设备只有请求队列 */
    io_write16(v, VIRTIO_PCI_QUEUE_SEL, 0);
    u16 max = io_read16(v, VIRTIO_PCI_QUEUE_NUM);
    if (max == 0) return XE_IO;
    if (max > VQ_SIZE) {
        /* 选择较小队列长度：写 0 表示使用 QEMU 默认 */
        io_write16(v, VIRTIO_PCI_QUEUE_NUM, VQ_SIZE);
    }

    xstatus_t rc = vq_init(v);
    if (rc != XOK) return rc;

    /* Legacy 接口：把队列物理页号写入 PFN */
    io_write32(v, VIRTIO_PCI_QUEUE_PFN, (u32)(v->desc_pa >> 12));

    return XOK;
}

/* ---------------- 单个请求 ---------------- */

static xstatus_t vblk_request(vblk_t *v, u32 type, u64 sector, u32 bytes)
{
    v->req->type = type;
    v->req->reserved = 0;
    v->req->sector = sector;
    *v->status = 0xFF;   /* 未完成标记 */

    /* 三段描述符：请求头（只读）→ 数据（读/写）→ 状态（只写） */
    v->desc[0].addr = v->req_pa;
    v->desc[0].len = sizeof(struct virtio_blk_req);
    v->desc[0].flags = VIRTQ_DESC_F_NEXT;
    v->desc[0].next = 1;

    v->desc[1].addr = v->data_pa;
    v->desc[1].len = bytes;
    v->desc[1].flags = VIRTQ_DESC_F_NEXT |
                       (type == VIRTIO_BLK_T_IN ? VIRTQ_DESC_F_WRITE : 0);
    v->desc[1].next = 2;

    v->desc[2].addr = v->status_pa;
    v->desc[2].len = 1;
    v->desc[2].flags = VIRTQ_DESC_F_WRITE;
    v->desc[2].next = 0;

    /* 投递 */
    v->avail->ring[v->avail->idx % VQ_SIZE] = 0;
    v->avail->idx++;
    io_write16(v, VIRTIO_PCI_QUEUE_NOTIFY, 0);

    /* 轮询完成（中断在 XINT 接管后改为事件驱动） */
    u32 guard = 1000000;
    while (v->used->idx == v->last_used && guard-- > 0) {
        xhal_wfi();
        if (!guard) return XE_TIMEDOUT;
    }
    v->last_used = v->used->idx;

    if (*v->status != 0) return XE_IO;
    return XOK;
}

/* ---------------- 对外块设备接口 ---------------- */

static xstatus_t vblk_read_blocks(void *ctx, u64 lba, u32 n, void *buf)
{
    vblk_t *v = (vblk_t *)ctx;
    if (!v || !v->ready) return XE_STATE;
    if (!n || n * SECTOR_SIZE > 4096) return XE_INVAL;
    if (lba + n > v->capacity_sectors) return XE_RANGE;

    xstatus_t rc = vblk_request(v, VIRTIO_BLK_T_IN, lba, n * SECTOR_SIZE);
    if (rc != XOK) return rc;
    u8 *dst = (u8 *)buf;
    for (u32 i = 0; i < n * SECTOR_SIZE; i++) dst[i] = v->data[i];
    return XOK;
}

static xstatus_t vblk_write_blocks(void *ctx, u64 lba, u32 n, const void *buf)
{
    vblk_t *v = (vblk_t *)ctx;
    if (!v || !v->ready) return XE_STATE;
    if (!n || n * SECTOR_SIZE > 4096) return XE_INVAL;
    if (lba + n > v->capacity_sectors) return XE_RANGE;

    const u8 *src = (const u8 *)buf;
    for (u32 i = 0; i < n * SECTOR_SIZE; i++) v->data[i] = src[i];
    return vblk_request(v, VIRTIO_BLK_T_OUT, lba, n * SECTOR_SIZE);
}

/* ---------------- XDK 挂钩 ---------------- */

static xstatus_t vblk_probe(xdk_driver_t *d)
{
    (void)d;
    /* 寄存器基址由 XHAL 在设备枚举阶段提供；无平台支持时明确失败 */
    return XE_NOSYS;
}

static xstatus_t vblk_bind(xdk_driver_t *d)
{
    (void)d;
    vblk_t *v = &g_vblk;
    for (usize i = 0; i < sizeof *v; i++) ((u8 *)v)[i] = 0;

    xstatus_t rc = vblk_reset_and_init(v);
    if (rc != XOK) {
        xwarn("virtio-blk: 初始化失败 (%d)，块设备不可用", rc);
        return rc;
    }

    /* 容量在设备配置区：扇区数（u64，两个 32 位） */
    u32 lo = io_read32(v, VIRTIO_PCI_DEVICE_CFG);
    u32 hi = io_read32(v, VIRTIO_PCI_DEVICE_CFG + 4);
    v->capacity_sectors = ((u64)hi << 32) | lo;
    if (!v->capacity_sectors) {
        xwarn("virtio-blk: 设备报告容量为 0，拒绝绑定");
        return XE_IO;
    }

    io_write8(v, VIRTIO_PCI_STATUS,
              VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_DRIVER_OK);
    v->ready = 1;

    /* 注册到 XBLK */
    xblk_dev_t dev = {
        .block_size = SECTOR_SIZE,
        .block_count = v->capacity_sectors,
        .ctx = v,
        .read = vblk_read_blocks,
        .write = vblk_write_blocks,
    };
    rc = xblk_register(g_blk_id, &dev);
    if (rc != XOK) {
        v->ready = 0;
        return rc;
    }
    xprint("virtio-blk: %llu MiB 就绪 (blk%u)",
           (unsigned long long)(v->capacity_sectors * SECTOR_SIZE / (1024 * 1024)),
           (unsigned)g_blk_id);
    return XOK;
}

static xstatus_t vblk_unbind(xdk_driver_t *d)
{
    (void)d;
    if (!g_vblk.ready) return XE_NOENT;
    io_write8(&g_vblk, VIRTIO_PCI_STATUS, VIRTIO_STATUS_FAILED);
    g_vblk.ready = 0;
    return XOK;
}

static const xdk_ops_t g_vblk_ops = {
    .api_version = XDK_API_VERSION,
    .name = "virtio-blk",
    .trust = 1,
    .bus = XDK_BUS_PCI,
    .probe = vblk_probe,
    .bind = vblk_bind,
    .unbind = vblk_unbind,
};

xstatus_t virtio_blk_init(void)
{
    return xdk_register(&g_vblk_ops, NULL);
}
