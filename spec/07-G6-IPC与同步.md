# G6 进程间通信与同步原语（XIPC）

## 1. 目标
提供域内与跨域的唯一通信通道，并提供内核同步原语。
**跨域通信必须过 XAC 与 AB，域内通信也不得绕过能力要求。**

## 2. 外部接口（冻结）

```c
/* 端点（单向消息队列） */
typedef struct xchan xchan_t;
xstatus_t xipc_init(void);
xstatus_t xipc_create(xdomain_id_t owner, u32 depth, xchan_t **out);
xstatus_t xipc_destroy(xchan_t *c);
/* 句柄：把端点导出给另一个域，必须显式授权 */
xstatus_t xipc_export(xchan_t *c, xdomain_id_t to, u32 *handle_out);
xchan_t  *xipc_import(xdomain_id_t from, u32 handle);

xstatus_t xipc_send(xchan_t *c, u64 tag, const void *data, u32 len, u32 timeout_ms);
xstatus_t xipc_recv(xchan_t *c, u64 *tag, void *buf, u32 *len, u32 timeout_ms);

/* 同步原语 */
typedef struct { u32 locked; u32 owner; } xmutex_t;
xstatus_t xlock_init(xmutex_t *m);
xstatus_t xlock_lock(xmutex_t *m, u32 timeout_ms);
xstatus_t xlock_unlock(xmutex_t *m);
```

## 3. 消息与容量
- 单条消息负载上限 `XIPC_MAX_PAYLOAD = 1024` 字节。
- 队列深度由创建者指定（1..64），超出深度时发送方按 `timeout_ms` 阻塞或返回 `XE_AGAIN`。
- 消息 `tag` 由发送方定义，接收方据此分派；内核不解释 tag。

## 4. 不变量
1. **句柄不跨域传递能力本身**：`xipc_import` 只授予"可向该端点发送/接收"的窄权，
   且端点销毁后所有已导入句柄立即失效（返回 `XE_NOENT`）。
2. 消息接收即从队列摘除；不接受"读后标记"式的双读者模型。
3. 跨域导出必须走 `xdomain_shared()` 判定，未共享域返回 `XE_PERM`。
4. 端点归属域销毁时，其端点全部销毁，所有句柄失效。
5. 加锁顺序：不允许在持有 XAC 内部锁时调用 XIPC（避免死锁），由调用方保证。

## 5. 超时语义
| 参数 | 含义 |
|---|---|
| `timeout_ms = 0` | 不阻塞，立即返回 `XE_AGAIN` |
| `timeout_ms > 0` | 最多阻塞 N 毫秒，期满 `XE_TIMEDOUT` |
| `timeout_ms = (u32)-1` | 无限等待（仅内核线程允许） |

阻塞通过 `xrs_block_current()` 实现，唤醒由发送/接收配对方完成。

## 6. 错误模型
| 场景 | 返回 |
|---|---|
| 端点已销毁 | `XE_NOENT` |
| 队列满 | `XE_AGAIN` |
| 负载超长 | `XE_INVAL` |
| 跨域未授权 | `XE_PERM` |
| 句柄不属于该域 | `XE_PERM` |
| 重复加锁同一线程 | `XE_BUSY` |

## 7. 测试点（主机侧）
- 创建/销毁端点，句柄失效语义。
- 满载：深度 N 后第 N+1 次发送返回 `XE_AGAIN`；接收一条后可再发。
- 超长负载拒绝；零长度负载允许（纯信号）。
- 跨域导出：未共享拒绝，共享后成功，撤销共享后新导出拒绝。
- 端点销毁 → 已导入句柄 `XE_NOENT`。
- 互斥：加锁、重复加锁 `XE_BUSY`、解锁、非持有者解锁 `XE_PERM`。

## 8. 与其他子系统的契约
- XSC 在 `XSC_IPC_BASE` 段导出 `send/recv`；能力检查在 XSC 层完成。
- XOS 的沙箱与外界的唯一通道就是 XIPC 端点，AshWatch 核查残留端点。
- XFS 不通过 XIPC 传输大块数据，改用共享内存区（G9）。
