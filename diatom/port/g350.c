/* SPDX-License-Identifier: MPL-2.0 */
/* BatleXP G350 port: the GKD Pixel 2's (port/pixel2.c), whose RK3326,
 * Panfrost, KMS flip thread, PWM0 rumble motor, RK817 sound and levels it
 * shares, with the G350's keys and dual analog sticks as our G350 device tree
 * sends them (A on BTN_EAST, B on BTN_SOUTH, M on BTN_MODE at gpio3 PC5) and
 * its folder on the card. Its panel scans 640x480 landscape, so pixel2.c's
 * turn (mode.h > mode.w) is automatically none here.
 *
 * Its two sticks (RK_STICKS 1): the joypad reports ABS_X, ABS_Y, ABS_RX and
 * ABS_RY (mapped via amux-channel-mapping = <2 0 1 3> and invert-absx/y/rx),
 * read as the RetroPad's analog sticks, and L3 and R3 as BTN_THUMBL and
 * BTN_THUMBR. Left stick as d-pad uses G350_STICK_DEAD.
 *
 * Headphone jack detection is on (RK_JACK 1): speaker uses RK817 SPKO (SPK)
 * and headphones use HPOL/HPOR (HP) switched by jackswitch on gpio2 PC6.
 *
 * DDR ceiling is on (RK_DMC 1): the G350 stock tree enables 528/666/786 MHz
 * and its ddr_timing matches px30_default_timing byte-for-byte, so board/g350
 * runs the 328/528/666 MHz DMC table with vertical-blank switching. */
#define RK_PORT          "g350"
#include "../../src/device/g350_input.h"
#define RK_KEYS          G350_KEYS
#define RK_STICKS        1
#define RK_STICK_DEAD    G350_STICK_DEAD
#define RK_DMC           1
#define RK_JACK          1
/* Match src/device/g350_levels.h: change one, change the other */
#define RK_LEVELS        1
#define SPK_ATT_TOP      0
#define SPK_ATT_BOTTOM   97
#define HP_ATT_TOP       7
#define HP_ATT_BOTTOM    188

#include "pixel2.c"
