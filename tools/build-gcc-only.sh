#!/bin/sh
# 只补做 gcc 交叉编译器（binutils 已就绪时使用）
set -eu
exec </dev/null
cd "$(dirname "$0")/.."
SYSROOT_TOP="${SYSROOT_TOP:-/root/workspace/xinux/sysroot}"
DL="${DL:-/root/workspace/xinux/dl}"
MAKEJOBS="${MAKEJOBS:-2}"
GCC_VER="${GCC_VER:-13.3.0}"
for triple in "$@"; do
  bd="$DL/build-gcc-$triple"
  rm -rf "$bd"; mkdir -p "$bd"
  ( cd "$bd" && "$DL/gcc-$GCC_VER/configure" \
      --target="$triple" --prefix="$SYSROOT_TOP" \
      --enable-languages=c --without-headers --with-newlib \
      --disable-nls --disable-shared --disable-threads --disable-libssp \
      --disable-libgomp --disable-libmudflap --disable-libatomic \
      --disable-libquadmath --disable-bootstrap --disable-multilib \
      --disable-werror --enable-checking=release > cfg.log 2>&1 || { tail -5 cfg.log; exit 1; }
    make -j"$MAKEJOBS" MAKEINFO=true all-gcc > build.log 2>&1 || { tail -20 build.log; exit 1; }
    make -j"$MAKEJOBS" MAKEINFO=true all-target-libgcc >> build.log 2>&1 || { tail -20 build.log; exit 1; }
    make MAKEINFO=true install-gcc > install.log 2>&1
    make MAKEINFO=true install-target-libgcc >> install.log 2>&1 )
  echo "== gcc $triple ok"
done
