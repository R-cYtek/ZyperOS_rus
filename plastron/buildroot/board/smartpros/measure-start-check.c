/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for the Smart Pro S's power chip at a start: the BSP driver's
 * whole set-up of it (measure-start-driver.c) and the parts of three files that
 * share the chip with it (measure-start-shared.c), with the kernel patches on them
 * (linux/patches/0013 and 0014), run on a chip of 256 registers with the numbers
 * of the board's own device tree (tree.h).
 *
 * The first patch turns two of the chip's measurements on. That is all it may do:
 * each register after a start is held to its number here, the charge's voltage and
 * currents and the thermistor's limits among them, and every other register to
 * what it was, the thermistor's own measurement too. The driver has a branch of its
 * own for a gauge over 60%, which starts the gauge afresh or clears a mark (register
 * 0Ch), so a start is run on both sides of it.
 *
 * The second patch puts one lock around a channel's select and the reads of its
 * data. The battery's and the USB driver's temperature share both, and either can be
 * read while the other is: here the one runs at each moment of the other's.
 *
 * plastron's `make measure-start-check` builds the parts and runs this; no
 * Docker, no kernel, no device. Every check states the rule it holds.
 */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* What the kernel's headers and the driver's own give its part */
typedef uint32_t u32;
typedef struct { int counter; } atomic_t;
#define atomic_set(v, i)            ((v)->counter = (i))
#define BIT(n)                      (1u << (n))
#define GENMASK(h, l)               (((1u << ((h) - (l) + 1)) - 1) << (l))
#define clamp_val(v, lo, hi)        ((v) > (hi) ? (hi) : (v))
#define DIVIDE_BY_64(n)             (((n) >> 6) << 6)
#define EXPORT_SYMBOL(name)         struct regmap
#define IRQF_ONESHOT                0
#define IRQF_SHARED                 0
#define PMIC_DEBUG(...)             ((void)0)
#define PMIC_ERR(...)               ((void)0)
#define PMIC_INFO(...)              ((void)0)
#define PMIC_WARN(...)              ((void)0)
#define PMIC_DEV_ERR(...)           ((void)0)
#define PMIC_DEV_INFO(...)          ((void)0)
#define PMIC_DEV_DEBUG(...)         ((void)0)
#define POWER_SUPPLY_STATUS_CHARGING 1
#define AXP2202_MASK_BAT_STAT       BIT(3)
#define AXP2202_TS_ENABLE_MARK      BIT(4)
#define AXP2202_JEITA_ENABLE_MARK   BIT(0)
#define AXP2202_ADC_TS_SEL          0x00
#define AXP2202_ADC_TDIE_SEL        0x01
enum {
	AXP2202_CHRG_CTRL1_TGT_4_0V = 0, AXP2202_CHRG_CTRL1_TGT_4_1V, AXP2202_CHRG_CTRL1_TGT_4_2V,
	AXP2202_CHRG_CTRL1_TGT_4_35V, AXP2202_CHRG_CTRL1_TGT_4_4V, AXP2202_CHRG_CTRL1_TGT_5_0V = 7,
};
/* bsp/include/power/axp2101.h's addresses */
enum {
	AXP2202_COMM_STAT0 = 0x00, AXP2202_COMM_FAULT = 0x08, AXP2202_CURVE_CHECK = 0x0c, AXP2202_GAUGE_THLD = 0x1b,
	AXP2202_TS_CFG = 0x50, AXP2202_VLTF_CHG = 0x54, AXP2202_VHTF_CHG = 0x55, AXP2202_VLTF_WORK = 0x56,
	AXP2202_VHTF_WORK = 0x57, AXP2202_JEITA_CFG = 0x58, AXP2202_JEITA_CV_CFG = 0x59, AXP2202_JEITA_COOL = 0x5a,
	AXP2202_JEITA_WARM = 0x5b, AXP2202_TS_CFG_DATA_H = 0x5c, AXP2202_TS_CFG_DATA_L = 0x5d, AXP2202_IPRECHG_CFG = 0x61,
	AXP2202_ICC_CFG = 0x62, AXP2202_ITERM_CFG = 0x63, AXP2202_VTERM_CFG = 0x64, AXP2202_CHGLED_CFG = 0x70,
	AXP2202_GAUGE_SOC = 0xa4, AXP2202_ADC_CH_EN0 = 0xc0, AXP2202_VBAT_H = 0xc4, AXP2202_ADC_DATA_SEL = 0xcd,
	AXP2202_ADC_DATA_H = 0xce,
};

static int checks, failed;
static void check(int ok, const char *rule, unsigned int reg, unsigned int was, unsigned int is)
{
	checks++;
	if (!ok) {
		failed++;
		fprintf(stderr, "FAIL: %s (register %02x was %02x, is %02x)\n", rule, reg, was, is);
	}
}

/* The chip. Its converter's data (CEh, CFh) is that of the channel CDh selects,
 * from the driver's own wait after the select on; before it, another channel's or
 * an old number. A pin with no current in it reads 0 */
struct regmap {
	unsigned int regs[256];
	unsigned int pin, then;	/* at the thermistor's pin, in the data's half millivolts: a first conversion and the next */
	unsigned int die;	/* the data of the chip's own temperature, 0 where that channel has never run */
	int pins;		/* the pin's conversions until now */
	int reads, fail;	/* the reads until now, and the one of them that fails, 0 for none */
};
static struct regmap *bus;

/* The other driver's reading: at the cut-th moment of the one that is looked at it
 * wants to run, and does, all of it, unless a lock keeps it waiting until its end */
static void (*other)(void);
static int moments, cut, others_run;
static bool inside, waits;
struct mutex { bool ready, held; };
static int locks_made;
static void other_runs(void)
{
	inside = true;
	waits = false;
	others_run++;
	other();
	inside = false;
}
static void moment(const struct mutex *held)
{
	static const struct mutex *lock; /* the lock that is held now */

	if (held) lock = held;
	if (lock && !lock->held) lock = NULL;
	if (inside || !other) return;
	if (++moments == cut) waits = true;
	if (waits && !lock) other_runs();
}
static void mutex_init(struct mutex *m) { *m = (struct mutex) { .ready = true }; locks_made++; }
static void mutex_lock(struct mutex *m)
{
	moment(NULL);
	check(m->ready && !m->held, "the lock is there and free", 0, m->ready, m->held);
	m->held = true;
	moment(m);
}
static void mutex_unlock(struct mutex *m)
{
	moment(NULL);
	check(m->held, "the lock is held until it is let go", 0, 0, m->held);
	m->held = false;
	moment(NULL);
}
static void mdelay(int ms)
{
	unsigned int *r = bus->regs, data = bus->die;

	moment(NULL);
	if (ms >= 1) {
		if (!(r[0xcd] & 0x03))
			data = !(r[0xc0] & 0x02) ? r[0x5c] << 8 | r[0x5d] : !(r[0x50] & 0x0c) ? 0 : bus->pins++ ? bus->then : bus->pin;
		r[0xce] = data >> 8 & 0x3f;
		r[0xcf] = data & 0xff;
	}
	moment(NULL);
}
static bool read_fails(struct regmap *map, unsigned int reg)
{
	moment(NULL);
	if (inside) return false;
	map->reads++;
	(void)reg;
	return map->reads == map->fail;
}
static int regmap_read(struct regmap *map, unsigned int reg, void *val) /* int or unsigned: the driver has both */
{
	if (read_fails(map, reg)) return -EIO;
	*(unsigned int *)val = map->regs[reg];
	return 0;
}
static int regmap_write(struct regmap *map, unsigned int reg, unsigned int val)
{
	/* A fault (08h) is cleared by a 1 written to it, set by the chip alone */
	map->regs[reg] = reg == AXP2202_COMM_FAULT ? map->regs[reg] & ~val & 0xff : val & 0xff;
	return 0;
}
/* The kernel's: update_bits writes nothing where nothing would change, write_bits writes */
static int regmap_update_bits(struct regmap *map, unsigned int reg, unsigned int mask, unsigned int val)
{
	if (read_fails(map, reg)) return -EIO;
	return (map->regs[reg] & mask) == (val & mask) ? 0 : regmap_write(map, reg, (map->regs[reg] & ~mask) | (val & mask));
}
static int regmap_bulk_read(struct regmap *map, unsigned int reg, uint8_t *data, int n)
{
	if (read_fails(map, reg)) return -EIO;
	for (int i = 0; i < n; i++) data[i] = (uint8_t)map->regs[reg + i];
	return 0;
}

/* The board's device tree: its battery node's numbers, by name (tree.h) */
struct device_node { const char *unused; };
struct device { struct device_node *of_node; struct device *parent; void *drvdata; };
static void *dev_get_drvdata(const struct device *dev) { return dev->drvdata; }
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

/* The drivers' parts that are not run here: the battery's model is in the chip
 * already */
struct delayed_work { int unused; };
struct extcon_dev;
struct axp_gpio_para { int unused; };
struct power_supply { void *drvdata; };
struct wakeup_source;
union power_supply_propval { int intval; };
struct axp2202_bat_power;
struct axp_config_info;
static void *power_supply_get_drvdata(const struct power_supply *ps) { return ps->drvdata; }
static int axp_vts_to_temp(int mv, const struct axp_config_info *c) { (void)c; return mv; } /* mV as they are: the table is not run here */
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
struct mfd_cell;
struct regmap_config;
struct regmap_irq_chip;
struct regmap_irq_chip_data;
struct axp20x_dev;
static struct axp20x_dev *axp20x_pm_power_off;
static void (*pm_power_off)(void);
static void axp20x_power_off(void) { }
static void axp_sysfs_init(struct axp20x_dev *chip) { (void)chip; }
static int regmap_add_irq_chip(struct regmap *map, int irq, int flags, int base, const struct regmap_irq_chip *c, struct regmap_irq_chip_data **d)
{
	(void)map, (void)irq, (void)flags, (void)base, (void)c, (void)d;
	return 0;
}
static void regmap_del_irq_chip(int irq, struct regmap_irq_chip_data *d) { (void)irq, (void)d; }
static int mfd_add_devices(struct device *dev, int id, const struct mfd_cell *cells, int n, void *mem, int base, void *domain)
{
	(void)dev, (void)id, (void)cells, (void)n, (void)mem, (void)base, (void)domain;
	check(locks_made == 1, "the chip's lock is made before its drivers start", 0, 0, 0);
	return 0;
}

#include "bsp/drivers/power/include/axp2101.h"
#include "bsp/drivers/power/mfd/axp2101.c"
#include "bsp/drivers/power/supply/axp2202_battery.c"
#include "bsp/drivers/power/supply/axp2202_usb_power.c"

/* The chip's two drivers here: they hang on the one device, as on the board */
static struct axp20x_dev shared;
static struct device_node node = { "" };
static struct device chip_dev = { .drvdata = &shared }, bat_dev = { &node, &chip_dev, NULL }, usb_dev = { &node, &chip_dev, NULL };
static struct axp2202_bat_power bat;
static struct axp2202_usb_power usb;
static struct power_supply bat_file = { &bat }, usb_file = { &usb };

static void on_chip(struct regmap *chip)
{
	memset(&bat, 0, sizeof bat);
	memset(&usb, 0, sizeof usb);
	bat.dev = &bat_dev;
	usb.dev = &usb_dev;
	bat.regmap = usb.regmap = bus = chip;
}

/* The two files, and what each has to say: the pin's mV, and the chip's tenths of a degree */
static union power_supply_propval bat_temp, usb_temp;
static void read_bat(void) { bat_temp.intval = axp2202_get_temp(&bat_file, &bat_temp) ? -1 : bat_temp.intval; }
static void read_usb(void) { usb_temp.intval = axp2202_get_ic_temp(&usb_file, &usb_temp) ? -1 : usb_temp.intval; }
static int die_tenths(const struct regmap *chip) { return (753 - (int)chip->die) * 1000 / 173; }

/* One of the two files is read, and at each moment of it the other one */
static void one_at_a_time(void)
{
	static const unsigned int dies[] = { 0, 693 };
	void (*const files[])(void) = { read_bat, read_usb };

	for (size_t f = 0; f < 2; f++)
	for (size_t d = 0; d < 2; d++) {
		int all = 0;

		cut = 0;
		do {
			struct regmap chip = { .regs = { [0x50] = 0x0e, [0xc0] = 0x33, [0xcd] = 0x02 }, .pin = 856, .then = 856, .die = dies[d] };

			on_chip(&chip);
			other = files[!f];
			moments = others_run = 0;
			bat_temp.intval = usb_temp.intval = -1;
			files[f]();
			if (!cut) all = moments;
			other = NULL;
			check(others_run == !!cut && !waits, "the other file is read once, and not for ever waiting", 0, 0, 0);
			check((f && !cut) || bat_temp.intval == 428, "the battery's file has the pin's number, whoever reads the chip's", 0xcd, 0, chip.regs[0xcd]);
			check((!f && !cut) || usb_temp.intval == die_tenths(&chip), "the chip's file has its own number, whoever reads the battery's",
			      0xcd, 1, chip.regs[0xcd]);
		} while (++cut <= all);
		check(all > 4, "a reading has its moments", 0, 0, 0);
	}
	cut = 0;
}

/* What a start leaves in the chip: these bits of these registers, whatever
 * they were. The thermistor's limits are the ones a Brick reads under TrimUI's
 * own system, whose tree has the same lines */
typedef struct { unsigned int reg, mask, val; const char *rule; } after;
static const after start[] = {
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

/* One register after a start held to the rules of a list; the bits they name */
static unsigned int held(const after *rules, size_t count, unsigned int reg, const struct regmap *was, const struct regmap *chip)
{
	unsigned int mask = 0;

	for (size_t n = 0; n < count; n++)
		if (rules[n].reg == reg) {
			mask |= rules[n].mask;
			check((chip->regs[reg] & rules[n].mask) == rules[n].val, rules[n].rule, reg, was->regs[reg], chip->regs[reg]);
		}
	return mask;
}

static void starts(void)
{
	/* The measurements a start can find: none, the data sheet's default,
	 * TrimUI's on this handheld, TrimUI's boot0's, all */
	static const unsigned int found[] = { 0x00, 0x03, 0x31, 0x33, 0xff };
	static const unsigned int others[] = { 0x00, 0xff, 0x5a };
	size_t i, k, l;

	for (i = 0; i < sizeof found / sizeof *found; i++)
	for (k = 0; k < sizeof others / sizeof *others; k++)
	for (l = 0; l < sizeof battery / sizeof *battery; l++) {
		struct regmap was = { .pin = 0 }, chip;
		unsigned int reg;

		for (reg = 0; reg < 256; reg++) was.regs[reg] = others[k];
		was.regs[0x00] = 0x28;	/* a battery and a cable in */
		was.regs[0xa4] = battery[l].gauge;
		was.regs[0xc4] = battery[l].mv >> 8;
		was.regs[0xc5] = battery[l].mv & 0xff;
		was.regs[0xc0] = found[i];
		chip = was;
		on_chip(&chip);
		bat_status = battery[l].status;
		gauge_resets = 0;
		check(!axp2202_bat_dt_parse(&node, &bat.dts_info) && !axp2202_init_chip(&bat), "the chip is set up", 0, 0, 0);
		check(gauge_resets == battery[l].resets, "the gauge starts afresh only over 60% under 3500 mV on a charger",
		      0xa4, battery[l].gauge, chip.regs[0xa4]);

		for (reg = 0; reg < 256; reg++) {
			unsigned int mask = held(start, sizeof start / sizeof *start, reg, &was, &chip);

			if (reg == 0x0c && battery[l].curve >= 0) {
				mask = 0xff;
				check((int)chip.regs[reg] == battery[l].curve, "the gauge's mark is the driver's own", reg,
				      was.regs[reg], chip.regs[reg]);
			}
			check(!((chip.regs[reg] ^ was.regs[reg]) & ~mask),
			      reg == 0xc0 ? "every other measurement stays as it is, the thermistor's too" : "a start changes nothing else in the chip",
			      reg, was.regs[reg], chip.regs[reg]);
		}
	}
}

int main(void)
{
	shared.irq = 1;
	check(!axp20x_device_probe(&shared), "the chip's core starts", 0, 0, 0);
	one_at_a_time();
	starts();

	printf("smartpros measure-start-check: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
