/* XNET —— 网络协议栈（冻结接口，见 spec/28）
 *
 * 分层：Ethernet → ARP → IPv4 → ICMP/UDP
 * 约定：协议头字段一律按网络序解析，禁止直接结构体强转。
 */
#ifndef XINUX_XNET_H
#define XINUX_XNET_H
#include <xinux/types.h>
#include <xinux/error.h>

#define XNET_MTU          1500
#define XNET_MAC_LEN      6
#define XNET_ARP_CACHE    16
#define XNET_UDP_MAX      16
#define XNET_MAX_PAYLOAD  1472      /* MTU - IPv4(20) - UDP(8) */

#define ETH_TYPE_IPV4     0x0800
#define ETH_TYPE_ARP      0x0806

#define IP_PROTO_ICMP     1
#define IP_PROTO_UDP      17

/* 大端存取（网络序），避免依赖 htons 宏 */
u16 be16_read(const u8 *p);
u32 be32_read(const u8 *p);
void be16_write(u8 *p, u16 v);
void be32_write(u8 *p, u32 v);

/* 校验和 */
u16 xnet_checksum(const u8 *data, u32 len);
u16 xnet_checksum_pseudo(u32 src, u32 dst, u8 proto, u16 len,
                         const u8 *data, u32 datalen);

/* 网卡 */
typedef struct {
    u8   mac[XNET_MAC_LEN];
    u32  mtu;
    xstatus_t (*transmit)(void *ctx, const u8 *frame, u32 len);
    void *ctx;
} xnetdev_t;

typedef struct {
    u64 rx_frames, tx_frames;
    u64 rx_dropped, tx_dropped;
    u64 bad_checksum;
    u64 arp_hits, arp_misses;
    u64 icmp_echo;
    u64 udp_in, udp_out;
} xnet_stats_t;

xstatus_t xnet_init(void);
xstatus_t xnet_register(const xnetdev_t *dev);
xstatus_t xnet_set_ip(u32 ip_be, u32 mask_be, u32 gw_be);
u32       xnet_local_ip(void);
const u8 *xnet_local_mac(void);
xstatus_t xnet_input(const u8 *frame, u32 len);
const xnet_stats_t *xnet_stats(void);

/* ARP */
xstatus_t xarp_resolve(u32 ip_be, u8 mac_out[XNET_MAC_LEN]);
u32       xarp_cache_count(void);
xstatus_t xarp_announce(void);

/* UDP */
typedef xstatus_t (*xudp_recv_fn)(u32 src_ip, u16 src_port,
                                  const u8 *data, u32 len, void *arg);
xstatus_t xudp_bind(u16 port, xudp_recv_fn cb, void *arg);
xstatus_t xudp_unbind(u16 port);
xstatus_t xudp_send(u32 dst_ip, u16 dst_port, u16 src_port,
                    const u8 *data, u32 len);

/* ICMP：主动发一个 echo 请求（测试与诊断用） */
xstatus_t xicmp_echo(u32 dst_ip, u16 id, u16 seq, const u8 *payload, u32 len);

#endif
