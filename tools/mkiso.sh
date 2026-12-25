#!/bin/sh
# 把内核镜像打成可引导 ISO（El Torito / ISOLINUX）
#
#   tools/mkiso.sh [x86_64|i686]    默认 x86_64
#
# 产物：build/<arch>/xinux-<arch>.iso
# 引导链：BIOS → isolinux.bin → /boot/xinux.bin（扁平镜像，multiboot2 头）
set -eu
exec </dev/null
cd "$(dirname "$0")/.."
ROOT=$(pwd)
ARCH="${1:-x86_64}"
OUT="$ROOT/build/$ARCH"
STAGE="$OUT/iso"

case "$ARCH" in
  x86_64|i686) ;;
  *) echo "ISO 目前只支持 x86 引导链：$ARCH" >&2; exit 2 ;;
esac

[ -f "$OUT/xinux.bin" ] || { echo "缺少 $OUT/xinux.bin，先运行 tools/build.sh $ARCH" >&2; exit 2; }

ISO_LIB=${ISO_LIB:-/usr/lib/ISOLINUX}
SYS_MOD=${SYS_MOD:-/usr/lib/syslinux/modules/bios}
[ -f "$ISO_LIB/isolinux.bin" ] || { echo "缺少 ISOLINUX（apt install isolinux）" >&2; exit 2; }

rm -rf "$STAGE"
mkdir -p "$STAGE/boot/isolinux"

# 内核镜像：ISO 用 ELF（multiboot2 头在 ELF 里，ISOLINUX 按 ELF 解析）
cp "$OUT/xinux.elf" "$STAGE/boot/xinux.elf"

# 引导器与菜单
cp "$ISO_LIB/isolinux.bin" "$STAGE/boot/isolinux/"
cp "$ROOT/tools/isolinux.cfg" "$STAGE/boot/isolinux/isolinux.cfg"
# isolinux 全部必需模块：ldlinux.c32 缺了会直接 "Boot failed"
for m in ldlinux.c32 libcom32.c32 libutil.c32 libmenu.c32 menu.c32 mboot.c32 reboot.c32; do
  [ -f "$SYS_MOD/$m" ] || { echo "缺少 isolinux 模块 $m" >&2; exit 2; }
  cp "$SYS_MOD/$m" "$STAGE/boot/isolinux/"
done

# 启动清单（LBV）与版本说明：随镜像分发，安装后再做全量校验
if [ -f "$OUT/boot.manifest" ]; then
  cp "$OUT/boot.manifest" "$STAGE/boot/boot.manifest"
fi
cat > "$STAGE/boot/README.txt" <<TXT
Xinux $ARCH

- /boot/xinux.elf        内核镜像（ELF，multiboot2）
- /boot/isolinux/        引导器与菜单
- /boot/boot.manifest    启动清单（LBV 行式验证）

默认语言：简体中文（zh-Hans-CN）
TXT

# 生成 ISO：BIOS 引导 + Rock Ridge + Joliet
xorriso -as mkisofs \
  -o "$OUT/xinux-$ARCH.iso" \
  -V "XINUX_$ARCH" \
  -J -R \
  -b boot/isolinux/isolinux.bin \
  -c boot/isolinux/boot.cat \
  -no-emul-boot -boot-load-size 4 -boot-info-table \
  -isohybrid-mbr "$ISO_LIB/isohdpfx.bin" \
  "$STAGE" 2>&1 | sed 's/^/[iso] /'

SIZE=$(wc -c < "$OUT/xinux-$ARCH.iso")
echo "[iso] $OUT/xinux-$ARCH.iso ($SIZE 字节)"
echo "[iso] 测试启动：qemu-system-$([ "$ARCH" = x86_64 ] && echo x86_64 || echo i386) -cdrom $OUT/xinux-$ARCH.iso -m 256M"
