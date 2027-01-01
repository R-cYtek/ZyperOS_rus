/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for the Smart Pro S's battery percentage and status: the BSP
 * driver's own functions (battery-level-driver.c) with the kernel patch on
 * them (linux/patches/0012-...patch), as driver.c, and the percentage its
 * device tree names for a full charge (TREE_FULL_SOC), run here on what a
 * unit's battery log held through two charges and the hours after them.
 * plastron's `make battery-level-check` builds driver.c and runs this; no
 * Docker, no kernel, no device. Every check states the rule it holds, so a
 * failure says which one broke.
 */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* What the kernel's headers and axp2202_charger.h give the driver's part */
typedef uint32_t u32;
typedef struct { int counter; } atomic_t;
#define BIT(n)                      (1u << (n))
#define DIV_ROUND_CLOSEST(x, d)     (((x) + (d) / 2) / (d))
#define PMIC_DEBUG(...)             ((void)0)
#define PMIC_INFO(...)              ((void)0)
#define AXP2202_SOC_MAX             (100)
/* (0) in the kernel's header. A variable here, for one line of the driver's,
 * `data < AXP2202_SOC_MIN` on an unsigned `data`: with the constant cc says
 * that it is never true, and every other line keeps that warning */
static u32 axp2202_soc_min;
#define AXP2202_SOC_MIN             axp2202_soc_min
#define AXP2202_MASK_VBUS_STAT      BIT(5)
#define AXP2202_CHARGING_TRI        (0)
#define AXP2202_CHARGING_PRE        (1)
#define AXP2202_CHARGING_CC         (2)
#define AXP2202_CHARGING_CV         (3)
#define AXP2202_CHARGING_DONE       (4)
#define AXP2202_CHARGING_NCHG       (5)

/* include/linux/power_supply.h's order */
enum {
	POWER_SUPPLY_STATUS_UNKNOWN = 0,
	POWER_SUPPLY_STATUS_CHARGING,
	POWER_SUPPLY_STATUS_DISCHARGING,
	POWER_SUPPLY_STATUS_NOT_CHARGING,
	POWER_SUPPLY_STATUS_FULL,
};
enum power_supply_property { POWER_SUPPLY_PROP_STATUS };
union power_supply_propval { int intval; };

/* The chip's registers the driver's part reads, by their addresses */
enum { AXP2202_COMM_STAT0 = 0x00, AXP2202_COMM_STAT1 = 0x01, AXP2202_CURVE_CHECK = 0x0b, AXP2202_GAUGE_SOC = 0xa4 };
struct regmap { unsigned int regs[256]; int error; };
/* 0, or an error under it, as the kernel's: the driver looks for no other */
static int regmap_read(struct regmap *map, unsigned int reg, unsigned int *val)
{
	if (map->error < 0) return map->error;
	*val = map->regs[reg];
	return 0;
}

/* The device tree: the one line the patch reads */
struct device_node { bool named; u32 value; };
struct device { struct device_node *of_node; };
static __attribute__((unused)) int of_property_read_u32(const struct device_node *np, const char *name, u32 *out)
{
	if (!np->named || strcmp(name, "pmu_bat_full_soc")) return -EINVAL;
	*out = np->value;
	return 0;
}

struct delayed_work { int unused; };
struct wakeup_source;
struct axp_config_info { int unused; };
static int axp2202_bat_dt_parse(struct device_node *node, struct axp_config_info *config)
{
	(void)node;
	(void)config;
	return 0;
}

struct power_supply { void *drv; };
static void *power_supply_get_drvdata(struct power_supply *psy) { return psy->drv; }
static int power_supply_get_property(struct power_supply *psy, enum power_supply_property prop,
				     union power_supply_propval *val)
{
	(void)psy;
	(void)prop;
	(void)val;
	return -ENODEV;
}

#include "driver.c"

static int checks, failed;

static void check(int ok, const char *rule, int gauge, int shown)
{
	checks++;
	if (!ok) {
		failed++;
		fprintf(stderr, "FAIL: %s (the gauge %d, shown %d)\n", rule, gauge, shown);
	}
}

static struct regmap chip;
static struct device_node node;
static struct device dev = { &node };
static struct axp2202_bat_power bat;
static struct power_supply psy = { &bat };

/* The driver as it starts on a tree that names this percentage; -1 none */
static void start(int full)
{
	memset(&chip, 0, sizeof chip);
	memset(&bat, 0, sizeof bat);
	node.named = full >= 0;
	node.value = (u32)full;
	bat.dev = &dev;
	bat.regmap = &chip;
	axp2202_bat_parse_device_tree(&bat);
}

/* The chip: the gauge's percentage, the charger's state, the cable */
static void put(int soc, int state, bool cable)
{
	chip.regs[AXP2202_GAUGE_SOC] = (unsigned int)soc;
	chip.regs[AXP2202_COMM_STAT1] = (unsigned int)state;
	chip.regs[AXP2202_COMM_STAT0] = cable ? 0x28 : 0x08;
}

static int shown(void)
{
	union power_supply_propval val = { -1 };

	return axp2202_get_soc(&psy, &val) ? -1 : val.intval;
}

static int status(void)
{
	union power_supply_propval val = { -1 };

	return axp2202_get_bat_status(&psy, &val) ? -1 : val.intval;
}

/* The gauge's percentages of one unit's battery log, a charge to 4.2 V with
 * the handheld on: 42% at 3.94 V when the cable went in, 88% from 4 h 14 min
 * on, and the same 88% three hours later, at 4.18 to 4.195 V all that time */
static const int charge[] = { 42, 43, 45, 46, 49, 50, 52, 54, 55, 58, 61, 64, 67, 70, 72, 73, 75, 76, 77, 78, 79,
                              80, 81, 82, 83, 84, 85, 85, 86, 86, 86, 86, 87, 87, 87, 88, 88, 88, 88, 88, 88, 88,
                              88, 88, 88, 88, 88, 88, 88, 88, 88, 88, 88, 88 };
/* And after a charge the chip called done, where the gauge is set to 100: off
 * the cable, 98 to 89% in 23 minutes at 4.06 to 4.08 V, then on down */
static const int after[] = { 100, 99, 98, 98, 95, 94, 93, 89, 87, 86, 85, 84, 83, 82, 81, 78, 76, 73, 71, 68, 67,
                             65, 61, 59, 57, 53, 50, 48, 45, 42 };

#define N(a) (sizeof(a) / sizeof *(a))

int main(void)
{
	size_t i;
	int soc, last, state;

	/* The charge, the handheld on: the charger holds 4.2 V to the end and
	 * never says it is done */
	start(TREE_FULL_SOC);
	last = 0;
	for (i = 0; i < N(charge); i++) {
		put(charge[i], charge[i] < 85 ? AXP2202_CHARGING_CC : AXP2202_CHARGING_CV, true);
		soc = shown();
		check(soc >= last, "the percentage never falls while the battery charges", charge[i], soc);
		check((status() == POWER_SUPPLY_STATUS_FULL) == (soc == 100), "Full with the cable in is 100%, and 100% is Full",
		      charge[i], soc);
		last = soc;
	}
	check(last == 100, "a battery three hours at 4.2 V on the charger is 100%", charge[N(charge) - 1], last);
	put(charge[0], AXP2202_CHARGING_CC, true);
	check(status() == POWER_SUPPLY_STATUS_CHARGING, "a battery that is half full on the charger is Charging", charge[0], shown());

	/* The cable out: still full, at 4.14 V at rest */
	put(88, AXP2202_CHARGING_NCHG, false);
	check(shown() == 100, "the battery is still full when the cable comes out", 88, shown());
	check(status() == POWER_SUPPLY_STATUS_DISCHARGING, "off the cable a full battery is Discharging", 88, shown());

	/* The charge the chip called done, and the gauge's way back from 100 */
	put(100, AXP2202_CHARGING_DONE, true);
	check(shown() == 100 && status() == POWER_SUPPLY_STATUS_FULL, "a charge the chip calls done is 100% and Full", 100, shown());
	put(87, AXP2202_CHARGING_DONE, true);
	check(shown() == 100 && status() == POWER_SUPPLY_STATUS_FULL,
	      "a charge the chip calls done a step under the tree's number is 100% too", 87, shown());
	/* The cable in while the gauge is on its way back from 100, the charger at
	 * its 4.2 V again: the same log has 99% at 4.195 V, five minutes after */
	for (soc = 88; soc <= 100; soc++) {
		put(soc, AXP2202_CHARGING_CV, true);
		check(shown() == 100 && status() == POWER_SUPPLY_STATUS_FULL,
		      "from the end of a charge up to the gauge's 100 it is 100% and Full with the cable in", soc, shown());
	}
	last = 100;
	for (i = 0; i < N(after); i++) {
		put(after[i], AXP2202_CHARGING_NCHG, false);
		soc = shown();
		check(soc <= last, "the percentage never rises off the cable", after[i], soc);
		if (after[i] >= 89)
			check(soc == 100, "a full battery does not lose 10% in the first 23 minutes", after[i], soc);
		last = soc;
	}

	/* The whole scale: both ends, no step back and none over two */
	last = 0;
	for (i = 0; i <= 100; i++) {
		put((int)i, AXP2202_CHARGING_NCHG, false);
		soc = shown();
		check(soc >= last && soc - last <= 2, "one step of the gauge is no step back and at most two", (int)i, soc);
		check(soc >= (int)i && soc <= 100, "the percentage is never under the gauge's nor over 100", (int)i, soc);
		last = soc;
	}
	put(0, AXP2202_CHARGING_NCHG, false);
	check(shown() == 0, "an empty battery is 0%", 0, shown());
	put(1, AXP2202_CHARGING_NCHG, false);
	check(shown() == 1, "the last percent is still shown", 1, shown());

	/* The gauge's slow way up from a reset (bit 7 of its curve register),
	 * the number the driver shows in place of the gauge's */
	put(60, AXP2202_CHARGING_CC, true);
	chip.regs[AXP2202_CURVE_CHECK] = 0x80 | 44;
	check(shown() == 50, "the number on its way up from a reset is of the same charge", 44, shown());

	/* What the probe asks before it resets a gauge that is wrong: the
	 * charger's own answer, whatever the percentage */
	start(TREE_FULL_SOC);
	for (soc = 61; soc < 100; soc++) {
		union power_supply_propval val = { -1 };

		put(soc, AXP2202_CHARGING_PRE, true);
		check(!_axp2202_get_bat_status(&bat, &val) && val.intval == POWER_SUPPLY_STATUS_CHARGING,
		      "a wrong gauge on the charger can still be reset at a start", soc, val.intval);
	}

	/* A tree with no line, or one that is no percentage under 100: the
	 * gauge's own number, and Full as the BSP has it */
	static const int none[] = { -1, 0, 100, 101 };
	for (i = 0; i < N(none); i++) {
		start(none[i]);
		for (soc = 0; soc <= 100; soc++)
			for (state = 0; state < 6; state++) {
				bool full = state == AXP2202_CHARGING_DONE;

				put(soc, state, true);
				check(shown() == ((full && soc == 99) ? 100 : soc), "without the line the percentage is the gauge's own",
				      soc, shown());
				check((status() == POWER_SUPPLY_STATUS_FULL) == (full || soc == 100),
				      "without the line only a finished charge or the gauge's 100 is Full", soc, shown());
			}
	}

	start(TREE_FULL_SOC);
	chip.error = -EIO;
	check(shown() == -1 && status() == -1, "a chip that cannot be read is an error, no percentage", -1, shown());

	printf("smartpros battery-level-check: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
