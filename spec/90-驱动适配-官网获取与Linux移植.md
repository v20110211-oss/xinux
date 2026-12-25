# 横切：驱动适配路线（官网源码 → Xinux XDK 移植）

## 1. 原则
1. **只从官方发布渠道取源码**：厂商官网 / 官方 Git 仓库 / 官方 Release 包；不使用第三方打包件。
2. **记录来源三元组**：`vendor / version / sha256`，写入 `tree/drivers/MANIFEST`，随镜像签名。
3. **适配层隔离**：厂商代码只允许改动 `osif/`（OS Interface）与 `build/`，驱动核心代码不手工改写。
4. **可回退**：每个驱动一个独立 `xdk_ops` 结构，加载失败不影响内核启动（可降级运行）。

## 2. 获取模板（逐厂商填写）
```
vendor:      <厂商>
product_url: <官网产品页>
source_url:  <官网源码下载直链>
version:     <版本号>
license:     <许可证原文位置>
sha256:      <下载后计算>
osif_files:  <需要对接的 OS 接口文件清单>
```

## 3. 移植骨架（每个驱动一套）
```
tree/drivers/<name>/
  MANIFEST            # 来源三元组
  vendor/             # 官网源码原样镜像（只做最小补丁，补丁放 patches/）
  patches/*.diff      # 不侵入 vendor/ 的差异，可机械重放
  osif/
    os_alloc.c        # → XMM 页分配
    os_time.c         # → XHAL 定时器
    os_lock.c         # → XIPC 自旋锁/互斥
    os_irq.c          # → XHAL 中断注册
    os_dma.c          # → XHAL DMA/IOMMU 映射
  xdk_glue.c          # → 导出 xdk_driver_ops
```

## 4. 必须映射的 OS 接口（Linux → Xinux）
| Linux 原语 | Xinux 替代 | 差异风险 |
|---|---|---|
| `kmalloc/kfree` | `xmm_alloc/xmm_free` | 无 DMA 一致性内存，需显式 `xmm_alloc_dma` |
| `ioremap` | `xhal_iomap` | 多架构页大小差异（4K/16K） |
| `request_irq` | `xdk_irq_register` | 中断号来源不同（ACPI MSI vs 平台 DT） |
| `copy_to_user` | `xipc_export` / `xfs_write` | 无 direct map 假设 |
| `spin_lock` | `xlock_spin` | 需关中断版本 |
| `dma_map_single` | `xhal_dma_map` | 必须走 IOMMU 域 |
| `pci_register_driver` | `xdk_pci_register` | 设备枚举由 XHAL 完成 |
| `modprobe` 依赖 | 静态 `xdk_ops` | 不提供符号解析，避免 ABI 漂移 |

## 5. 驱动信任等级
XAC 为每个驱动标注：
- `T0`：XHAL 内置（信任根之内）
- `T1`：签名内核模块（受 XDK ABI 约束）
- `T2`：用户态驱动宿主（经 XIPC + IOMMU，首选）

**首选 T2**：GPU、Wi-Fi、USB 控制器等复杂驱动放入用户态宿主，崩溃可重载。

## 6. 分阶段落地
| 阶段 | 驱动 | 目标 |
|---|---|---|
| 1 | 串口 / 定时器 / 中断控制器 | 已有（XHAL） |
| 2 | 虚拟块设备（virtio-blk） | XFS 联调 |
| 3 | NVMe | 真机存储 |
| 4 | PCIe 枚举 + MSI/MSI-X | 设备发现基线 |
| 5 | Ethernet（virtio-net → 官网 PCIe 网卡） | XNS 联调 |
| 6 | USB HID | 输入 |
| 7 | GPU（用户态宿主） | XGS 硬件加速 |
| 8 | Wi-Fi / 蓝牙 | 无线 |

## 7. 验收
- 驱动加载失败 → 内核继续启动，日志 `WRN`，对应能力不注册。
- 每个驱动必须有：`insmod 等价` 路径、卸载路径、故障注入用例（G11 AshWatch 覆盖残留检查）。

---

## 8. 当前已落地：virtio-blk（自研实现）

**位置**：`tree/drivers/virtio_blk/virtio_blk.c` + `MANIFEST`

这个驱动**不需要官网源码**：virtio 是 OASIS 公开规范，按规范自行实现即可，规避了
"厂商代码 + 适配层"的复杂度。它同时是 XDK 的第一个真实驱动，用来验证框架本身。

| 项 | 内容 |
|---|---|
| 规范 | Virtual I/O Device (VIRTIO) v1.0 / §5.2 Block Device |
| 接口 | Legacy PCI（`QUEUE_PFN`），单队列，队列深度 16 |
| 请求 | 三段描述符：请求头(RO) → 数据(RO/RW) → 状态字节(WO) |
| 完成方式 | 轮询 `used->idx`（接入 XINT 后改事件驱动） |
| 容量来源 | 设备配置区 u64（两个 32 位拼装） |
| 失败行为 | `bind` 返回错误 → XDK 隔离，内核继续启动，块设备不注册 |

### 8.1 验证计划（gcc 就绪后）

```sh
# 生成带 virtio 盘的镜像
qemu-system-x86_64 -kernel build/x86_64/xinux.bin \
  -drive file=disk.img,if=virtio,format=raw -m 256M -serial stdio
```

断言点：
1. 日志出现 `virtio-blk: <N> MiB 就绪 (blk0)`。
2. `xblk_read(0, 0, 1, buf)` 返回 `XOK`，读到分区表首字节。
3. 越界 LBA 返回 `XE_RANGE`。
4. 拔掉设备后 `bind` 失败但内核照常启动。

### 8.2 已知限制（明确记录，不假装完成）
- 只实现 Legacy 接口；现代 MMIO 接口（`common_cfg`）未实现。
- 无中断，靠轮询：CPU 占用高，仅用于早期验证。
- DMA 地址按恒等映射处理：**接入 IOMMU 前不得用于多域场景**。
- 不支持 `VIRTIO_BLK_T_FLUSH`（已定义常量但未接入）。
