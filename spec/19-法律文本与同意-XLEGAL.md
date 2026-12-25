# 法律文本与同意流程（XLEGAL）

## 1. 定位
首次开机（OOBE）中必须展示并取得**明确同意**的两份文本：

1. **《Xinux 使用条款》**（Terms of Use）
2. **《Xinux 隐私声明》**（Privacy Statement）

两份文本中文为基准（见 spec/11），其他语言为译本；**冲突时以中文为准**。

## 2. 展示位置与交互（冻结）

| 步骤 | 内容 |
|---|---|
| `welcome` | 大标题「欢迎您使用 X OS！」+ 副标题「开始之前，请先完成几项设置」+ [开始] |
| `license` | 分页标签：[使用条款] [隐私声明]；正文可滚动；底部复选框「我已阅读并同意上述条款与隐私声明」；未勾选时[下一步]置灰 |

- 文本必须**完整可滚动查看**，不得折叠关键条款。
- 不接受则无法继续（`xoobe_next` 返回 `XE_PERM`），且不会写入任何用户数据。
- 同意记录：`(locale, text_version, digest, timestamp)` 写入 AB-SSL 与设备本地配置。

## 3. 隐私声明的核心承诺（工程可验证项）

| 承诺 | 对应实现 |
|---|---|
| 默认不收集任何遥测 | 遥测开关默认关闭，关闭时不产生任何外发请求 |
| 不上传文件内容 | 无云端同步功能；浏览器数据留在本机 |
| 网络访问需授权 | XNS 默认策略为 0（spec/16） |
| 权限随时可撤回 | XAC 能力可撤销，撤销即时生效（spec/08） |
| 诊断数据由用户主动导出 | 无后台上报通道，导出需用户点击 |
| 加密密钥不离开设备 | XKMS 主密钥不出安全区（G14/XCA） |

> 以上承诺必须在代码里能指出对应模块；**写不出实现的承诺不允许出现在文本中**。

## 4. 数据结构与接口（冻结）

```c
typedef struct {
    u32  text_version;      /* 文本版本号，随内容变更递增 */
    const char *locale;
    const char *terms;      /* UTF-8 正文 */
    const char *privacy;
    u8   digest[16];        /* 正文摘要，用于证明"同意的是这一版" */
} xlegal_doc_t;

xstatus_t   xlegal_init(void);
const xlegal_doc_t *xlegal_get(const char *locale);   /* 回落中文 */
xstatus_t   xlegal_accept(void);                       /* 记录同意 */
bool_t      xlegal_accepted(void);
u32         xlegal_accepted_version(void);
xstatus_t   xlegal_revoke(void);
```

## 5. 不变量
1. 同意的对象是 `(text_version + digest)`；文本变更后旧同意**自动失效**，需重新同意。
2. 未同意状态不得进入 `user` 步骤。
3. 撤销同意后，涉及个性化与遥测的功能立即停止（当前均为关闭状态）。
4. 文本正文在系统内以只读方式存放，运行期不可修改。

## 6. 测试点
- 默认未同意。
- 同意后 `xlegal_accepted()==1` 且版本号正确。
- 文本版本升级 → 旧同意失效，回到需重新同意。
- 撤销同意 → 状态归零。
- 缺失语言 → 回落中文，不返回空正文。
