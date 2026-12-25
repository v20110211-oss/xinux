/* XDK —— 驱动框架（冻结接口，见 spec/14） */
#ifndef XINUX_XDK_H
#define XINUX_XDK_H
#include <xinux/types.h>
#include <xinux/error.h>

#define XDK_API_VERSION 1
#define XDK_MAX_DRIVERS 32
#define XDK_ERR_LEN 96

#define XDK_BUS_PLATFORM 0
#define XDK_BUS_PCI      1
#define XDK_BUS_USB      2

typedef struct xdk_driver xdk_driver_t;

typedef struct {
    u32 api_version;
    const char *name;
    u32 trust;                        /* 0=内置 1=签名模块 2=用户态宿主 */
    u32 bus;
    u32 vendor;
    u32 dev_id;
    xstatus_t (*probe)(xdk_driver_t *d);
    xstatus_t (*bind)(xdk_driver_t *d);
    xstatus_t (*unbind)(xdk_driver_t *d);
    xstatus_t (*shutdown)(xdk_driver_t *d);
} xdk_ops_t;

struct xdk_driver {
    const xdk_ops_t *ops;
    u32 state;          /* 0=注册 1=已绑定 2=失败 3=降级 */
    u32 err;
    char err_msg[XDK_ERR_LEN];
};

/* 按名字查找已注册驱动（诊断与卸载用） */
xdk_driver_t *xdk_find(const char *name);

xstatus_t  xdk_init(void);
xstatus_t  xdk_register(const xdk_ops_t *ops, xdk_driver_t **out);
xstatus_t  xdk_unregister(xdk_driver_t *d);
xstatus_t  xdk_load_all(void);
u32        xdk_bound_count(void);
u32        xdk_failed_count(void);
u32        xdk_count(void);
const char *xdk_last_error(void);
const char *xdk_name(u32 idx);
u32        xdk_state(u32 idx);

#endif
