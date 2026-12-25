#!/bin/sh
# Xinux 主机侧联合单元测试（C）：纯逻辑模块在当前机器上回归
#   tools/unit.sh
set -eu
exec </dev/null
cd "$(dirname "$0")/.."
OUT=build/unit
mkdir -p "$OUT"
CC=${CC_HOST:-gcc}

SRCS="
 tree/kernel/log.c
 tree/kernel/domains.c
 tree/kernel/xac_fallback.c
 tree/kernel/xl10n.c
 tree/kernel/xlegal.c
 tree/kernel/xoobe.c
 tree/kernel/xhandle.c
 tree/kernel/xipc.c
 tree/kernel/xdk.c
 tree/kernel/xns.c
 tree/kernel/xfs.c
 tree/kernel/xpm.c
 tree/kernel/xmm_buddy.c
 tree/kernel/xctx.c
 tree/kernel/xidt.c
 tree/kernel/xint_asm.c
 tests/unit/isr_stubs.S
 tree/kernel/xarch.c
 tree/kernel/xint.c
 tree/drivers/virtio_blk/virtio_blk.c
 tree/kernel/xbootsplash.c
 tree/kernel/abssl.c
 tree/kernel/sha384.c
 tests/unit/globals.c
 tests/unit/host_hal.c
 tests/unit/arch_host.c
 tests/unit/xic_host.c
 tests/unit/runner.c
 tests/unit/main.c
 tests/unit/test_log.c
 tests/unit/test_domains.c
 tests/unit/test_xac.c
 tests/unit/test_subsystems.c
 tests/unit/test_driver.c
 tests/unit/test_splash.c
 tests/unit/test_buddy.c
 tests/unit/test_xic.c
 tree/kernel/xic.c
"

$CC -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-unused-parameter \
    -DXINUX_HOST_TEST=1 -DXARCH_HOST -DXARCH_NAME='"host"' \
    -Itree/include -Itests/unit \
    $SRCS -o "$OUT/xunit"

"$OUT/xunit"
