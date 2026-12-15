# What a release's sources carry of this board that Buildroot's legal-info
# cannot: what is built outside it. Sourced by scripts/release.sh, with
# SOURCES (legal-info/sources), DEVICE, DEVICE_NAME and OUTPUT set.
#
# The TrimUI Smart Pro S's kernel and the modules it loads are built outside
# Buildroot (make smartpros-kernel), so legal-info has no source for them:
# Radxa's kernel and Allwinner's BSP beside it at their commits, as the build
# fetches them, our patches, the defconfig and the device tree, and how
# it's built
KERNEL=$SOURCES/linux-smartpros
mkdir -p "$KERNEL/plastron"
LINUX_COMMIT=$(sed -n 's/^LINUX_COMMIT=//p' /src/scripts/build-smartpros-kernel.sh)
BSP_COMMIT=$(sed -n 's/^BSP_COMMIT=//p' /src/scripts/build-smartpros-kernel.sh)
cp "/work/dl/linux-radxa-$LINUX_COMMIT.tar.gz" "/work/dl/allwinner-bsp-$BSP_COMMIT.tar.gz" "$KERNEL/"
cp -R /src/buildroot/board/smartpros/linux /src/buildroot/board/smartpros/dts "$KERNEL/plastron/"
cp /src/scripts/build-smartpros-kernel.sh /src/docker/brick-kernel/Dockerfile "$KERNEL/plastron/"
# and what that script reads to know the board is on this kernel (its
# flavor's SOC)
cp /src/scripts/flavor.sh /src/buildroot/board/smartpros/smartpros.flavor "$KERNEL/plastron/"
# Its boot loader too (make smartpros-bootloader, committed): U-Boot and
# TF-A at their commits, with our patches
UBOOT_COMMIT=$(sed -n 's/^UBOOT_COMMIT=//p' /src/scripts/build-smartpros-bootloader.sh)
TFA_COMMIT=$(sed -n 's/^TFA_COMMIT=//p' /src/scripts/build-smartpros-bootloader.sh)
BOOT=$SOURCES/u-boot-smartpros
mkdir -p "$BOOT/plastron"
cp "/work/dl/u-boot-$UBOOT_COMMIT.tar.gz" "/work/dl/tf-a-$TFA_COMMIT.tar.gz" "$BOOT/"
cp -R /src/buildroot/board/smartpros/u-boot /src/buildroot/board/smartpros/tf-a "$BOOT/plastron/"
cp /src/scripts/build-smartpros-bootloader.sh /src/docker/brick-boot/Dockerfile "$BOOT/plastron/"
# The closed part is in neither the image nor these sources: the image
# links to it on the card's boot partition, where ZyperOS Installer puts
# each player's own copy. Its package is marked not to be redistributed, so
# legal-info leaves its files out
cat > "$OUTPUT/legal-info/PROPRIETARY.txt" <<-EOT
	The $DEVICE_NAME needs one closed part that is not ours. It is in
	neither its image nor these sources: the image only links to it in the
	card's boot partition (closed/), where ZyperOS Installer puts each
	player's own copy, fetched from where it is published:

	- Arm's Mali-G57 user-space driver (EGL, OpenGL ES, GBM and a Vulkan ICD
	  in libmali.so.0.32.0, r32p0-01eac1), with no license of its own, byte
	  for byte the one TrimUI's firmware 1.0.1 for the Smart Pro S carries,
	  as Knulli publishes it (github.com/knulli-cfw/mali-g57-sunxi-drivers at
	  fe75f26), checked against the sum plastron's build checks. Package
	  mali-g57.
	EOT
