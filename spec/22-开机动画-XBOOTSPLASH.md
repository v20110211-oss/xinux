# 开机动画（XBOOTSPLASH）

## 1. 定位
内核早期到桌面出现之间的**开机画面**：以「自检输出日志」为主视觉——
不是单纯转圈，而是把系统真实的检测、验证、加载过程逐行呈现出来，
让用户看到系统在做什么、做到哪一步、哪一步出了问题。

**原则：动画里的每一行都必须是真实事件。** 不允许伪造进度、不允许预先写好
「假装成功」的日志。自检失败必须立刻显示为失败（红色），而不是继续播完动画。

## 2. 两套呈现后端

| 后端 | 场景 | 输出 |
|---|---|---|
| `XBS_TEXT` | 串口 / 无图形环境 / 安装前 | 纯文本行，带状态标记 |
| `XBS_FRAME` | 有帧缓冲 | 玻璃背景 + 居中日志流 + 顶部进度 |

两者共用同一套事件模型，只是渲染方式不同。

## 3. 视觉规范（Liquid Glass，见 spec/13）

```
┌──────────────────────────────────────────────┐
│                                              │
│              X I N U X                       │   ← 品牌字，渐显
│         正 在 启 动 系 统                     │
│                                              │
│  ┌────────────────────────────────────────┐  │
│  │ ✓ 硬件抽象层初始化                     │  │   ← 玻璃面板（radius_md）
│  │ ✓ 内存管理：4096 页可用                │  │
│  │ ✓ 中断控制器就绪                       │  │
│  │ ⟳ 校验启动清单 ……                     │  │   ← 旋转符号表示进行中
│  │                                        │  │
│  └────────────────────────────────────────┘  │
│                                              │
│  ▓▓▓▓▓▓▓▓▓▓░░░░░░░░░░░░  47%                │   ← 细进度条
│                                              │
└──────────────────────────────────────────────┘
```

### 3.1 设计令牌

| 令牌 | 值 | 说明 |
|---|---|---|
| `splash_bg` | `#0E1220 → #1B2440` 对角渐变 | 深色底，与玻璃形成对比 |
| `splash_panel_alpha` | 0.18 | 日志面板玻璃不透明度 |
| `splash_radius` | 22 px | = `glass_radius_md` |
| `splash_line_height` | 26 px | 日志行高 |
| `splash_max_lines` | 9 | 可见日志行数，超出滚动 |
| `splash_fade_ms` | 180 | 每行淡入时长 |
| `splash_spin_ms` | 800 | 进行中图标旋转周期 |
| `splash_bar_h` | 3 px | 进度条高度 |
| `color_ok` | `#4ADE80` | 成功 ✓ |
| `color_run` | `#60A5FA` | 进行中 ⟳ |
| `color_warn` | `#FBBF24` | 警告 ⚠ |
| `color_fail` | `#F87171` | 失败 ✗ |

### 3.2 动效规则
1. 每行**淡入 + 上移 8px**（`fluid_curve`，见 XUI）。
2. 完成的行把 ⟳ 换成 ✓，颜色从蓝过渡到绿（120 ms）。
3. 进度条按**真实完成项数**推进，不平滑插值造假。
4. 全部完成时：面板淡出 300 ms → 切换到桌面（或 OOBE）。
5. **无障碍**：`reduce_motion` 时不淡入不旋转，只做文字替换；高对比度时背景改为纯黑。

## 4. 自检项（与内核启动链一一对应）

| # | 事件键 | 中文文案 | 对应模块 |
|---|---|---|---|
| 1 | `boot.hal` | 硬件抽象层初始化 | XHAL |
| 2 | `boot.cpu` | CPU 与定时器就绪 | XHAL/XINT |
| 3 | `boot.mem` | 内存管理：%llu 页可用 | XMM |
| 4 | `boot.irq` | 中断与异常向量装载 | XINT |
| 5 | `boot.domain` | 安全域建立 | XPM/AB |
| 6 | `boot.ledger` | 加密状态账本接管 | AB-SSL |
| 7 | `boot.caps` | 能力与访问控制就绪 | XAC/XHANDLE |
| 8 | `boot.ipc` | 进程间通信就绪 | XIPC |
| 9 | `boot.syscall` | 系统调用入口就绪 | XSC |
| 10 | `boot.fs` | 文件系统挂载 | XVFS |
| 11 | `boot.drivers` | 设备驱动绑定 %u 个 | XDK |
| 12 | `boot.net` | 网络栈就绪 | XNS |
| 13 | `boot.sandbox` | 沙箱服务就绪 | XOS |
| 14 | `boot.lang` | 语言与本地化：%s | XL10N |
| 15 | `boot.terms` | 法律条款校验 | XLEGAL |
| 16 | `boot.manifest` | 校验启动清单 | XLBV |
| 17 | `boot.selftest` | 子系统联合自检 %u 项 | XTest |
| 18 | `boot.ready` | 正在进入桌面 | — |

## 5. 接口（冻结）

```c
typedef enum {
    XBS_STATUS_RUN = 0,   /* 进行中 */
    XBS_STATUS_OK,        /* 成功 */
    XBS_STATUS_WARN,      /* 警告（可继续） */
    XBS_STATUS_FAIL,      /* 失败（必须停下显示） */
} xbs_status_t;

xstatus_t xbs_init(xbs_backend_t backend);          /* TEXT | FRAME | AUTO */
xstatus_t xbs_begin(const char *key, const char *fmt, ...);   /* 标记进行中 */
xstatus_t xbs_finish(const char *key, xbs_status_t st, const char *detail);
xstatus_t xbs_total(u32 count);                     /* 总项数，用于进度计算 */
u32       xbs_progress_pct(void);
u32       xbs_line_count(void);
const char *xbs_line_text(u32 idx);
xbs_status_t xbs_line_status(u32 idx);
bool_t    xbs_failed(void);                         /* 是否有失败项 */
xstatus_t xbs_complete(void);                       /* 全部完成 → 收尾动画 */
```

## 6. 不变量
1. 每个 `xbs_begin(key)` 必须有对应的 `xbs_finish(key)`，缺失按未完成处理。
2. 同一 key 不得出现两次（防止重复计数导致进度造假）。
3. `xbs_progress_pct()` 只能单调不减。
4. 出现 `XBS_STATUS_FAIL` 时 `xbs_failed()` 为真，且**不得**继续推进到「进入桌面」。
5. 后端不可用时自动降级为 `XBS_TEXT`，不得静默无输出。

## 7. 测试点
- 全部项成功 → 进度 100%，`xbs_failed()` 为假。
- 某项失败 → `xbs_failed()` 为真，进度停在失败点。
- 重复 key → `XE_EXIST`，行数不变。
- 未 finish 的项 → 进度不计入。
- 超过 `splash_max_lines` → 只保留最近 N 行（滚动语义）。
- 文本后端每行格式：`[✓] 文案`，状态标记与颜色映射一致。

## 8. 与其他子系统的契约
- 内核在 `main()` 的每个 init 阶段调用 `xbs_begin/finish`。
- 语言文案走 XL10N（中文基准），`detail` 参数由调用方提供（如页数、驱动数）。
- 失败时：若为可选模块（DK 驱动）→ `WARN` 继续；若是核心信任相关 → `FAIL` 并转 XRE。
