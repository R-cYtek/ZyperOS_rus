/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RGB20S_GPIO_H
#define ZYPEROS_RGB20S_GPIO_H

/* The Powkiddy RGB20S's GPIO lines (src/device/devgpio.h): the R36S's
 * tree's, which it boots (r36s_gpio.h), FN's key on its pin too, but for
 * GPIO0_B7. That is the OTG port's 5 V switch on the R36S (vcc_host) and
 * the rumble motor's line on the RGB20S: its board's overlay turns vcc_host
 * off and PWM0 on, which takes the pin in its function 1 (pwm0_pin) and
 * drives the motor for the joypad (plastron's board/r36s/overlays/
 * board-rgb20s.dts). Its OTG port has a fixed 5 V with no line of its own
 * (vbus_otg, the same overlay). */
#include "r36s_gpio.h"

static const dev_gpio RGB20S_GPIO[] = {
	R36S_GPIO_BEFORE_FN,
	{  68, "gpio2 PA4", "BTN_FN",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_MENU },
	R36S_GPIO_BEFORE_5V,
	{  15, "gpio0 PB7", "motor (pwm0_pin)", DEV_GPIO_POWER, true, false, DEV_PULL_NONE, "PWM0", IN_NONE },
	R36S_GPIO_AFTER_5V,
};

#endif
