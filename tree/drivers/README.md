# Xinux 驱动目录

每个驱动一个子目录，结构见 `spec/90-驱动适配-官网获取与Linux移植.md`：

```
<name>/
├── MANIFEST        来源三元组（vendor / version / sha256）：随镜像签名
├── vendor/         厂商官网源码原样镜像（不手改）
├── patches/        对 vendor/ 的最小补丁，可机械重放
├── osif/           唯一允许改动的适配层（映射到 XMM/XHAL/XIPC）
└── xdk_glue.c      导出 xdk_ops_t，注册到 XDK
```

## 当前驱动清单

| 目录 | 目标 | 总线 | 信任级 | 状态 |
|---|---|---|---|---|
| `virtio_blk/` | 虚拟块设备（QEMU virtio-blk） | PCI | T1 | 实现中 |
| `virtio_net/` | 虚拟网卡（QEMU virtio-net） | PCI | T1 | 待接入 |
| `pl011/` | ARM PL011 串口 | 平台 | T0 | 已内建于 XHAL |
| `uart_16550/` | x86 COM1/COM2 | 平台 | T0 | 已内建于 XHAL |

## 硬性规则

1. **厂商代码不手改**：所有适配差异都放在 `patches/`，能机械重放。
2. **驱动失败不影响启动**：`xdk_load_all()` 会隔离失败的驱动（见 `spec/14`）。
3. **DMA 必须走 IOMMU**：`osif/os_dma.c` 不允许直接拿物理地址。
4. **每个驱动必须有卸载路径**，否则 `xdk_unregister` 返回 `XE_BUSY`。
5. **来源可追溯**：`MANIFEST` 缺 `sha256` 的驱动不得进入发行镜像。
