#!/bin/sh
# 启动 Xinux 镜像：tools/qemu.sh <arch> [debug]
set -eu
cd "$(dirname "$0")/.."
ARCH="${1:-x86_64}"
OUT="build/$ARCH/xinux.bin"
[ -f "$OUT" ] || { echo "缺少 $OUT，先运行 tools/build.sh $ARCH" >&2; exit 2; }
DBG="${2:-}"
case "$ARCH" in
  x86_64)  Q=qemu-system-x86_64; M="-M q35 -cpu qemu64,+smep" ;;
  i686)    Q=qemu-system-i386;   M="-M q35" ;;
  riscv64) Q=qemu-system-riscv64; M="-M virt -cpu rv64" ;;
  aarch64) Q=qemu-system-aarch64; M="-M virt -cpu cortex-a57" ;;
  *) echo "未知架构" >&2; exit 2 ;;
esac
command -v "$Q" >/dev/null 2>&1 || { echo "缺少 $Q" >&2; exit 2; }
if [ "$DBG" = "debug" ]; then
  exec $Q $M -m 256M -kernel "$OUT" -serial mon:stdio -display none -no-reboot -s -S
fi
exec timeout "${QEMU_TIMEOUT:-20}" $Q $M -m 256M -kernel "$OUT" -serial stdio \
     -display none -no-reboot -d guest_errors
