#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Assemble out/g350-sdcard.img: the Pixel 2's RK3326 U-Boot (u-boot-px2.bin),
# BatleXP G350 boot script, device trees, panel overlays (panel-0 ST7703 and
# panel-1 NV3051D), and A/B root slots.
set -eu
BOARD_DIR=$(dirname "$0")

cp "$BOARD_DIR/../px2/bootloader/u-boot-px2.bin" "$BINARIES_DIR/"
cp "$BOARD_DIR/g350-boot.txt" "$BINARIES_DIR/"
cp "$BOARD_DIR"/overlays/panel-*.dtbo "$BINARIES_DIR/"
sh "$BR2_EXTERNAL_PX2_PATH/board/zyperos/post-image-slots.sh" "$BOARD_DIR" "$BOARD_DIR/boot-slots.cmd"
