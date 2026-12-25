#!/bin/sh
# 全流水线门禁：构建 → 布局校验 → ISO 打包 → QEMU 启动断言
set -eu
exec </dev/null
cd "$(dirname "$0")/.."
ARCH="${1:-x86_64}"

./tools/build.sh "$ARCH"
./tools/mkiso.sh "$ARCH"

LOG=$(mktemp)
echo "[check] 启动 ISO 并等待 XINUX: boot ok ..."
QEMU_TIMEOUT=45 timeout 50 qemu-system-x86_64 -cdrom "build/$ARCH/xinux-$ARCH.iso" \
    -m 256M -display none -boot d -no-reboot -nographic \
    -serial file:"$LOG" -monitor none >/dev/null 2>&1 || true

# 串口输出里找断言
if grep -aq "XINUX: boot ok" "$LOG"; then
  echo "[check] 启动断言通过"
else
  echo "[check] 失败：未出现 XINUX: boot ok" >&2
  sed 's/\r$//' "$LOG" | tail -20 >&2
  exit 1
fi

# 顺带确认自检项数
if grep -aq "自检: .* 通过, 0 失败" "$LOG"; then
  grep -a "自检: " "$LOG" | sed 's/^/[check] /'
fi

rm -f "$LOG"
echo "[check] $ARCH 通过"
