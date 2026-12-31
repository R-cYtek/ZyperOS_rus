/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for the Smart Pro S's power chip at a start: the BSP driver's
 * whole set-up of it (measure-start-driver.c) with the kernel patch on it
 * (linux/patches/0013-...patch), as driver.c, run on a chip of 256 registers
 * with the numbers of the board's own device tree (tree.h). The patch turns two
 * of the chip's measurements on, and that is all it may do: each register after
 * a start is held to its number here, the charge's voltage and currents and the
 * thermistor's limits among them, and every other register to what it was. The
 * driver has a branch of its own for a gauge over 60%, which starts the gauge
 * afresh or clears a mark (register 0Ch), so a start is run on both sides of it.
 * plastron's `make measure-start-check` builds the parts and runs this; no
 * Docker, no kernel, no device. Every check states the rule it holds.
 */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* What the kernel's headers and the driver's own give its part */
typedef uint32_t u32;
typedef struct { int counter; } atomic_t;
#define atomic_set(v, i)            ((v)->counter = (i))
#define BIT(n)                      (1u << (n))
#define GENMASK(h, l)               (((1u << ((h) - (l) + 1)) - 1) << (l))
#define clamp_val(v, lo, hi)        ((v) > (hi) ? (hi) : (v))
#define DIVIDE_BY_64(n)             (((n) >> 6) << 6)
#define PMIC_ERR(...)               ((void)0)
#define PMIC_INFO(...)              ((void)0)
#define PMIC_WARN(...)              ((void)0)
#define PMIC_DEV_ERR(...)           ((void)0)
#define PMIC_DEV_DEBUG(...)         ((void)0)
#define POWER_SUPPLY_STATUS_CHARGING 1
#define AXP2202_MASK_BAT_STAT       BIT(3)
#define AXP2202_TS_ENABLE_MARK      BIT(4)
#define AXP2202_JEITA_ENABLE_MARK   BIT(0)
enum {
	AXP2202_CHRG_CTRL1_TGT_4_0V = 0, AXP2202_CHRG_CTRL1_TGT_4_1V, AXP2202_CHRG_CTRL1_TGT_4_2V,
	AXP2202_CHRG_CTRL1_TGT_4_35V, AXP2202_CHRG_CTRL1_TGT_4_4V, AXP2202_CHRG_CTRL1_TGT_5_0V = 7,
};
/* bsp/include/power/axp2101.h's addresses */
enum {
	AXP2202_COMM_STAT0 = 0x00, AXP2202_CURVE_CHECK = 0x0c, AXP2202_GAUGE_THLD = 0x1b,
	AXP2202_TS_CFG = 0x50, AXP2202_VLTF_CHG = 0x54, AXP2202_VHTF_CHG = 0x55, AXP2202_VLTF_WORK = 0x56,
	AXP2202_VHTF_WORK = 0x57, AXP2202_JEITA_CFG = 0x58, AXP2202_JEITA_CV_CFG = 0x59, AXP2202_JEITA_COOL = 0x5a,
	AXP2202_JEITA_WARM = 0x5b, AXP2202_IPRECHG_CFG = 0x61, AXP2202_ICC_CFG = 0x62, AXP2202_ITERM_CFG = 0x63,
	AXP2202_VTERM_CFG = 0x64, AXP2202_CHGLED_CFG = 0x70, AXP2202_GAUGE_SOC = 0xa4, AXP2202_ADC_CH_EN0 = 0xc0,
	AXP2202_VBAT_H = 0xc4,
};

/* The chip */
struct regmap { unsigned int regs[256]; };
static int regmap_read(struct regmap *map, unsigned int reg, void *val) /* int or unsigned: the driver has both */
{
	*(unsigned int *)val = map->regs[reg];
	return 0;
}
static int regmap_write(struct regmap *map, unsigned int reg, unsigned int val)
{
	map->regs[reg] = val & 0xff;
	return 0;
}
static int regmap_update_bits(struct regmap *map, unsigned int reg, unsigned int mask, unsigned int val)
{
	return regmap_write(map, reg, (map->regs[reg] & ~mask) | (val & mask));
}
static int regmap_bulk_read(struct regmap *map, unsigned int reg, uint8_t *data, int n)
{
	for (int i = 0; i < n; i++) data[i] = (uint8_t)map->regs[reg + i];
	return 0;
}

/* The board's device tree: its battery node's numbers, by name (tree.h) */
struct device_node { const char *unused; };
struct device { struct device_node *of_node; };
static const struct { const char *name; u32 value; } tree[] = {
#include "tree.h"
};
static bool of_device_is_available(const struct device_node *np) { return np != NULL; }
static bool of_find_property(const struct device_node *np, const char *name, int *len)
{
	(void)np;
	(void)len;
	return !strcmp(name, "#cooling-cells");
}
static u32 tree_u32(const char *name, u32 none)
{
	for (size_t i = 0; i < sizeof tree / sizeof *tree; i++)
		if (!strcmp(tree[i].name, name)) return tree[i].value;
	return none;
}
#define AXP_OF_PROP_READ(name, none) (axp_config->name = tree_u32(#name, none)) /* axp2202_charger.h's, on tree.h */

static bool of_property_read_bool(const struct device_node *np, const char *name)
{
	(void)np;
	(void)name;
	return false;
}

/* The driver's parts that are not run here: the model is in the chip already */
struct delayed_work { int unused; };
struct power_supply;
struct wakeup_source;
union power_supply_propval { int intval; };
struct axp2202_bat_power;
static int axp2202_model_update_check(struct regmap *map) { (void)map; return 1; }
static int axp2202_model_update(struct axp2202_bat_power *p) { (void)p; return 0; }
static int bat_status, gauge_resets; /* what the battery is said to do, and the times the gauge was started afresh */
static int axp2202_reset_mcu(struct axp2202_bat_power *p) { (void)p; gauge_resets++; return 0; }
static int _axp2202_get_bat_status(struct axp2202_bat_power *p, union power_supply_propval *v)
{
	(void)p;
	v->intval = bat_status;
	return 0;
}

#include "driver.c"

static int checks, failed;

static void check(int ok, const char *rule, unsigned int reg, unsigned int was, unsigned int is)
{
	checks++;
	if (!ok) {
		failed++;
		fprintf(stderr, "FAIL: %s (register %02x was %02x, is %02x)\n", rule, reg, was, is);
	}
}

/* What a start leaves in the chip: these bits of these registers, whatever
 * they were. The thermistor's limits are the ones a Brick reads under TrimUI's
 * own system, whose tree has the same lines */
static const struct { unsigned int reg, mask, val; const char *rule; } start[] = {
	{ 0x62, 0x3f, 0x0f, "the charge current is the tree's 1000 mA, 15 steps of 64" },
	{ 0x64, 0x07, 0x02, "the charge ends at 4.2 V" },
	{ 0x61, 0x0f, 0x02, "an empty battery is charged with 128 mA first" },
	{ 0x63, 0x0f, 0x02, "the charge ends at 128 mA" },
	{ 0x50, 0x13, 0x02, "the thermistor's current is 50 uA and its watch as TrimUI's kernel sets it" },
	{ 0x54, 0xff, 0x2b, "no charge under 0 C, 1390 mV" },
	{ 0x55, 0xff, 0x67, "no charge over 50 C, 206 mV" },
	{ 0x56, 0xff, 0x44, "no 5 V out under -10 C, 2190 mV" },
	{ 0x57, 0xff, 0x4b, "no 5 V out over 60 C, 150 mV" },
	{ 0x58, 0x01, 0x01, "less current in the cool" },
	{ 0x59, 0xf0, 0x50, "half of it" },
	{ 0x5a, 0xff, 0x2d, "from 16 C down, 722 mV" },
	{ 0x5b, 0xff, 0x18, "and from 52 C up, 196 mV" },
	{ 0x1b, 0xff, 0x00, "the gauge's two warnings are the tree's" },
	{ 0xc0, 0x10, 0x10, "the power chip's temperature is measured, as TrimUI's boot0 has it" },
	{ 0xc0, 0x20, 0x20, "the charge current is measured, as TrimUI's boot0 has it" },
};

/* The battery at a start: the driver believes a gauge over 60% only from
 * 3500 mV up. curve is what that leaves in register 0Ch, -1 for as it was */
static const struct { unsigned int gauge, mv; int status, curve, resets; } battery[] = {
	{ 50, 3800, POWER_SUPPLY_STATUS_CHARGING, -1, 0 },
	{ 88, 4100, POWER_SUPPLY_STATUS_CHARGING, 0x00, 0 },
	{ 88, 3400, POWER_SUPPLY_STATUS_CHARGING, 0x81, 1 },
	{ 88, 3400, 0, -1, 0 },
};

int main(void)
{
	/* The measurements a start can find: none, the data sheet's default,
	 * TrimUI's on this handheld, TrimUI's boot0's, all */
	static const unsigned int found[] = { 0x00, 0x03, 0x31, 0x33, 0xff };
	static const unsigned int others[] = { 0x00, 0xff, 0x5a };
	struct device_node node = { "" };
	struct device dev = { &node };
	size_t i, k, l, n;

	for (i = 0; i < sizeof found / sizeof *found; i++)
		for (k = 0; k < sizeof others / sizeof *others; k++)
			for (l = 0; l < sizeof battery / sizeof *battery; l++) {
				struct regmap was, chip;
				struct axp2202_bat_power bat;
				unsigned int reg;

				for (reg = 0; reg < 256; reg++) was.regs[reg] = others[k];
				was.regs[0x00] = 0x28;	/* a battery and a cable in */
				was.regs[0xa4] = battery[l].gauge;
				was.regs[0xc4] = battery[l].mv >> 8;
				was.regs[0xc5] = battery[l].mv & 0xff;
				was.regs[0xc0] = found[i];
				chip = was;
				memset(&bat, 0, sizeof bat);
				bat.dev = &dev;
				bat.regmap = &chip;
				bat_status = battery[l].status;
				gauge_resets = 0;
				check(!axp2202_bat_dt_parse(&node, &bat.dts_info) && !axp2202_init_chip(&bat), "the chip is set up", 0, 0, 0);
				check(gauge_resets == battery[l].resets, "the gauge starts afresh only over 60% under 3500 mV on a charger",
				      0xa4, battery[l].gauge, chip.regs[0xa4]);

				for (reg = 0; reg < 256; reg++) {
					unsigned int mask = 0;

					for (n = 0; n < sizeof start / sizeof *start; n++)
						if (start[n].reg == reg) {
							mask |= start[n].mask;
							check((chip.regs[reg] & start[n].mask) == start[n].val, start[n].rule, reg,
							      was.regs[reg], chip.regs[reg]);
						}
					if (reg == 0x0c && battery[l].curve >= 0) {
						mask = 0xff;
						check((int)chip.regs[reg] == battery[l].curve, "the gauge's mark is the driver's own", reg,
						      was.regs[reg], chip.regs[reg]);
					}
					check(!((chip.regs[reg] ^ was.regs[reg]) & ~mask),
					      reg == 0xc0 ? "the thermistor's, the battery's and the cable's measurements stay as they are"
					                  : "a start changes nothing else in the chip",
					      reg, was.regs[reg], chip.regs[reg]);
				}
			}

	printf("smartpros measure-start-check: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
