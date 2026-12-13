#!/bin/sh
# Derives buildroot/board/px2/linux.config from ROCKNIX's config
# (linux.config.rocknix) and our changes (linux-px2.config), against a kernel
# tree with our patches applied, since some of the options only exist once
# they are. Runs in the build container, from plastron's Makefile:
#
#   make kernel-config         makes linux.config again from its sources
#   make kernel-config-check   makes it in the container alone and fails,
#                              with the difference, unless it is the
#                              committed one
#
# or by hand, sh /src/scripts/kernel-config.sh [--check] [TREE]. With no TREE
# it unpacks the kernel px2_defconfig names from Buildroot's download (every
# Pixel 2 build makes it) into a folder of its own and applies
# board/px2/patches/linux with Buildroot's own apply-patches.sh, as the
# image's build does. A TREE is such a kernel already patched, for example a
# build's own (/work/output/build/linux-7.1.2).
#
# linux.config's first lines name its two sources' sha256 and the sha256 of
# the config below them, so ZyperOS's check-kernel-config (no kernel, no
# Docker) fails when a source changed and linux.config was not made again,
# and when linux.config was edited by hand.
set -eu

check=0
if [ "${1:-}" = --check ]; then
	check=1
	shift
fi
BOARD=/src/buildroot/board/px2
BUILDROOT=/work/buildroot-$(sed -n 's/^BUILDROOT_VERSION=//p' /src/scripts/build.sh)
sha() { sha256sum | cut -c1-64; }
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT

if [ $# -ge 1 ]; then
	TREE=$1
else
	version=$(sed -n 's/^BR2_LINUX_KERNEL_CUSTOM_VERSION_VALUE="\(.*\)"$/\1/p' /src/buildroot/configs/px2_defconfig)
	tarball=$BUILDROOT/dl/linux/linux-$version.tar.xz
	if [ ! -f "$tarball" ]; then
		echo "kernel-config: no $tarball: build the Pixel 2's image once (make), which downloads it" >&2
		exit 1
	fi
	TREE=$scratch/linux-$version
	mkdir -p "$TREE"
	tar -C "$TREE" --strip-components=1 -xJf "$tarball"
	# As Buildroot's linux.mk applies BR2_LINUX_KERNEL_PATCH's folder
	bash "$BUILDROOT/support/scripts/apply-patches.sh" -s "$TREE" "$BOARD/patches/linux" '*.patch'
fi
cd "$TREE"

cp "$BOARD/linux.config.rocknix" .config
# Nothing loads modules here: every module goes, unless linux-px2.config
# builds it in
sed -i 's/^\(CONFIG_[A-Za-z0-9_]*\)=m$/# \1 is not set/' .config
scripts/kconfig/merge_config.sh -m -O . .config "$BOARD/linux-px2.config" >/dev/null
make ARCH=arm64 olddefconfig >/dev/null

# merge_config warns about requests olddefconfig overrode; say which
grep -E "^(# )?CONFIG_" "$BOARD/linux-px2.config" | sed -E 's/^# (CONFIG_[A-Za-z0-9_]+) is not set/\1=n/' |
while IFS== read -r symbol want; do
	got=$(grep -E "^$symbol=" .config | cut -d= -f2)
	[ -n "$got" ] || got=n
	[ "$got" = "$want" ] || echo "note: $symbol is $got, not $want" >&2
done

out=$BOARD/linux.config
[ $check = 0 ] || out=$scratch/linux.config
{
	echo "# Made by plastron's scripts/kernel-config.sh from linux.config.rocknix and"
	echo "# linux-px2.config: change those and run make kernel-config, never this file."
	echo "# sources $(cat "$BOARD/linux.config.rocknix" "$BOARD/linux-px2.config" | sha) config $(sha < .config)"
	cat .config
} > "$out"

if [ $check = 0 ]; then
	echo "linux.config: $(grep -c '=y$' .config) built in, $(grep -c '=m$' .config) modules"
elif cmp -s "$BOARD/linux.config" "$out"; then
	echo "linux.config is what kernel-config.sh makes from linux.config.rocknix and linux-px2.config"
else
	diff -u "$BOARD/linux.config" "$out" >&2 || true
	echo "kernel-config: linux.config is not what its sources make (above, - committed, + made): run make kernel-config" >&2
	exit 1
fi
