#ifndef XINUX_XCONFIG_H
#define XINUX_XCONFIG_H

#define XINUX_VERSION_MAJOR 0
#define XINUX_VERSION_MINOR 1
#define XINUX_CODENAME "draft"

/* 由构建系统 -DXARCH_* 选择恰好一个目标架构 */
#if (defined(XARCH_X86_64) + defined(XARCH_I686) + defined(XARCH_AARCH64) + \
     defined(XARCH_RISCV64) + defined(XARCH_HOST)) != 1
#error "必须且只能定义一个 XARCH_* 目标架构"
#endif

#define XCFG_MAX_CPUS     8
#define XCFG_MAX_DOMAINS  64
#define XCFG_MAX_PROC     1024
#define XCFG_LOG_LINES    256
#define XCFG_KSTACK_SIZE  (16 * 1024)
#define XCFG_IRQ_MAX      256

#endif
