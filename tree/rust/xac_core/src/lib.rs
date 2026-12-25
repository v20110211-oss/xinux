//! XAC 能力与安全标签判定核心（Rust，no_std）
//!
//! 设计契约（冻结于 G7，本文件自 G0 起建立构建通道）：
//! * 输入：主体标签(SID/域/信任级)、客体标签、请求操作、已持有能力集
//! * 输出：`XacVerdict`：允许 / 拒绝 / 需二次确认
//! * 不变量：
//!   1. 默认拒绝：无匹配规则即拒绝，任何分支不得默认放行。
//!   2. 能力不能自我复制：派生能力的作用对象集合必须是父集合子集。
//!   3. 域边界优先于标签：跨域访问即使标签匹配也需显式共享位。
//!   4. 纯函数，无全局可变状态，可在内核态以 `&self` 调用。

#![no_std]
#![allow(clippy::missing_safety_doc)]

use core::slice;

pub const XAC_MAX_CAPS: usize = 32;

#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum XacVerdict {
    Deny = 0,
    Allow = 1,
    Confirm = 2,
}

#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct XLabel {
    /// 安全等级 0..=3，越大越敏感
    pub level: u8,
    /// 域类：0=root 1=infra 2=app 3=sandbox
    pub domain_class: u8,
    /// 所属域 ID
    pub domain_id: u16,
    /// 标签集合位图（用于 MAC 关系）
    pub tag_bits: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct XCap {
    /// 能力种类，见 `kind` 常量
    pub kind: u32,
    /// 作用对象 ID（文件/设备/服务/域）
    pub object: u64,
    /// 允许的操作位掩码
    pub ops: u32,
    /// 0=有效 1=已撤销
    pub revoked: u32,
}

const KIND_READ: u32 = 1;
const KIND_WRITE: u32 = 2;
const KIND_EXEC: u32 = 3;
const KIND_CROSS_DOMAIN: u32 = 4;
const KIND_RESOURCE: u32 = 5;

const OP_READ: u32 = 1 << 0;
const OP_WRITE: u32 = 1 << 1;
const OP_EXEC: u32 = 1 << 2;
const OP_ADMIN: u32 = 1 << 3;

/// 主体
#[repr(C)]
pub struct XSubject {
    pub label: XLabel,
    /// 持有的能力表指针与长度
    pub caps: *const XCap,
    pub cap_len: usize,
}

/// 请求
#[repr(C)]
#[derive(Clone, Copy)]
pub struct XRequest {
    pub object: u64,
    pub kind: u32,
    pub ops: u32,
    /// 客体标签（被访问对象的安全标签）
    pub object_label: XLabel,
    /// 目标域是否与主体域已建立共享授权
    pub domain_shared: u32,
    /// 客体要求的信任等级
    pub required_trust: u8,
}

/// 判定主入口（FFI 导出）
#[no_mangle]
pub unsafe extern "C" fn xac_evaluate(subj: *const XSubject, req: *const XRequest) -> XacVerdict {
    if subj.is_null() || req.is_null() {
        return XacVerdict::Deny;
    }
    let subj = &*subj;
    let req = &*req;

    // 规则 3：跨域优先判定
    let cross = subj.label.domain_id != req.object_label.domain_id;
    if cross && req.domain_shared == 0 {
        return XacVerdict::Deny;
    }

    // 规则：标签支配要求 —— 主体等级必须 >= 客体等级
    if subj.label.level < req.object_label.level || subj.label.level < req.required_trust {
        return XacVerdict::Deny;
    }

    // 规则 1+2：能力匹配，且未撤销、操作位覆盖
    let caps: &[XCap] = if subj.cap_len == 0 || subj.caps.is_null() {
        &[]
    } else {
        slice::from_raw_parts(subj.caps, subj.cap_len.min(XAC_MAX_CAPS))
    };
    let mut matched = false;
    for c in caps {
        if c.revoked != 0 {
            continue;
        }
        if c.kind != req.kind || c.object != req.object {
            continue;
        }
        if c.ops & req.ops != req.ops {
            continue;
        }
        matched = true;
        // 管理类操作在非根域需要二次确认
        if req.ops & OP_ADMIN != 0 && subj.label.domain_class != 0 {
            return XacVerdict::Confirm;
        }
        break;
    }
    if matched {
        XacVerdict::Allow
    } else {
        XacVerdict::Deny
    }
}

/// 能力派生：子能力必须是父能力的子集（FFI 导出）
/// 返回 0 表示成功，-1 表示越权派生。
#[no_mangle]
pub unsafe extern "C" fn xac_derive_cap(parent: *const XCap, child: *const XCap) -> i32 {
    if parent.is_null() || child.is_null() {
        return -1;
    }
    let (p, c) = (&*parent, &*child);
    if p.revoked != 0 || c.revoked != 0 {
        return -1;
    }
    if p.kind != c.kind || p.object != c.object {
        return -1;
    }
    if c.ops & !p.ops != 0 {
        return -1;
    }
    0
}

/// 供 C 侧查询的常量，避免头文件与实现漂移
#[no_mangle]
pub extern "C" fn xac_op_read() -> u32 { OP_READ }
#[no_mangle]
pub extern "C" fn xac_op_write() -> u32 { OP_WRITE }
#[no_mangle]
pub extern "C" fn xac_op_exec() -> u32 { OP_EXEC }
#[no_mangle]
pub extern "C" fn xac_op_admin() -> u32 { OP_ADMIN }

pub const XAC_KIND_READ: u32 = KIND_READ;
pub const XAC_KIND_WRITE: u32 = KIND_WRITE;
pub const XAC_KIND_EXEC: u32 = KIND_EXEC;
pub const XAC_KIND_CROSS_DOMAIN: u32 = KIND_CROSS_DOMAIN;
pub const XAC_KIND_RESOURCE: u32 = KIND_RESOURCE;

#[no_mangle]
pub extern "C" fn xac_kind_read() -> u32 { XAC_KIND_READ }
#[no_mangle]
pub extern "C" fn xac_kind_write() -> u32 { XAC_KIND_WRITE }
#[no_mangle]
pub extern "C" fn xac_kind_exec() -> u32 { XAC_KIND_EXEC }
#[no_mangle]
pub extern "C" fn xac_kind_cross_domain() -> u32 { XAC_KIND_CROSS_DOMAIN }
#[no_mangle]
pub extern "C" fn xac_kind_resource() -> u32 { XAC_KIND_RESOURCE }

#[panic_handler]
fn panic(_info: &core::panic::PanicInfo) -> ! {
    // 内核态：不得展开，直接停机由 C 侧 xpanic_halt 接管
    extern "C" {
        fn xpanic_halt() -> !;
    }
    unsafe { xpanic_halt() }
}
