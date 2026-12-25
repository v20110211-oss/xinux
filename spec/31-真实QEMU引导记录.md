# Xinux 真实 QEMU 引导记录

## 1. 里程碑

**2026-12-14：Xinux 在 QEMU 里从光盘引导，跑完 18 个启动阶段、92 项自检，输出 `XINUX: boot ok`。**

这是第一个真实运行（非主机侧模拟）的版本。

## 2. 引导链路（最终方案）

```
光盘 (ISO, El Torito)
   ↓ ISOLINUX 6.04
   ↓ mboot.c32（Multiboot 加载器）
   ↓ /boot/xinux.elf
   ↓ 内核入口 _start（保护模式 → 长模式）
   ↓ xinux_main
```

### 为什么不用 `-kernel`

| 尝试 | 结果 |
|---|---|
| `qemu -kernel xinux.bin` | `invalid kernel header`（裸 multiboot2 不被接受） |
| `qemu -kernel xinux.elf` | `Error loading uncompressed kernel without PVH ELF Note` |
| 加 PVH note 后再 `-kernel` | ✅ **可用**（NOTE 段需保留） |
| ISO + ISOLINUX `KERNEL` 直接加载 ELF | `Booting kernel failed: Invalid argument` |
| ISO + ISOLINUX **mboot.c32** | ✅ **可用**（最终采用） |

### 关键修法

1. **链接脚本保留 `.note.Xen`** —— 原 `/DISCARD/ : { *(.note*) }` 把 PVH note 丢了，
   QEMU 因此拒绝引导。
2. **multiboot2 头必须在镜像前 32KiB** —— 已通过 `.text : ALIGN(4096) { KEEP(*(.multiboot)) … }` 保证。
3. **ISO 里放 ELF 而不是扁平 bin** —— ISOLINUX/mboot 按 ELF 段加载，扁平 bin 没有段信息。
4. **mboot.c32 模块必须打包进 ISO** —— 缺它 `KERNEL` 指向 ELF 会失败。
5. **没有引导参数时的回退页池** —— PVH 直接引导时 `xboot_params_t` 为 NULL，
   `xmm_init` 从 `__kernel_end` 后 2MiB 对齐处划 64MiB 安全区。

## 3. 启动输出（节选）

```
  ██   ██ ██ ███    ██ ██   ██ ██   ██
   ██ ██  ██ ████   ██ ██   ██  ██ ██
    ███   ██ ██ ██  ██ ██   ██   ███
   ██ ██  ██ ██  ██ ██ ██   ██  ██ ██
  ██   ██ ██ ██   ████  █████  ██   ██

            Xinux 0.1  (draft)
  ────────────────────────────────────────────────

  [ OK ] hardware abstraction layer
  [ OK ] cpu and timers ready: 100 Hz
  [ OK ] memory
  [ OK ] exception and irq vectors installed
  [ OK ] security domains established
  [ OK ] encrypted state ledger engaged
  [ OK ] capabilities and access control ready
  [ OK ] inter-process communication ready
  [ OK ] system call entry ready
  [ OK ] file system mounted
  [ OK ] device drivers bound: 2
  [ OK ] network stack ready
  [ OK ] sandbox services ready
  [ OK ] language: zh-Hans-CN
  [ OK ] legal terms loaded
  [WARN] boot manifest: pending from loader
  [ OK ] subsystem self-test: 92 checks

  boot complete

XINUX: boot ok
```

（`[WARN] boot manifest` 是预期行为：还没有引导器提供签名清单，系统如实标注，不假装已验证。）

## 4. 可复现命令

```sh
./tools/build.sh x86_64          # 交叉编译内核
./tools/mkiso.sh x86_64          # 打 ISO
./tools/check.sh x86_64          # 构建 + ISO + QEMU 断言（一键）
```

`check.sh` 的判定：串口日志中出现 `XINUX: boot ok` 即通过。

## 5. 交叉编译器状态

| 架构 | binutils | gcc | 内核构建 |
|---|---|---|---|
| x86_64 | ✅ | ✅ 13.3.0 | ✅ 产出 1.45MB ELF |
| i686 | ⬜ | 🔧 构建中 | ⬜ |
| aarch64 | ⬜ | ⬜ | ⬜ |
| riscv64 | ⬜ | ⬜ | ⬜ |

> i686 的 gcc 构建反复在 configure 阶段被中断（proot 环境内存紧张：
> 可用内存 2.4G、swap 已用 6.9G）。这不是代码问题，是宿主资源限制。

## 6. 遗留问题（如实记录）

1. **没有用户态** —— 内核跑完自检后 `halt`，没有 init 进程。
2. ~~没有调度器真正切换~~ —— **已完成**：内核线程在 QEMU 里真实运行，
   实测输出 `kthread: 完成 5 次让出`，退出后正确回到主线程继续启动。
3. **IDT 已装载但异常未测** —— `#PF` 等尚未触发验证。
4. **引导清单未验证** —— LBV 显示 WARN，需要引导器提供。
5. **ISO 菜单里的 APPEND 参数未解析** —— 内核目前忽略 cmdline。
