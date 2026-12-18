# SPDX-License-Identifier: GPL-3.0-or-later
# What a release's sources carry of this board that Buildroot's legal-info
# cannot: what is built outside it. Sourced by scripts/release.sh, with
# SOURCES (legal-info/sources), DEVICE, DEVICE_NAME and OUTPUT set.
#
# The Anbernic RG35XX SP's kernel is built in Buildroot (kernel.org's 7.2.0
# and board/rg35xxsp/patches/linux, which legal-info saves). Its boot loader
# is built outside it (make rg35xxsp-bootloader) and committed: TF-A and
# U-Boot at their commits, as scripts/build-rg35xxsp-bootloader.sh pins and
# fetches them, with our patches, fragment and build script.
BL_SCRIPT=/src/scripts/build-rg35xxsp-bootloader.sh
TFA_COMMIT=$(sed -n 's/^TFA_COMMIT=//p' "$BL_SCRIPT")
TFA_SHA256=$(sed -n 's/^TFA_SHA256=//p' "$BL_SCRIPT")
UBOOT_COMMIT=$(sed -n 's/^UBOOT_COMMIT=//p' "$BL_SCRIPT")
UBOOT_SHA256=$(sed -n 's/^UBOOT_SHA256=//p' "$BL_SCRIPT")
BOOT=$SOURCES/u-boot-rg35xxsp
mkdir -p "$BOOT/plastron"
# The tarballs from the boot loader's own download folder, fetched there as
# its build fetches them when this volume never built it; each checked
# against its pinned sum either way
BL_DL=/work/rg35xxsp-boot/dl
mkdir -p "$BL_DL"
for f in "tf-a-$TFA_COMMIT.tar.gz https://github.com/ARM-software/arm-trusted-firmware/archive/$TFA_COMMIT.tar.gz $TFA_SHA256" \
	"u-boot-$UBOOT_COMMIT.tar.gz https://github.com/u-boot/u-boot/archive/$UBOOT_COMMIT.tar.gz $UBOOT_SHA256"; do
	set -- $f
	if [ ! -f "$BL_DL/$1" ]; then
		wget -q -O "$BL_DL/$1.part" "$2"
		mv "$BL_DL/$1.part" "$BL_DL/$1"
	fi
	echo "$3  $BL_DL/$1" | sha256sum -c - >/dev/null || {
		echo "release: $BL_DL/$1 is not $2 (sha256 $3)" >&2
		exit 1
	}
	cp "$BL_DL/$1" "$BOOT/"
done
cp -R /src/buildroot/board/rg35xxsp/u-boot "$BOOT/plastron/"
cp "$BL_SCRIPT" /src/docker/brick-boot/Dockerfile "$BOOT/plastron/"
# The kernel's two panel descriptors are fetched from ROCKNIX at build time
# (scripts/fetch-rg35xxsp-panels.sh) and embedded in the kernel; where they
# come from, said beside the sources
cat > "$OUTPUT/legal-info/PANELS.txt" <<-EOT
	The $DEVICE_NAME's kernel embeds two panel descriptors,
	anbernic,rg35xx-plus-panel.panel and anbernic,rg35xx-sp-v2-panel.panel,
	data files for its display driver (panel-mipi-dpi). They are ROCKNIX's
	(github.com/ROCKNIX/distribution), at the commit and sha256 that
	plastron's scripts/fetch-rg35xxsp-panels.sh pins, in
	projects/ROCKNIX/packages/linux-firmware/kernel-firmware/extra-firmware/panels.
	EOT
