#!/bin/sh
# Xinux 构建入口：C(内核) + Rust(安全模块) + Assembly(入口) + C++(用户态)
#   tools/build.sh <x86_64|i686|aarch64> [clean]
set -eu
exec </dev/null
cd "$(dirname "$0")/.."
ROOT=$(pwd)
ARCH="${1:-x86_64}"
SYSROOT="${SYSROOT:-$ROOT/sysroot}"
OUT="$ROOT/build/$ARCH"
export CARGO_HOME="${CARGO_HOME:-/root/.cargo}"
export RUSTUP_HOME="${RUSTUP_HOME:-/root/.rustup}"
export PATH="$CARGO_HOME/bin:$PATH"

case "$ARCH" in
  x86_64)  TRIPLE=x86_64-xinux-elf;  DEF='-DXARCH_X86_64 -DXARCH_NAME="x86_64"';   BASIS=0x100000; RT=x86_64-unknown-none ;;
  i686)    TRIPLE=i686-xinux-elf;    DEF='-DXARCH_I686 -DXARCH_NAME="i686" -m32 -march=i686'; BASIS=0x100000; RT=i686-unknown-none ;;
  aarch64) TRIPLE=aarch64-xinux-elf; DEF='-DXARCH_AARCH64 -DXARCH_NAME="aarch64"'; BASIS=0x40080000; RT=aarch64-unknown-none ;;
  riscv64) TRIPLE=riscv64-xinux-elf; DEF='-DXARCH_RISCV64 -DXARCH_NAME="riscv64"'; BASIS=0x80200000; RT=riscv64gc-unknown-none-elf ;;
  *) echo "未知架构: $ARCH" >&2; exit 2 ;;
esac

CC="$SYSROOT/bin/$TRIPLE-gcc"
[ -x "$CC" ] || { echo "缺少交叉编译器 $CC，先运行 tools/build-toolchain.sh" >&2; exit 2; }

[ "${2:-}" = "clean" ] && rm -rf "$OUT"
mkdir -p "$OUT/obj" "$OUT/rust"

CFLAGS="-std=gnu11 -O2 -ffreestanding -fno-stack-protector -fno-builtin -fno-common
        -fno-pic -fno-pie -Wall -Wextra -Werror -Wno-unused-parameter
        -I$ROOT/tree/include -I$ROOT/third_party/littlefs $DEF -DXINUX_BUILD=1 -DLFS_CONFIG=xinux_lfs_config.h"
case "$ARCH" in x86_*) CFLAGS="$CFLAGS -mno-red-zone -mno-sse -mno-mmx" ;; esac

echo "[build] arch=$ARCH CC=$CC"

# ---- Rust 安全模块 ----
RUSTLIB=""
for rmod in $(ls "$ROOT/tree/rust" 2>/dev/null || true); do
  [ -f "$ROOT/tree/rust/$rmod/Cargo.toml" ] || continue
  if sh "$ROOT/tools/rust-build.sh" "$rmod" "$ARCH" "$OUT/rust" >/dev/null 2>"$OUT/rust/$rmod.err"; then
    RUSTLIB="$RUSTLIB $OUT/rust/lib$rmod.a"
    echo "[build] rust/$rmod ok"
  else
    echo "[build] rust/$rmod 未构建，使用 C fallback"; sed 's/^/  /' "$OUT/rust/$rmod.err" | head -5
  fi
done
[ -n "$RUSTLIB" ] && CFLAGS="$CFLAGS -DXINUX_HAVE_RUST_XAC"

# ---- 第三方代码（third_party/）：许可见 third_party/README.md ----
# 第三方代码不套 -Werror：它们不是我们的代码，签名比较之类的告警
# 属于上游风格差异，用 -Wno-* 关掉而不是改源码。
THIRD_CFLAGS="-std=gnu11 -O2 -ffreestanding -fno-builtin -fno-common -fno-pic
              -I$ROOT/tree/include $DEF -w"
THIRD_OBJS=""
# littlefs：日志文件系统（BSD-3-Clause）
$CC $THIRD_CFLAGS -DLFS_CONFIG=xinux_lfs_config.h -I"$ROOT/third_party/littlefs" \
    -c "$ROOT/third_party/littlefs/lfs.c" -o "$OUT/obj/lfs.o"
THIRD_OBJS="$THIRD_OBJS $OUT/obj/lfs.o"

# LZ4：压缩（BSD-2-Clause）
# 注意：lz4.c 依赖 <stdlib.h>/<string.h>，只能在用户态（有 libc）使用。
# 内核侧不链接它，保留源码供后续"内核自带最小 libc"后启用。
if [ "${WITH_LZ4:-0}" = "1" ]; then
  $CC $THIRD_CFLAGS -c "$ROOT/third_party/lz4/lz4.c" -o "$OUT/obj/lz4.o"
  THIRD_OBJS="$THIRD_OBJS $OUT/obj/lz4.o"
fi

# 架构相关：GIC / PLIC 按架构引入
case "$ARCH" in
  aarch64) $CC $CFLAGS -c "$ROOT/tree/arch/aarch64/xic_gic.c" -o "$OUT/obj/xic_gic.o"; THIRD_OBJS="$THIRD_OBJS $OUT/obj/xic_gic.o" ;;
  riscv64) $CC $CFLAGS -c "$ROOT/tree/arch/riscv64/xic_plic.c" -o "$OUT/obj/xic_plic.o"; THIRD_OBJS="$THIRD_OBJS $OUT/obj/xic_plic.o" ;;
esac

# ---- C 内核主体 ----
OBJS=""
for s in $(find "$ROOT/tree/kernel" -name "*.c" | grep -v "/hal_" | sort) \
         "$ROOT/tree/kernel/hal_$ARCH.c" \
         "$ROOT/tree/arch/$ARCH/arch_info.c" \
         $(find "$ROOT/tree/drivers" -name "*.c" 2>/dev/null | sort); do
  o="$OUT/obj/$(basename "$s" .c).o"
  $CC $CFLAGS -c "$s" -o "$o"
  OBJS="$OBJS $o"
done

# ---- Assembly 入口 + Multiboot2 头 ----
case "$ARCH" in
x86_64|i686)
    $CC $CFLAGS -c "$ROOT/tree/asm/x86_common/multiboot2.c" -o "$OUT/obj/multiboot2.o"
    $CC $CFLAGS -c "$ROOT/tree/arch/x86_common/xic_pic.c" -o "$OUT/obj/xic_pic.o"
    OBJS="$OUT/obj/multiboot2.o $OUT/obj/xic_pic.o $OBJS" ;;
esac
# 每个架构的汇编入口（boot.S + ctx.S）
for asm_src in $(ls "$ROOT/tree/asm/$ARCH"/*.S 2>/dev/null | sort); do
  asm_obj="$OUT/obj/$(basename "$asm_src" .S).o"
  $CC $CFLAGS -c "$asm_src" -o "$asm_obj"
  OBJS="$OBJS $asm_obj"
done
# ---- 链接 ----
$SYSROOT/bin/$TRIPLE-ld -T "$ROOT/tree/asm/$ARCH/linker.ld" -nostdlib \
    -o "$OUT/xinux.elf" $OBJS $THIRD_OBJS $RUSTLIB
$SYSROOT/bin/$TRIPLE-objcopy -O binary "$OUT/xinux.elf" "$OUT/xinux.bin"

# ---- 门禁：布局 ----
"$ROOT/tools/xtool" xlayout "$OUT/xinux.elf" "$BASIS" | sed 's/^/[layout] /'
echo "[build] $ARCH -> $OUT/xinux.bin ($(wc -c < "$OUT/xinux.bin") bytes)"
