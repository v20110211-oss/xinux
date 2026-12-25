# 第三方代码引入：littlefs 与 LZ4

## 1. 引入决策

| 组件 | 来源 | 许可 | 行数 | 用途 |
|---|---|---|---|---|
| littlefs | `littlefs-project/littlefs` | **BSD-3-Clause** | ~14k | 掉电安全的日志文件系统 |
| LZ4 | `lz4/lz4` | **BSD-2-Clause** | ~9k | 镜像 / XUM 更新包压缩 |

**为什么选这两个**：

- littlefs 是**为掉电场景设计**的：写操作有原子性保证，崩溃后能恢复到一致状态。
  这正是架构文档 19.1「日志与崩溃恢复」要求的，自己从零写透需要数年。
- LZ4 解压速度极快（数百 MB/s），且**解压端不需要动态内存**，适合早期内核。

**为什么不引入更大的项目**：

| 项目 | 行数 | 许可 | 不引入原因 |
|---|---|---|---|
| pico-sdk | 317k | MIT | 绑死 Cortex-M0+/RP2040，与多架构目标冲突 |
| zlib | 47k | Zlib | 功能与 LZ4 重叠，速度慢一个数量级 |
| Linux 内核 | 3500 万 | **GPL-2.0** | 传染性许可，不可用于非 GPL 项目 |
| xv6 | 9.4k | MIT | 作为**参考实现**放 third_party，不直接链接（见 README） |

## 2. littlefs 适配记录

### 2.1 环境差异
littlefs 默认依赖 libc。内核环境需要：

| 需要 | 内核提供方式 |
|---|---|
| `<stdint.h>` 类型 | 在 `xinux_lfs_config.h` 里 typedef |
| `memset/memcpy/memcmp` | `tree/kernel/xlfs_glue.c` |
| `strlen/strcpy/strchr` | `tree/kernel/xlfs_glue.c` |
| `strspn/strcspn` | `xlfs_glue.c`（路径解析用） |
| `malloc/free` | **禁用**（`LFS_NO_MALLOC`），由上层提供静态缓冲 |
| `assert/printf` | 全部关闭（`LFS_NO_*`） |
| `lfs_crc` | 自实现（与 littlefs 原版一致的 CRC-32 变体） |

### 2.2 配置文件
`third_party/littlefs/xinux_lfs_config.h` 通过 `-DLFS_CONFIG=xinux_lfs_config.h` 注入。
**这是唯一允许的改动方式**：`lfs.c` 本身一行未改。

### 2.3 块设备适配
`xlfs_glue.c` 中的 `bd_read/bd_prog/bd_erase`：
- 全部走 `xblk_read/xblk_write`，不直接碰驱动。
- 单块缓存：littlefs 要求 `read_size` 对齐，缓存避免重复读。
- `erase` 写 0xFF（littlefs 的擦除语义）。

## 3. LZ4 适配记录

- 用 `-ffreestanding -fno-builtin` 编译，零错误。
- 仅用 `lz4.c`（不用 `lz4frame.c` / `lz4hc.c`），保持最小。
- 解压不需要额外内存：`LZ4_decompress_safe(dst, src, srcLen, dstCap)`。

## 4. 验证状态

| 项 | 状态 |
|---|---|
| littlefs 编译（freestanding，零错误） | ✅ |
| LZ4 编译（freestanding，零错误） | ✅ |
| 目标文件大小 | littlefs 34.8 KB / LZ4 58.4 KB |
| 挂载到 XBLK 设备 | 🔧 待交叉编译后用 QEMU + virtio-blk 验证 |
| 掉电一致性测试 | ⬜ 待做（模拟随机断电，验证重挂成功） |
| LZ4 压缩往返 | ⬜ 待做 |

## 5. 不变量

1. `third_party/` 下的**原始文件不得修改**，所有适配通过配置文件与 glue 层完成。
2. 每次升级第三方版本，必须重跑第 4 节的全部验证。
3. 许可文件必须随源码一起保留（`LICENSE` 已在各自目录）。
