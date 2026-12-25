# G2 Xinux Memory Manager (XMM)

## 1. 目标
把 `xboot_params_t` 的物理内存图变成内核可分配的资源，并为后续 XPM/XOS/XFS 提供
统一的页与堆接口。**本阶段只做最小可验证闭环，不做 NUMA、不做大页合并。**

## 2. 外部接口（冻结）
```c
/* 初始化：消费引导器内存图，建立可分配页池 */
xstatus_t xmm_init(const xboot_params_t *bp);

/* 物理页 */
xaddr_t   xmm_alloc_pages(u32 order);        /* order 0..XMM_MAX_ORDER */
void      xmm_free_pages(xaddr_t pa, u32 order);
u64       xmm_free_page_count(void);
u64       xmm_total_page_count(void);

/* 内核堆（slab 之前的 bump + 链表回收） */
void     *xmm_kmalloc(usize size);
void     *xmm_kzalloc(usize size);
void      xmm_kfree(void *p);

/* 用户页面：带域标签（G7 起强制履约） */
xaddr_t   xmm_alloc_user_pages(xdomain_id_t domain, u32 order);
xstatus_t xmm_free_user_pages(xdomain_id_t domain, xaddr_t pa, u32 order);
```
> 冻结原因：XPM/XIPC/XOS/XFS 全部依赖这 8 个符号；后续 BE（Buddy → Slab → 页回收）
> 只允许在实现内部演进，函数签名不变。

## 3. 不变量
1. **内核镜像区、引导器可回收区、MMIO 区永不进入空闲链。**
2. `xmm_free_pages` 必须拒绝：非页对齐、超出物理内存、野指针、重复释放。
3. 域配额：`xdomain_t.quota_pages/used_pages` 与真实分配必须一致；
   超额返回 `XE_QUOTA` 且不改变状态。
4. 任何失败路径不得留下"已扣减但未分配"的配额（无泄漏计数）。
5. 顺序（order）释放必须带回原 order，不合并也无悬空。

## 4. 数据结构
- `free_area[order]`：每级一条空闲链（页头存于页首 16 字节）。
- `xmm_region`：由 boot mmap 过滤后的 RAM 区，区内的页按 order 归链。
- 位图 `page_used`：快速检测重复释放 / 野释放。

## 5. 状态机
```
UNINIT --init--> READY --可重复调用 alloc/free--> READY
       \--失败--> PANIC（内核无法建立内存管理时安全停机）
```

## 6. 错误模型
| 场景 | 返回 |
|---|---|
| 未初始化 | `XE_STATE` |
| 空闲页不足 | `XE_NOMEM` |
| order 越界 | `XE_RANGE` |
| 域配额耗尽 | `XE_QUOTA` |
| 野/重复释放 | `XE_INVAL` |

## 7. 测试点（主机侧，`tools/unit.sh` 必跑）
- 分配/释放单页往返；连续 1000 次分配无泄漏（free count 复原）。
- order 0..MAX 各一轮；order 越界拒绝。
- 重复释放 → `XE_INVAL`；非对齐地址释放 → `XE_INVAL`。
- 域配额：超配额返回 `XE_QUOTA`，`used_pages` 不变。
- kmalloc 0 字节、超大值、对齐要求。
- 压力：交替 alloc/free 5000 次，空闲页计数守恒。

## 8. 与其他子系统的契约
- XRS 读 `xmm_free_page_count()` 做压力决策。
- XOS 用 `xmm_alloc_user_pages` 保证沙箱页带 domain 标签，AshWatch 据此核查残留。
- XFS 缓存走 `xmm_alloc_pages`，不使用内核堆做块缓存。

## 9. 未决项
- 页大小策略（是否支持 16K）。
- 回收与换出（当前不做）。
- NUMA / memory hotplug。
