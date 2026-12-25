# G2b Buddy 分配器（替换位图页池）

## 1. 为什么换
位图页池只能做「线性扫描找连续块」，复杂度 O(n)，且在碎片化后分配成功率低。
Linux 用 buddy（伙伴）系统才撑得起长时间运行。XMM 的**外部接口已冻结**，此处只换实现。

## 2. 算法
1. 空闲内存按 2^order 切成块，`free_area[order]` 各一条空闲链。
2. 分配 order 为 k：找 `free_area[k..MAX]` 第一个非空级别取块，逐级二分下放。
3. 释放：放回 `free_area[k]`，若伙伴块也空闲则合并到 k+1，循环至不能合并。
4. 伙伴地址：`buddy = addr ^ (PAGE_SIZE << order)`。

## 3. 不变量
1. 每块在且只在它所属 order 的链上出现一次（`in_list` 标记防重复）。
2. 合并只发生在**同 order、同区域**的两个块之间。
3. 空闲页总数与各链之和必须恒等（`xmm_free_page_count()` 可交叉校验）。
4. 释放非对齐地址 / 野地址 / 重复释放 → `XE_INVAL`，不破坏链。

## 4. 复杂度
| 操作 | 位图池 | buddy |
|---|---|---|
| alloc | O(n) 扫描 | O(1) ~ O(MAX_ORDER) 查链 |
| free | O(1) | O(MAX_ORDER) 合并 |
| 碎片抗性 | 差 | 高（自然合并） |

## 5. 与既有接口的关系
`xmm_alloc_pages/free_pages/alloc_user_pages/free_user_pages` 签名不变；
域配额逻辑保留在 buddy 之上。

## 6. 测试点
- 反复 alloc/free 后空闲页计数守恒。
- 分配 order=3 后释放，再分配 order=4 能成功（说明发生了合并）。
- 交错分配 64 个 order=0 后全部释放 → 空闲计数回到初始值。
- 野释放、重复释放、非对齐释放都被拒绝且不改变计数。
- 域配额：超配额不分配、不扣减。
