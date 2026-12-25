# 首次开机设置（XINUX-OOBE）

## 1. 定位
Xinux 的首次开机向导（Out-Of-Box Experience），交互参照 Windows 初始设置：
**单列居中、每屏一个决定、大标题 + 说明 + 主按钮、右下角"下一步"**，
但视觉采用本系统的 Liquid Glass 材质（见 spec/13）。

**语言页是第一屏且预选中简体中文**（见 spec/11：中文为默认语言）。

## 2. 步骤序列（冻结顺序）

| # | 步骤 key | 界面 | 是否可跳过 |
|---|---|---|---|
| 1 | `welcome` | 品牌页 + 开始 | 否 |
| 2 | `language` | 语言与地区选择（默认简体中文） | 否 |
| 3 | `keyboard` | 键盘/输入法布局（默认中文拼音 + 美式布局） | 是 |
| 4 | `network` | 连接网络（有线/Wi-Fi，可选离线） | 是 |
| 5 | `license` | 使用条款与隐私声明，需明确同意 | 否 |
| 6 | `user` | 创建本机账户（用户名/显示名/凭证） | 否 |
| 7 | `security` | 启动验证与解锁策略（对应 XBA 三类解锁状态） | 否 |
| 8 | `disk` | 安装目标与分区确认（**二次确认擦除**） | 否 |
| 9 | `progress` | 安装进度（分区→写镜像→装 XRE→写清单→LBV 全量校验） | 否 |
| 10 | `finish` | 完成与重启 | 否 |

## 3. 状态机（冻结）

```
NEW → WELCOME → LANGUAGE → KEYBOARD → NETWORK → LICENSE
    → USER → SECURITY → DISK → INSTALLING → FINISHED → (reboot into desktop)
                              ↑      |
                              └ 失败 ┘ → ERROR → 可重试 / 转 XRE
```

- **只能前进或明确回退**到"允许回退"的步骤（`welcome..security`）。
  一旦进入 `INSTALLING`，不回退，只能"中止 → 进入 XRE"。
- 每步结果写入 OOBE 状态记录，供断电续做（见 §6）。
- `language` 一经确认即生效于后续所有界面（即时切换，无需重启）。

## 4. 语言选择页的交互要求

1. 顶部大标题：「选择你的语言」；副标题：当前默认「简体中文」。
2. 列表项：语言名用**该语言自己的写法**（简体中文 / English / 日本語 / 한국어 …），
   右侧显示地区与键盘布局摘要。
3. 选择后立即用该语言重绘本页标题与按钮（预览效果）。
4. 底部：[下一步] 主按钮 + [跳过语言设置] 次按钮（不出现，默认必须有选择）。
5. 若未来语言包未安装：该项仍显示，但标记"需联网下载"；离线时置灰并给出中文说明。

## 5. 数据模型

```c
typedef enum {
    XOOBE_STEP_WELCOME = 0, XOOBE_STEP_LANGUAGE, XOOBE_STEP_KEYBOARD,
    XOOBE_STEP_NETWORK, XOOBE_STEP_LICENSE, XOOBE_STEP_USER,
    XOOBE_STEP_SECURITY, XOOBE_STEP_DISK, XOOBE_STEP_INSTALLING,
    XOOBE_STEP_FINISHED, XOOBE_STEP_ERROR, XOOBE_STEP_MAX
} xoobe_step_t;

typedef struct {
    xoobe_step_t step;
    char locale[32];       /* 默认 "zh-Hans-CN" */
    char keyboard[32];
    char timezone[48];
    bool license_accepted;
    char username[64];
    u8   user_secret_hash[32];   /* 仅保存派生值，不保存明文 */
    u8   unlock_mode;            /* 0=LOCKED 1=TEMP 2=PERMANENT */
    u64  target_disk_bytes;
    u8   progress_pct;
} xoobe_state_t;

xstatus_t xoobe_init(void);
xoobe_state_t *xoobe_state(void);
xstatus_t xoobe_next(void);
xstatus_t xoobe_back(void);
xstatus_t xoobe_set_locale(const char *locale);
xstatus_t xoobe_fail(const char *reason_key);
bool_t    xoobe_can_skip(xoobe_step_t s);
```

## 6. 断点续做
- 每步完成后把 `xoobe_state_t` 写入固定的只读区外的小分区（或 NVRAM 区），
  带 CRC；损坏则从头开始，**不静默跳步**。
- 进入 `INSTALLING` 后中断：重启进入 OOBE 并从 `DISK` 检查进度，提供"继续/重新开始"。

## 7. 安全要求
1. 用户密码只保存派生值（记忆硬度的 KDF 结果），永不记录明文、不回显。
2. `license` 未接受不得进入 `user`。
3. `disk` 擦除必须二次确认，文案必须说明不可撤销。
4. 安装完成后必须执行全量 LBV 验证，失败进入 XRE，不能标记"安装成功"。

## 8. 测试点
- 顺序推进：10 步全部可达，非法跳步返回 `XE_STATE`。
- 默认语言为 `zh-Hans-CN`。
- `license` 未接受时 `next()` 被拒。
- `INSTALLING` 阶段调用 `back()` 被拒。
- 可跳过步骤：`keyboard`/`network` 可跳，其余不可。
- 状态序列化/反序列化往返一致（含 CRC 校验失败回退）。

## 9. 与桌面视觉的关系
OOBE 使用同一套玻璃令牌，但**降低模糊层级**（安装环境 GPU 可能未知），
默认走 `GlassQuality::LowPower`，检测到可用 GPU 后升级为 `Full`。
