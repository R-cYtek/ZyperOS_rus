#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Standalone kernel + DTB build for the BatleXP G350 (make g350-kernel):
# kernel.org 7.1.2 + board/px2/patches/linux + board/px2/linux.config +
# board/g350/linux-g350.fragment + board/g350/dts/* on the R36S's
# rk3326-gameconsole-r3xs.dtsi.
set -eu

LINUX=linux-7.1.2
TARBALL=/work/dl/linux/$LINUX.tar.xz
[ -f "$TARBALL" ] || TARBALL=/work/buildroot-2026.02.3/dl/linux/$LINUX.tar.xz
DIR=/work/g350-kernel
SRC=$DIR/$LINUX
OUT=$DIR/out
IMAGES=$DIR/images
JOBS=${JOBS:-4}
export KBUILD_BUILD_VERSION=1 KBUILD_BUILD_USER=plastron KBUILD_BUILD_HOST=plastron
export KBUILD_BUILD_TIMESTAMP="Sun Nov 22 00:00:00 UTC 2026"

. /src/scripts/lock.sh
plastron_lock "$DIR"
if [ ! -f "$TARBALL" ]; then
	mkdir -p /work/dl/linux
	TARBALL=/work/dl/linux/$LINUX.tar.xz
	wget -q -O "$TARBALL" "https://cdn.kernel.org/pub/linux/kernel/v7.x/$LINUX.tar.xz"
fi

rm -rf "$SRC" "$OUT" "$IMAGES"
mkdir -p "$SRC" "$OUT" "$IMAGES"
tar -C "$SRC" --strip-components=1 -xJf "$TARBALL"
cd "$SRC"
for p in $(ls /src/buildroot/board/px2/patches/linux/*.patch | sort); do
	patch -p1 -s --batch < "$p"
done
D=arch/arm64/boot/dts/rockchip
cp /src/buildroot/board/px2/dts/rk3326.dtsi \
	/src/buildroot/board/r36s/dts/rk3326-gameconsole-r3xs.dtsi "$D/"
cp /src/buildroot/board/g350/dts/* "$D/"
printf '%s\n' 'dtb-$(CONFIG_ARCH_ROCKCHIP) += rk3326-batlexp-g350.dtb rk3326-batlexp-g350-zyperos.dtb' \
	'DTC_FLAGS_rk3326-batlexp-g350 := -@' 'DTC_FLAGS_rk3326-batlexp-g350-zyperos := -@' >> "$D/Makefile"

k() { make -s -C "$SRC" O="$OUT" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -j"$JOBS" "$@"; }
cp /src/buildroot/board/px2/linux.config "$OUT/.config"
ARCH=arm64 scripts/kconfig/merge_config.sh -m -O "$OUT" "$OUT/.config" \
	/src/buildroot/board/g350/linux-g350.fragment
k olddefconfig
bad=0
grep '^CONFIG_' /src/buildroot/board/g350/linux-g350.fragment | while read -r line; do
	grep -qx "$line" "$OUT/.config" || { echo "g350-kernel: $line did not hold" >&2; exit 1; }
done || bad=1
[ $bad = 0 ] || exit 1
k rockchip/rk3326-batlexp-g350.dtb rockchip/rk3326-batlexp-g350-zyperos.dtb
k Image
cp "$OUT/arch/arm64/boot/Image" "$OUT/$D/rk3326-batlexp-g350.dtb" \
	"$OUT/$D/rk3326-batlexp-g350-zyperos.dtb" "$IMAGES/"
cp "$OUT/.config" "$IMAGES/linux.config"
ls -l "$IMAGES"
