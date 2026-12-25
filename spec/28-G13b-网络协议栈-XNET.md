# G13b 网络协议栈（XNET）

## 1. 目标
从"只有权限骨架"做到**能 ping 通、能收发 UDP**。这是网络可用的最低标准。

分层（自下而上）：
```
应用 / socket
     ↓
UDP / ICMP          ← 本阶段实现
     ↓
IPv4（含校验和、分片重组留待迭代）
     ↓
ARP（地址解析）
     ↓
Ethernet II         ← 本阶段实现
     ↓
XNS 网卡驱动接口（virtio-net）
```

## 2. 关键设计决定

### 2.1 字节序处理
网络字节序 = 大端。明确约定：
- **协议头字段一律按网络序解析/构造**，用 `be16/be32` 类型 + 存取函数，不靠 `htons` 宏散落各处。
- 协议栈内部计算（长度、索引）用主机序。
- **禁止**直接对网络头做结构体强转读字段：结构体打包在不同架构上对齐不同，必须先拷到 `u8 buf[]` 再逐字段解析。

### 2.2 缓冲区模型
```c
typedef struct {
    u8  *data;       /* 有效载荷起点 */
    u32  len;        /* 有效长度 */
    u32  cap;        /* 缓冲区总容量 */
    u32  headroom;   /* 向下扩展空间（加协议头用） */
} pkt_t;
```
各层**向下加头不搬迁数据**：`headroom` 预留，`prepend()` 只挪指针。

### 2.3 校验和
IPv4 首部校验和、ICMP 校验和、UDP 伪首部校验和都必须实现。
**校验和错误的包必须静默丢弃**，不能"尽力处理"——这既是协议要求，也是安全边界。

## 3. 协议实现要点

### 3.1 Ethernet II
```
| dst(6) | src(6) | type(2) |
type: 0x0800=IPv4, 0x0806=ARP
最小帧 60 字节（不含 FCS），不足需填充。
```

### 3.2 ARP
- 请求：`who-has <target-ip> tell <sender-ip>`
- 应答：`is-at <mac>`
- 缓存表：IP → MAC，带老化时间（本阶段用固定表 16 项，LRU 替换）
- **未知 IP 时：缓存请求，发出 ARP 请求，收到应答后重发**（重发队列）

### 3.3 IPv4
- 校验和：首部 16 位反码求和
- **TTL 递减**，到 0 丢弃（防止环路）
- 本阶段：不分片（DF 位置 1），不重组
- 目的地址判定：本机 IP / 广播 / 其他（转本地网段直连，默认路由留待迭代）

### 3.4 ICMP
- 只实现 Echo Request/Reply（ping）
- 回包时 `type=0`，重算校验和
- 其他类型：记录统计后丢弃

### 3.5 UDP
- 伪首部校验和（源 IP、目的 IP、0、协议号、长度）
- 校验和为 0 表示发送方未计算——**IPv4 下允许**，接收时放行
- 端口分发：查绑定表，未命中回 ICMP port unreachable

## 4. 接口（冻结）

```c
/* 网卡注册 */
typedef struct {
    u8   mac[6];
    u32  mtu;
    xstatus_t (*transmit)(void *ctx, const u8 *frame, u32 len);
    void *ctx;
} xnetdev_t;

xstatus_t xnet_register(const xnetdev_t *dev);
xstatus_t xnet_set_ip(u32 ip_be, u32 mask_be, u32 gw_be);

/* 收包入口：由驱动在收到帧时调用 */
xstatus_t xnet_input(const u8 *frame, u32 len);

/* UDP socket */
xstatus_t xudp_bind(u16 port, xstatus_t (*recv_cb)(u32 src_ip, u16 src_port,
                                                    const u8 *data, u32 len, void *arg),
                    void *arg);
xstatus_t xudp_unbind(u16 port);
xstatus_t xudp_send(u32 dst_ip, u16 dst_port, u16 src_port,
                    const u8 *data, u32 len);

/* ARP */
xstatus_t xarp_resolve(u32 ip_be, u8 mac_out[6]);
u32       xarp_cache_count(void);

/* 统计 */
typedef struct {
    u64 rx_frames, tx_frames;
    u64 rx_dropped, tx_dropped;
    u64 bad_checksum;
    u64 arp_hits, arp_misses;
    u64 icmp_echo;
    u64 udp_in, udp_out;
} xnet_stats_t;
const xnet_stats_t *xnet_stats(void);
```

## 5. 不变量
1. **校验和错误一律丢弃**，并计入 `bad_checksum`。
2. 帧长超过 MTU 从发送侧拒绝（`XE_NOSPC`），不依赖下层分片。
3. 端口未绑定 → ICMP port unreachable（不静默丢弃）。
4. TTL 到 0 → 丢弃并计入统计。
5. 协议栈**不直接访问网卡寄存器**，只经 `xnetdev_t`。

## 6. 测试点（主机侧，无需真网卡）
- 构造合法的 ICMP Echo 帧 → 收到 Echo Reply，校验和正确。
- 篡改 1 位 → `bad_checksum` 计数增加，无回包。
- ARP 请求 → 返回本机 MAC。
- UDP 发送 → 在 loopback 网卡上收到完整载荷。
- 未绑定端口 → 产生 ICMP unreachable。
- TTL=0 → 丢弃。
- 超 MTU → `XE_NOSPC`。
