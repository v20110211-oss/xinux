# G9 虚拟文件系统与块设备（XFS / XBLK）

## 1. 命名提醒
`XFS` 与既有同名文件系统冲突（架构文档 19.3）。**正式名称暂定 `XVFS`**（Xinux Virtual
File System），代码前缀 `xfs_` 保留以免大范围改名，注册表里登记为 `XVFS`。

## 2. 目标
先建 VFS 抽象，再定磁盘格式。本阶段**不实现磁盘格式**，只做：
- 对象模型（文件/目录/设备/管道/端点）
- 句柄语义与能力挂钩
- 真实可跑的内存文件系统 `xvfs-ram`（用于自测与早期用户态）
- 块设备接口 `xblk`（供未来 NVMe/virtio 对接）

## 3. 外部接口（冻结）

```c
/* 节点 */
typedef struct xfs_node xfs_node_t;
typedef struct { u32 node; u32 gen; u32 flags; } xfs_handle_t;   /* flags: 读写/执行 */

xstatus_t xfs_init(void);
xstatus_t xfs_mount(const char *path, const struct xfs_ops *ops, void *fsdata);
xstatus_t xfs_unmount(const char *path);

xstatus_t xfs_open(const char *path, u32 flags, xfs_handle_t *out);
xstatus_t xfs_close(xfs_handle_t h);
xstatus_t xfs_read(xfs_handle_t h, void *buf, u32 len, u32 *out_len);
xstatus_t xfs_write(xfs_handle_t h, const void *buf, u32 len, u32 *out_len);
xstatus_t xfs_seek(xfs_handle_t h, u64 off, u8 whence, u64 *new_off);
xstatus_t xfs_stat(xfs_handle_t h, struct xfs_stat *st);
xstatus_t xfs_mkdir(const char *path);
xstatus_t xfs_unlink(const char *path);
xstatus_t xfs_readdir(xfs_handle_t h, u32 idx, char *name, u32 cap, struct xfs_stat *st);

/* 块设备 */
typedef struct { u64 block_size; u64 block_count; void *ctx;
                 xstatus_t (*read)(void *ctx, u64 lba, u32 n, void *buf);
                 xstatus_t (*write)(void *ctx, u64 lba, u32 n, const void *buf); } xblk_dev_t;
xstatus_t xblk_register(u32 id, const xblk_dev_t *dev);
xstatus_t xblk_read(u32 id, u64 lba, u32 n, void *buf);
xstatus_t xblk_write(u32 id, u64 lba, u32 n, const void *buf);
```

## 4. 不变量
1. **路径解析**必须逐段校验执行权限（search 位），不能"开头通过就全程通过"。
2. 目录遍历中节点被删除不得导致悬空：句柄带世代号，失效返回 `XE_NOENT`。
3. `xfs_write` 不得越过能力范围写只读句柄。
4. 每个句柄必须关联域（G7）；跨域传递文件句柄需显式导出（本阶段不开放）。
5. VFS 层不假设底层块大小；块设备读写必须按 `block_size` 对齐。

## 5. 错误模型
| 场景 | 返回 |
|---|---|
| 路径不存在 | `XE_NOENT` |
| 句柄失效/世代不符 | `XE_NOENT` |
| 只读句柄写入 | `XE_PERM` |
| 目录非空删除 | `XE_BUSY` |
| 块越界 | `XE_RANGE` |
| 未挂载 | `XE_NOENT` |

## 6. 测试点（主机侧，ramfs）
- mkdir → open → write → seek → read 往返一致。
- 只读句柄写 → `XE_PERM`；跨域句柄 → `XE_PERM`。
- 删除文件后旧句柄 → `XE_NOENT`；重新创建同名文件不复活旧句柄（世代号）。
- readdir 遍历顺序稳定；空目录返回 `XE_NOENT` 结束标志。
- 块设备：越界 LBA 拒绝；非对齐读写按块补齐。

## 7. 与其他子系统的契约
- XOS 沙箱看到的是**受限视图**（白名单挂载点），由本层过滤。
- XBrowser 下载先进隔离区（一个独立挂载点）。
- AshWatch 核查沙箱销毁后残留的临时文件节点。
