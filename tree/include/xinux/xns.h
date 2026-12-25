/* XNS —— 网络体系（冻结接口，见 spec/16）
 *
 * 本阶段只实现"权限与生命周期"骨架：套接字状态机、端口占用、域权限。
 * 真实协议栈（IP/TCP/UDP/DNS）在接入网卡驱动后填充，接口保持不变。
 */
#ifndef XINUX_XNS_H
#define XINUX_XNS_H
#include <xinux/types.h>
#include <xinux/error.h>
#include <xinux/domains.h>

#define XNS_ALLOW_LOOPBACK 0x01
#define XNS_ALLOW_OUT      0x02
#define XNS_ALLOW_IN       0x04
#define XNS_ALLOW_RAW      0x08

#define XNS_PROTO_TCP 1
#define XNS_PROTO_UDP 2
#define XNS_PROTO_RAW 3

#define XNS_MAX_SOCKS 64
#define XNS_MAX_PORTS 32

#define XNS_CLOSED 0
#define XNS_BOUND  1
#define XNS_LISTEN 2
#define XNS_CONN   3

typedef struct {
    u32 id;
    u32 domain;
    u8  proto;
    u8  state;
    u16 port;
    u8  live;
    u8  _pad[3];
} xsock_t;

xstatus_t xns_init(void);
xstatus_t xns_domain_policy(xdomain_id_t d, u32 allow_mask);
u32       xns_domain_mask(xdomain_id_t d);
xstatus_t xns_socket(xdomain_id_t d, u8 proto, xsock_t **out);
xstatus_t xns_bind(xsock_t *s, u16 port);
xstatus_t xns_listen(xsock_t *s, u32 backlog);
xstatus_t xns_connect(xsock_t *s, const u8 *addr, u16 addrlen, u16 port);
xstatus_t xns_close(xsock_t *s);
u32       xns_alive_count(void);

#endif
