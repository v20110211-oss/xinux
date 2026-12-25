#!/bin/sh
# Xinux 全量测试入口（不需要交叉工具链的部分）
#   tools/test.sh           跑 L0（C 单元）+ L0'（C++ 用户态）+ 令牌一致性 + 主机侧整体联调
set -eu
exec </dev/null
cd "$(dirname "$0")/.."

FAIL=0
run() {
  name="$1"; shift
  echo "──────────────────────────────────────────────"
  echo "▶ $name"
  if "$@" > /tmp/xinux-test.log 2>&1; then
    tail -3 /tmp/xinux-test.log
    echo "✔ $name 通过"
  else
    tail -25 /tmp/xinux-test.log
    echo "✘ $name 失败"
    FAIL=$((FAIL + 1))
  fi
}

run "L0 C 单元测试"            sh tools/unit.sh
run "L0' C++ 玻璃材质 + 令牌"   sh tools/uitest.sh
run "L1 主机侧整体联调"         sh tools/hosttest.sh

echo "══════════════════════════════════════════════"
if [ "$FAIL" -eq 0 ]; then
  echo "全部通过"
else
  echo "失败 $FAIL 组"
  exit 1
fi
