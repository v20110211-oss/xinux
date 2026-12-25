# 联合集成与测试（XTest）

## 1. 测试分层

| 层 | 工具 | 触发 |
|---|---|---|
| L0 单元（主机侧，无硬件） | `tools/unit.sh`（C，复用内核源码） | 每次构建 |
| L1 布局门禁 | `tools/xtool xlayout` | 每次构建 |
| L2 启动冒烟 | `tools/check.sh <arch>`（QEMU 串口断言） | 每次构建 |
| L3 子系统联调 | `tools/qemu.sh <arch> debug` + gdb-multiarch | 手动/回归 |
| L4 故障注入 | 见 §4 | 阶段验收 |
| L5 模糊测试 | `XFuzz`（G16 之后） |  nightly |

## 2. 启动断言（L2 必须逐条匹配）
```
Xinux v0.1 (draft) arch=<arch>
cpu: id=0
xmm: 页池 ...
domains: ... 默认互相拒绝
xac: 已授权读 -> allow
xac: 无能力对象 -> deny（默认拒绝成立）
xac: 跨域未共享 deny / 已共享 allow
xac: 撤销后 deny
xac: 能力派生子集约束成立
XINUX: boot ok
```

## 3. 联合集成序（"逐个写，最后联合"的具体落地）
```
G1 骨架      → 单跑通
G2 XMM       → 单跑 + 与 G1 合跑
G3 XINT      → 单跑 + 与 G2 合跑
G4 XPM/XRS   → 三系统合跑
G5 XSC       → 挂到 G3 的中断入口，四系统合跑
G6 XIPC      → 与 G4/G5 合跑
G7 XHANDLE   → 与 G5 合跑（能力先行）
G8 AB-SSL    → 与 G7 合跑，核验链完整性
G9 XVFS      → 与 G2 合跑
G10 XDK      → 与 G2/G3 合跑
G11 XOS      → 与 G7/G8/G9 合跑
G12 XGS/XUI  → 与 G11 合跑（沙箱内渲染）
G13 XNS      → 与 G7 合跑
G14 XBA/LBV  → 与 G9 合跑
G15 XEngine  → 与 G11/G13 合跑
L10N/OOBE    → 与 G12 合跑（界面文案）
```

## 4. 故障注入清单
- 内存分配失败（每次 alloc 的第 N 次返回 NULL）。
- IPC 队列满 / 端点中途销毁。
- 引擎/驱动 bind 失败。
- 账本轮中途被篡改（模拟位翻转）。
- 沙箱销毁时故意泄漏一个句柄。
- OOBE 在 INSTALLING 中断电（序列化往返 + CRC）。

## 5. 通过标准
1. L0 全部用例通过，0 失败。
2. L2 三架构均出现 `XINUX: boot ok`。
3. 故障注入不导致"假成功"（必须返回明确错误或进入隔离/冻结）。
4. 任何测试不得以"跳过"方式通过。

## 6. 当前实测结果（主机侧整体联调）

`tests/unit/host_entry.c` 把内核启动链完整跑在宿主进程里（只替换 HAL 的硬件接口）：

```
=== Xinux 主机侧整体联调 ===
Xinux v0.1 (draft) arch=host
xmm: 页池 4096 页 (16384 KiB)
xdk: 绑定 2 个，失败 1 个
xengine: 已装载引擎 xweb-demo (api v1)
自检: 50 通过, 0 失败
XINUX: boot ok
```

覆盖的跨子系统断言：

| 断言 | 涉及子系统 |
|---|---|
| 授予→查询→跨域拒绝→撤销后失效 | XHANDLE + XAC + 域表 |
| 端点未共享拒绝 → 共享放行 → 队列满 `XE_AGAIN` → 销毁后句柄失效 | XIPC + AB |
| 创建/读写/seek + 跨域句柄不可用 | XVFS + 域 |
| 账户链完整 + 序号单调 + 回滚检测 | AB-SSL + SHA-384 |
| 配额拒绝 + 泄漏进入隔离 + 清扫 | XOS + AshWatch + XHANDLE |
| 版本不符引擎被拒 + 沙箱销毁后页面失效 | XENGINE + XOS |
| 默认无网络权 + 端口冲突 + 关闭后可重绑 | XNS |
| 默认中文 + 欢迎语 + 条款同意 + OOBE 顺序 + 序列化防篡改 | XL10N + XLEGAL + XOOBE |
| 未知字段清单整单失败 | XLBV |

## 7. 本轮修掉的真实缺陷（记录在案）
1. `XL10N find_table` 首个字符不匹配即 `return NULL` → 任何非中文语言都读不到表。
2. `XOS destroy` 撤销能力后未归零计数 → 把自己的清理动作误判成残留。
3. `XLBV parse` 关键字扫描把整个 KEY=VALUE 词吞掉 → 键值永远解析为空。
4. `XMM` 的 `static __always_inline` 重复限定、指针转整型的宽度假设。
5. `xtool xlayout` 把 `.bss`（SHT_NOBITS）误判为节越界。
