#!/bin/sh
# 主机侧整体联调：把内核启动链跑在宿主进程里（不依赖交叉工具链）
#   tools/hosttest.sh
# 退出码 0 = 出现 "XINUX: boot ok"
set -eu
exec </dev/null
cd "$(dirname "$0")/.."
OUT=build/hosttest
mkdir -p "$OUT"
CC=${CC_HOST:-gcc}

$CC -std=gnu11 -O1 -g \
    -DXINUX_HOST_TEST -DXARCH_HOST -DXARCH_NAME='"host"' \
    -Itree/include -Itests/unit -Ithird_party/littlefs -DLFS_CONFIG=xinux_lfs_config.h \
    -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare \
    -o "$OUT/xinux_host" \
    tests/unit/host_entry.c \
    $(ls tree/kernel/*.c | grep -v hal_) \
    tests/unit/arch_host.c \
    tests/unit/xic_host.c \
    $(ls tree/drivers/*/*.c 2>/dev/null) \
    tests/unit/isr_stubs.S \
    third_party/littlefs/lfs.c

LOG="$OUT/boot.log"
"$OUT/xinux_host" > "$LOG" 2>&1 || true
sed 's/\r$//' "$LOG"

if grep -q "XINUX: boot ok" "$LOG"; then
  echo "[hosttest] 通过"
else
  echo "[hosttest] 失败：未出现 XINUX: boot ok" >&2
  exit 1
fi
