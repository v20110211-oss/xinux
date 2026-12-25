# Xinux 交叉工具链（源码自建）
# 生成 binutils + gcc 的 freestanding 交叉编译器：
#   x86_64-xinux-elf / i686-xinux-elf / aarch64-xinux-elf
# 只用 C、不链接 libc、不生成共享库。
set -eu
exec </dev/null

SYSROOT_TOP="${SYSROOT_TOP:-/root/workspace/xinux/sysroot}"
DL="${DL:-/root/workspace/xinux/dl}"
MAKEJOBS="${MAKEJOBS:-2}"

BINUTILS_VER="${BINUTILS_VER:-2.42}"
GCC_VER="${GCC_VER:-13.3.0}"

fetch() { # $1=url  $2=outfile
  [ -f "$2" ] && return 0
  echo "== fetch $1"
  curl -fsSL --retry 3 --connect-timeout 20 -o "$2.part" "$1"
  mv "$2.part" "$2"
}

build_binutils() {
  arch="$1"; triple="$2"
  src="$DL/binutils-$BINUTILS_VER"
  [ -d "$src" ] || tar -xf "$DL/binutils-$BINUTILS_VER.tar.xz" -C "$DL"
  bd="$DL/build-binutils-$triple"
  rm -rf "$bd"; mkdir -p "$bd"
  ( cd "$bd" && "$src/configure" \
      --target="$triple" --prefix="$SYSROOT_TOP" \
      --disable-nls --disable-werror --disable-gdb --disable-gprof \
      --disable-sim --disable-gold --disable-libdecnumber --disable-readline --disable-doc --disable-werror \
      --with-sysroot >/dev/null
    make -j"$MAKEJOBS" MAKEINFO=true >/dev/null
    make MAKEINFO=true install >/dev/null )
  echo "== binutils $triple ok"
}

build_gcc() {
  arch="$1"; triple="$2"
  src="$DL/gcc-$GCC_VER"
  [ -d "$src" ] || tar -xf "$DL/gcc-$GCC_VER.tar.xz" -C "$DL"
  bd="$DL/build-gcc-$triple"
  rm -rf "$bd"; mkdir -p "$bd"
  ( cd "$bd" && "$src/configure" \
      --target="$triple" --prefix="$SYSROOT_TOP" \
      --enable-languages=c --without-headers --with-newlib \
      --disable-nls --disable-shared --disable-threads --disable-libssp \
      --disable-libgomp --disable-libmudflap --disable-libatomic \
      --disable-libquadmath --disable-bootstrap --disable-multilib \
      --disable-werror --enable-checking=release >/dev/null
    make -j"$MAKEJOBS" MAKEINFO=true all-gcc >/dev/null
    make -j"$MAKEJOBS" MAKEINFO=true all-target-libgcc >/dev/null
    make install-gcc >/dev/null
    make install-target-libgcc >/dev/null )
  echo "== gcc $triple ok"
}

mkdir -p "$DL" "$SYSROOT_TOP"
fetch "https://ftp.gnu.org/gnu/binutils/binutils-$BINUTILS_VER.tar.xz" "$DL/binutils-$BINUTILS_VER.tar.xz" || true
fetch "https://ftp.gnu.org/gnu/gcc/gcc-$GCC_VER/gcc-$GCC_VER.tar.xz"  "$DL/gcc-$GCC_VER.tar.xz" || true

for pair in "x86_64:x86_64-xinux-elf" "i686:i686-xinux-elf" "aarch64:aarch64-xinux-elf"; do
  arch="${pair%%:*}"; triple="${pair#*:}"
  [ -x "$SYSROOT_TOP/bin/$triple-gcc" ] && { echo "== $triple already built"; continue; }
  build_binutils "$arch" "$triple"
  build_gcc "$arch" "$triple"
done
echo "== toolchain done"
