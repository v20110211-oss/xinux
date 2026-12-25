#!/bin/sh
# 用户态（C++20）单元测试 + 设计令牌一致性校验
set -eu
exec </dev/null
cd "$(dirname "$0")/.."
OUT=build/hosttest
mkdir -p "$OUT"

echo "== 玻璃材质单元测试 (C++20)"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -Itree/user/include \
    -o "$OUT/xglass" tests/user/test_glass.cpp tree/user/src/desktop/glass.cpp
"$OUT/xglass"

echo
echo "== 设计令牌三方一致性 (hpp ↔ css ↔ spec)"
./tools/xtool xtest >/dev/null
./tools/glass-token-check
