#!/bin/sh
# 依次构建三套交叉工具链（binutils 已就绪时只补 gcc）
# 依赖软件在 dl/gcc-13.3.0/{gmp,mpfr,mpc} 里，版本必须满足：
#   mpfr 4.1.0 + mpc 1.3.1 —— mpc 1.0.3 与 mpfr 4.1 的 mpfr_fmma 原型冲突
set -eu
exec </dev/null
cd "$(dirname "$0")/.."
MAKEJOBS="${MAKEJOBS:-2}"
for triple in x86_64-xinux-elf i686-xinux-elf aarch64-xinux-elf; do
  if [ -x "sysroot/bin/$triple-gcc" ]; then
    echo "== $triple 已就绪"
    continue
  fi
  echo "== 构建 $triple binutils"
  sh tools/build-toolchain.sh 2>/dev/null || true
  MAKEJOBS="$MAKEJOBS" sh tools/build-gcc-only.sh "$triple"
done
