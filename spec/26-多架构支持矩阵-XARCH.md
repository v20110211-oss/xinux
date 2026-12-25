# 多架构支持矩阵（XARCH）

## 1. 目标
Linux 支持 20+ 架构。Xinux 起步阶段不追求数量，但**架构抽象必须从一开始就成立**——
不能让某个架构的特例污染内核主体。

## 2. 分层规则（硬性）

```
内核主体（kernel/*.c）     ← 零架构代码，只用 xhal_* / asm 接口
        ↓
架构抽象层（include/xinux/hal.h）
        ↓
每架构实现（arch/<name>/）  ← 唯一允许出现特权指令、寄存器、页表格式的地方
```

**违规判定**：`kernel/*.c` 里出现 `__asm__`、`cr0~cr4`、`msr`、`mrs`、`svc`、
`ioremap` 之类的东西，一律视为架构泄漏，必须移入 `arch/`。

## 3. 架构注册表

每个架构在 `arch/<name>/arch_info.c` 中提供一个 `xarch_desc_t`，由内核统一枚举。
这样"支持哪些架构"变成一个**可查询的数据结构**，而不是散落在 #ifdef 里。

```c
typedef struct {
    const char *name;          /* "x86_64" */
    u32   bits;                /* 64 / 32 */
    u32   page_shift;          /* 12 = 4KiB */
    u32   max_cpus;
    u32   features;            /* XARCH_F_* 位图 */
    xaddr_t kernel_base;       /* 内核装载基址 */
    xaddr_t pool_base;         /* 早期页池基址 */
    bool_t (*init_early)(const xboot_params_t *);
    void   (*halt)(void) __attribute__((noreturn));
} xarch_desc_t;
```

## 4. 目标架构清单（按优先级）

| 批次 | 架构 | 位宽 | 页大小 | 中断控制器 | 状态 |
|---|---|---|---|---|---|
| 1 | x86_64 | 64 | 4K | APIC/PIC | 引导+上下文切换已写 |
| 1 | i686 | 32 | 4K | PIC | 引导已写 |
| 1 | aarch64 | 64 | 4K/16K | GIC | 引导已写 |
| 2 | riscv64 | 64 | 4K | PLIC | 待实现 |
| 2 | loongarch64 | 64 | 16K | LAPIC | 待实现 |
| 3 | armv7 (AArch32) | 32 | 4K | GIC | 待实现 |
| 3 | mips64 | 64 | 4K/16K | 待定 | 待实现 |
| 3 | powerpc64le | 64 | 4K/64K | XICS | 待实现 |
| 4 | s390x | 64 | 4K | 待定 | 待实现 |
| 4 | m68k | 32 | 4K | 待定 | 待实现 |

> 选批次的依据：**QEMU 是否好模拟 + 是否有公开架构手册**。
> 上表第 2、3、4 批都属于"能跑起来再谈优化"的范畴。

## 5. 汇编接口约定（每架构必须提供的符号）

| 符号 | 作用 |
|---|---|
| `_start` | 引导入口 |
| `xctx_switch(old, new)` | 上下文切换 |
| `xthread_start_trampoline` | 新线程首次进入 |
| `xint_entry_*` / `xisrN` | 异常/中断入口 |
| `xhal_*` 系列 | 见 `hal.h` |

## 6. 跨架构一致性测试（XCompat）

每个架构跑同一套**架构无关**用例：

1. 启动到 `boot ok`。
2. 上下文切换：两个线程交替计数，各计 1000 次。
3. 页分配：buddy 分配/释放 10^4 次，计数守恒。
4. 系统调用：编号非法返回 `XE_NOSYS`（不崩溃）。
5. 能力句柄：跨域查询被拒。

**任一项在某架构失败，该架构不得进入发行镜像。**

## 7. 当前进度

| 架构 | 引导 | HAL | 上下文切换 | IDT/GIC | 测试 |
|---|---|---|---|---|---|
| x86_64 | ✅ | ✅ | ✅ ctx.S | ✅ IDT + PIC | 主机侧已验 |
| i686 | ✅ | ✅ | ✅ ctx.S | ✅ PIC | 待交叉编译 |
| aarch64 | ✅ | ✅ | ✅ ctx.S | ✅ GICv2 | 待交叉编译 |
| riscv64 | ✅ | ✅ | ✅ ctx.S | ✅ PLIC | 待交叉编译 |
