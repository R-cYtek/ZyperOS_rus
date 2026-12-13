# SPDX-License-Identifier: GPL-3.0-or-later
# What a release's sources carry of this board that Buildroot's legal-info
# cannot: what is built outside it. Sourced by scripts/release.sh, with
# SOURCES (legal-info/sources), DEVICE, DEVICE_NAME and OUTPUT set.
#
# The BatleXP G350 boots the Pixel 2's RK3326 U-Boot (u-boot-px2.bin): built
# outside Buildroot (make bootloader) and committed, so its source goes in
# from the Pixel 2's release-sources.sh. Its kernel is built in Buildroot.
. /src/buildroot/board/px2/release-sources.sh
