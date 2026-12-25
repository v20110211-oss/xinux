#!/bin/sh
# Rust 模块交叉构建：tools/rust-build.sh <module> <arch> <outdir>
set -eu
cd "$(dirname "$0")/.."
MOD="$1"; ARCH="$2"; OUTDIR="$3"
export CARGO_HOME="${CARGO_HOME:-/root/.cargo}"
export RUSTUP_HOME="${RUSTUP_HOME:-/root/.rustup}"
export PATH="$CARGO_HOME/bin:$PATH"
case "$ARCH" in
  x86_64)  RT=x86_64-unknown-none ;;
  aarch64) RT=aarch64-unknown-none ;;
  i686)    RT=i686-unknown-linux-gnu ;;
esac
d="tree/rust/$MOD"
[ -d "$d" ] || { echo "无此 Rust 模块: $MOD"; exit 2; }
mkdir -p "$d/.cargo"
printf '[build]\ntarget = "%s"\n\n[unstable]\nbuild-std = ["core", "compiler_builtins"]\nbuild-std-features = ["compiler-builtins-mem"]\n' "$RT" > "$d/.cargo/config.toml"
OUTABS="$OLDPWD/$OUTDIR"
cd "$d"
cargo build --release --target "$RT" --quiet
cp "target/$RT/release/lib$MOD.a" "$OUTABS/lib$MOD.a"
echo "[rust] $MOD -> $OUTDIR/lib$MOD.a"
