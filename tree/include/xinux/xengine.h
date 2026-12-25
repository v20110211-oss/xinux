/* XENGINE —— 浏览器引擎接口（冻结接口，见 spec/18） */
#ifndef XINUX_XENGINE_H
#define XINUX_XENGINE_H
#include <xinux/types.h>
#include <xinux/error.h>
#include <xinux/xos.h>

#define XENGINE_API_VERSION 1

/* 交互输入类别 */
#define XINPUT_POINTER_MOVE 0
#define XINPUT_POINTER_DOWN 1
#define XINPUT_POINTER_UP   2
#define XINPUT_KEY_DOWN     3
#define XINPUT_KEY_UP       4
#define XINPUT_SCROLL       5
#define XINPUT_TEXT         6

/* 权限类别 */
#define XPERM_CAMERA    0x01
#define XPERM_MIC       0x02
#define XPERM_GEOLOC    0x04
#define XPERM_NOTIFY    0x08
#define XPERM_CLIPBOARD 0x10
#define XPERM_DOWNLOAD  0x20
#define XPERM_MASK      0x3F

typedef struct xengine xengine_t;
typedef struct xpage   xpage_t;

typedef struct {
    u32 api_version;
    const char *name;
    xstatus_t (*init)(void);
    xstatus_t (*shutdown)(void);
    xstatus_t (*create_context)(xengine_t **out, int profile_isolated);
    xstatus_t (*create_page)(xengine_t *e, xpage_t **out);
    xstatus_t (*navigate)(xpage_t *p, const char *url);
    xstatus_t (*reload)(xpage_t *p);
    xstatus_t (*set_viewport)(xpage_t *p, u32 w, u32 h);
    xstatus_t (*submit_input)(xpage_t *p, u32 kind, u64 a, u64 b);
    xstatus_t (*run_script)(xpage_t *p, const char *js, char *out, u32 outcap);
    xstatus_t (*detach)(xpage_t *p);
} xengine_ops_t;

/* 浏览器核心侧：装载/卸载引擎 */
xstatus_t xengine_load(const xengine_ops_t *ops);
xstatus_t xengine_unload(void);
const char *xengine_name(void);
xstatus_t xengine_create_context(xengine_t **out, int isolated);
xstatus_t xengine_create_page(xengine_t *e, xpage_t **out, xos_sandbox_t *sb);
xstatus_t xengine_navigate(xpage_t *p, const char *url);
xstatus_t xengine_reload(xpage_t *p);
xstatus_t xengine_set_viewport(xpage_t *p, u32 w, u32 h);
xstatus_t xengine_submit_input(xpage_t *p, u32 kind, u64 a, u64 b);
xstatus_t xengine_run_script(xpage_t *p, const char *js, char *out, u32 cap);

/* 权限：只允许 Browser Core 代为申请；引擎直接申请一律拒绝 */
xstatus_t xbrowser_request_permission(xpage_t *p, u32 perm);
xstatus_t xbrowser_permission_state(u32 perm, u32 *granted);

/* 沙箱失效通知：由 XOS 销毁时调用 */
void xengine_notify_sandbox_destroyed(u32 sandbox_id);
u32  xengine_live_pages(void);

#endif
