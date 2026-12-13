/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RG35XXSP_GPIO_H
#define ZYPEROS_RG35XXSP_GPIO_H

/* The RG35XX SP's GPIO lines (src/device/devgpio.h), as plastron's
 * board/rg35xxsp/dts/sun50i-h700-anbernic-rg35xx-sp-zyperos.dts names them:
 * its rocknix-singleadc-joypad node's 17 keys (each active low, the unit's
 * own labels and codes, A and B as the unit wires them) and the sticks'
 * ADC mux, which the SP has no stick for but the tree still names. POWER is
 * the PMIC's own key and the volume keys the upstream SP tree's gpio-keys,
 * whose pins are in the kernel's sun50i-h700-anbernic-rg35xx-sp.dts and not
 * restated here; the lid switch is the same tree's. */
#include "devgpio.h"

static const dev_gpio RG35XXSP_GPIO[] = {
	{   6, "PA6", "GPIO DPAD-UP",    DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_UP },
	{ 128, "PE0", "GPIO DPAD-DOWN",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_DOWN },
	{   8, "PA8", "GPIO DPAD-LEFT",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_LEFT },
	{   9, "PA9", "GPIO DPAD-RIGHT", DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_RIGHT },
	/* The unit's labels and codes disagree on A and B: the pad wired to
	 * PA0 says "BTN-A" and reports BTN_B, and PA1 the other way; the
	 * codes are what the launcher sees, so the keys are as they are */
	{   0, "PA0", "GPIO BTN-A",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_BACK },
	{   1, "PA1", "GPIO BTN-B",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_ACCEPT },
	{   3, "PA3", "GPIO BTN-X",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_X },
	{   2, "PA2", "GPIO BTN-Y",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_Y },
	{  12, "PA12", "BTN_TR",         DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_R1 },
	{   7, "PA7", "BTN_TR2",         DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_R2 },
	{  10, "PA10", "BTN_TL",         DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_L1 },
	{  11, "PA11", "BTN_TL2",        DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_L2 },
	{   5, "PA5", "GPIO BTN-SELECT", DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_SELECT },
	{   4, "PA4", "GPIO BTN-START",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_START },
	{ 131, "PE3", "GPIO BTN-MENU",   DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_MENU },
	{ 136, "PE8", "BTN_THUMBL",      DEV_GPIO_OTHER, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_NONE },
	{ 137, "PE9", "BTN_THUMBR",      DEV_GPIO_OTHER, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_NONE },
	/* The sticks' ADC mux: the SP has no stick (amux-count = 0), the
	 * unit's tree names both pins all the same */
	{ 257, "PI1", "amux-a",          DEV_GPIO_OTHER, false, true, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
	{ 258, "PI2", "amux-b",          DEV_GPIO_OTHER, false, true, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
};

#endif
