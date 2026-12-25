#!/bin/sh
# 反超对照实验（spec/91）：每个实验单独编译运行，输出可核对的数字
set -eu
exec </dev/null
cd "$(dirname "$0")/../.."
OUT=build/beyond
mkdir -p "$OUT"
CC=${CC_HOST:-gcc}

# 公共依赖：内核纯逻辑模块 + 主机侧 HAL 桩 + 汇编桩
CORE="
 tree/kernel/log.c
 tree/kernel/domains.c
 tree/kernel/abssl.c
 tree/kernel/sha384.c
 tree/kernel/xhandle.c
 tree/kernel/xac_fallback.c
 tree/kernel/xipc.c
 tree/kernel/xos.c
 tree/kernel/xpm.c
 tree/kernel/xmm_buddy.c
 tree/kernel/xarch.c
 tests/unit/arch_host.c
 tree/kernel/xint.c
 tree/kernel/xint_asm.c
 tree/kernel/xidt.c
 tree/kernel/xdk.c
 tree/kernel/xns.c
 tree/kernel/xfs.c
 tests/unit/host_hal.c
 tests/unit/isr_stubs.S
"

FAIL=0
for src in "$@"; do
  name=$(basename "$src" .c)
  echo "──────────────────────────────────────────────"
  $CC -std=gnu11 -O1 -g -DXINUX_HOST_TEST -DXARCH_HOST -DXARCH_NAME='"host"' \
      -Itree/include -Itests/unit -Itests/beyond \
      -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function \
      -o "$OUT/$name" "$src" $CORE
  if "$OUT/$name"; then :; else FAIL=$((FAIL + 1)); fi
done

echo "══════════════════════════════════════════════"
[ "$FAIL" -eq 0 ] && echo "全部对照实验通过" || { echo "失败 $FAIL 项"; exit 1; }
