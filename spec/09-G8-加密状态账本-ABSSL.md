# G8 加密状态账本与仲裁（AB-SSL）

## 1. 目标
把"域状态"写成可验证的账本：进程身份、私有内存摘要、能力、策略版本。
账本用于**交叉核验**，而不是代替内核状态。

## 2. 外部接口（冻结）

```c
xstatus_t xssl_init(void);                       /* 接管早期缓冲 */
xstatus_t xssl_record(xssl_event_t ev, u64 a0, u64 a1);
xstatus_t xssl_record_ex(xssl_event_t ev, const u8 *blob, u32 len);
xstatus_t xssl_verify(u32 from_seq, u32 to_seq);
u32       xssl_seq(void);
u32       xssl_pending_count(void);
xstatus_t xssl_anchor(void);                     /* 写入可信 checkpoint */
xstatus_t xssl_check_rollback(u32 claimed_seq);
```

## 3. 记录格式（每条固定 48 字节 + 可选 blob）

| 字段 | 长度 | 说明 |
|---|---|---|
| seq | 4 | 单调递增序号 |
| event | 2 | `XSSL_EV_*` |
| arg0/arg1 | 8+8 | 事件参数（语义由事件定义） |
| domain | 2 | 所属域 |
| prev_digest | 16 | 上一条记录的摘要前缀（哈希链） |
| digest | 16 | 本条摘要（SHA-384 截断），计算输入 = 全部字段 + blob |
| ts_tick | 8 | 记账时刻（单调） |

> 摘要用 SHA-384 截断到 16 字节仅用于**链完整性**，正式签名由 XCA（G14）完成；
> 不得把 16 字节当作签名强度声明。

## 4. 不变量
1. **hash 链**：`prev_digest` 必须等于上一条的 `digest`；断链即 `XE_INTEGRITY`。
2. **序号单调**：seq 不得重复、不得回退。
3. **早期缓冲不丢弃**：AB-SSL 未就绪前的记录在接管时逐条纳入，且标记来源。
   若缓冲本身不可验证，标记"审计不完整"，**不得伪造完整状态**。
4. **防回滚**：checkpoint 记录 `(seq, digest)`，claimed_seq 小于 checkpoint 即拒绝。
5. 账本只提供"发现篡改"的能力，不阻止物理层回滚整体替换——需硬件锚点配合。

## 5. 仲裁流程
```
内核状态采集器（可信） ─┐
当前进程/内存/能力表  ─┼→ 交叉核验 → 一致? → 正常
AB-SSL 账本           ─┘            不一致 → 生成证据 → xab_apply()
```

## 6. 错误模型
| 场景 | 返回 |
|---|---|
| 链断裂 | `XE_INTEGRITY` |
| 序号回退 | `XE_INTEGRITY` |
| 账本区满 | `XE_NOSPC` |
| 未初始化记账 | `XE_STATE` |
| 早期缓冲不可验证 | 返回 `XOK` 但标记 `incomplete=1` |

## 7. 测试点（主机侧）
- 连续写入 N 条，`xssl_verify(0, N-1)` 通过。
- 手工篡改第 k 条 → verify 从 k 起失败。
- 删除中间一条 → 链断，`XE_INTEGRITY`。
- 序号回绕/回滚被拒。
- 早期缓冲并入后 `pending_count` 归零且 seq 连续。
- checkpoint 防回滚：claimed_seq < anchor 被拒。

## 8. 与其他子系统的契约
- 所有 `xssl_record` 调用点必须在事件**完成后**记录，不得预先记录。
- AshWatch 用 `xssl` 的 seq 与内核计数对比，作为残留证据。
