/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for the Smart Pro S's power chip at a start: the BSP driver's
 * whole set-up of it (measure-start-driver.c) and the parts of three files that
 * share the chip with it (measure-start-shared.c), with the kernel patches on them
 * (linux/patches/0013 to 0016), run on a chip of 256 registers with the numbers
 * of the board's own device tree (tree.h).
 *
 * The first patch turns two of the chip's measurements on. The third looks at the
 * pin of the battery's thermistor where the start finds it measured, as a chip that
 * lost all its power has it, and the tree has ntc_status 0, as this board's has: an
 * open pin and one on ground get the state TrimUI's U-Boot leaves, thermistor off
 * and a fixed 25.4 C for the limits. Every other pin, a chip with no battery, a
 * converter that has not run yet, two readings that do not agree, a failed read and
 * TrimUI's own state change nothing.
 * The fourth says no battery temperature where the thermistor is off, as the chip's
 * number is the fixed one.
 * That is all they may do: each register after a start is held to its number here,
 * the charge's voltage and currents and the thermistor's limits among them, and
 * every other register to what it was. A tree without ntc_status 0 keeps the
 * thermistor as the start found it. The driver has a branch of its own for a gauge
 * over 60%, which starts the gauge afresh or clears a mark (register 0Ch), so a
 * start is run on both sides of it.
 *
 * The second patch puts one lock around a channel's select and the reads of its
 * data. The battery's and the USB driver's temperature share both, and either can be
 * read while the other is, the USB driver's while the battery's set-up runs too: here
 * the one runs at each moment of the other's.
 *
 * plastron's `make measure-start-check` builds the parts and runs this; no
 * Docker, no kernel, no device. Every check states the rule it holds.
 */
#include <errno.h>
#include <stdarg.h>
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
#define PMIC_INFO(...)              say(__VA_ARGS__)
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
	int set_up;		/* the reads before the battery's model is looked at */
	int vbat_at, pin_at;	/* the first reads of the battery's voltage and of the data */
	bool failed_on;		/* the failed read came with the thermistor still measured */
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
	if (reg == AXP2202_VBAT_H && !map->vbat_at) map->vbat_at = map->reads;
	if (reg == AXP2202_ADC_DATA_H && !map->pin_at) map->pin_at = map->reads;
	if (map->reads == map->fail) map->failed_on = map->regs[0xc0] & 0x02;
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
static int regmap_write_bits(struct regmap *map, unsigned int reg, unsigned int mask, unsigned int val)
{
	if (read_fails(map, reg)) return -EIO;
	return regmap_write(map, reg, (map->regs[reg] & ~mask) | (val & mask));
}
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

/* What the kernel's log has of the thermistor: the last line and how many */
static char said[200];
static int lines;
__attribute__((format(printf, 1, 2))) static void say(const char *fmt, ...)
{
	va_list ap;

	if (strncmp(fmt, "battery thermistor: ", 20)) return;
	va_start(ap, fmt);
	vsnprintf(said, sizeof said, fmt, ap);
	va_end(ap);
	lines++;
}

/* The board's device tree: its battery node's numbers, by name (tree.h) */
struct device_node { const char *unused; };
struct device { struct device_node *of_node; struct device *parent; void *drvdata; };
static void *dev_get_drvdata(const struct device *dev) { return dev->drvdata; }
static const struct { const char *name; u32 value; } tree[] = {
#include "tree.h"
};
static int ntc_status; /* the tree's line of that name: 0, 1, or -1 for none */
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

static int of_property_read_u32(const struct device_node *np, const char *name, u32 *out)
{
	(void)np;
	if (strcmp(name, "ntc_status") || ntc_status < 0) return -EINVAL;
	*out = (u32)ntc_status;
	return 0;
}
static bool of_property_read_bool(const struct device_node *np, const char *name)
{
	(void)np;
	(void)name;
	return false;
}

/* The drivers' parts that are not run here: the battery's model is in the chip
 * already, or, where model_fails, the chip has lost it and takes no new one */
static bool model_fails;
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
static int axp2202_model_update_check(struct regmap *map) { map->set_up = map->reads; return !model_fails; }
static int axp2202_model_update(struct axp2202_bat_power *p) { (void)p; return -EIO; }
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

/* And where nothing is at a measured pin, what TrimUI's U-Boot and then its
 * kernel leave: no thermistor measured, a fixed 25.4 C for the limits */
static const after off[] = {
	{ 0xc0, 0x02, 0x00, "the thermistor is not measured" },
	{ 0x50, 0x1c, 0x00, "it gets no current, and the limits are watched" },
	{ 0x08, 0xff, 0x00, "an open thermistor's faults are cleared" },
	{ 0x5c, 0xff, 0x03, "the limits watch a fixed 501.5 mV, 25.4 C" },
	{ 0x5d, 0xff, 0xeb, "the limits watch a fixed 501.5 mV, 25.4 C" },
};

/* The pin at a start, two readings in half millivolts, and whether it is open or
 * on ground. From the tree's table: 80 C is 83 mV, -15 C 2781 mV. The data sheet's
 * own table goes to 3150 mV, so the 50 uA bring an open pin at least that high */
static const struct { unsigned int first, then; bool none; const char *what; } pins[] = {
	{ 0, 0, true, "a pin on ground is turned off" },
	{ 39, 39, true, "a pin on ground through a little is turned off" },
	{ 40, 40, false, "a thermistor at the limit, about 140 C, stays on" },
	{ 166, 166, false, "a thermistor at 80 C stays on" },
	{ 412, 412, false, "a thermistor at 50 C stays on" },
	{ 856, 856, false, "a thermistor at 29.3 C, as a unit's log had it, stays on" },
	{ 2236, 2236, false, "a thermistor at 5 C stays on" },
	{ 4380, 4380, false, "a thermistor at -10 C stays on" },
	{ 5562, 5562, false, "a thermistor at -15 C stays on" },
	{ 5564, 5564, true, "an open pin just over the limit is turned off" },
	{ 6300, 6350, true, "an open pin at the data sheet's highest is turned off" },
	{ 0x3fff, 0x3fff, true, "an open pin at the data's end is turned off" },
	{ 0, 856, false, "a 0 and then a thermistor stays on" },
	{ 6300, 856, false, "an open pin and then a thermistor stays on" },
	{ 856, 6300, false, "a thermistor and then an open pin stays on" },
	{ 5600, 8000, false, "two readings far from each other stay on" },
	{ 0, 60, false, "one reading of two on ground stays on" },
	{ 5564, 5540, false, "one reading of two open stays on" },
	{ 5540, 5564, false, "one reading of two open stays on" },
};
static bool pin_is_left(const struct regmap *was, const struct regmap *is)
{
	static const struct { unsigned int reg, mask; } ts[] = { { 0xc0, 0x02 }, { 0x50, 0x0c }, { 0x08, 0xff }, { 0x5c, 0xff }, { 0x5d, 0xff } };
	size_t n;

	for (n = 0; n < sizeof ts / sizeof *ts; n++)
		if ((was->regs[ts[n].reg] ^ is->regs[ts[n].reg]) & ts[n].mask) return false;
	return true;
}
static bool pin_is_off(const struct regmap *is)
{
	return !(is->regs[0xc0] & 0x02) && is->regs[0x5c] == 0x03 && is->regs[0x5d] == 0xeb;
}
/* The log's line on a pin that was read */
static bool pin_is_said(size_t p, unsigned int vbat, bool off_now)
{
	char line[120];

	snprintf(line, sizeof line, "battery thermistor: battery %u mV, pin %u and %u mV, %s\n", vbat, pins[p].first / 2, pins[p].then / 2,
		 off_now ? "turned off" : "left on");
	return lines == 1 && !strcmp(said, line);
}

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

static void starts(const int trees[3])
{
	/* The measurements a start can find: none, the data sheet's default,
	 * TrimUI's on this handheld, TrimUI's boot0's, all */
	static const unsigned int found[] = { 0x00, 0x03, 0x31, 0x33, 0xff };
	static const unsigned int others[] = { 0x00, 0xff, 0x5a };
	size_t t, i, k, l, p;

	for (t = 0; t < 3; t++)
	for (i = 0; i < sizeof found / sizeof *found; i++)
	for (k = 0; k < sizeof others / sizeof *others; k++)
	for (l = 0; l < sizeof battery / sizeof *battery; l++)
	for (p = 0; p < sizeof pins / sizeof *pins; p++) {
		/* the pin is measured: its channel is on, and its current */
		const bool looked = t == 0 && (found[i] & 0x02) && (others[k] & 0x0c);
		const bool off_now = looked && pins[p].none;
		struct regmap was = { .pin = pins[p].first, .then = pins[p].then }, chip;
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
		ntc_status = trees[t];
		lines = 0;
		check(!axp2202_bat_dt_parse(&node, &bat.dts_info) && !axp2202_init_chip(&bat), "the chip is set up", 0, 0, 0);
		check(gauge_resets == battery[l].resets, "the gauge starts afresh only over 60% under 3500 mV on a charger",
		      0xa4, battery[l].gauge, chip.regs[0xa4]);

		/* The log says once what the battery and the pin have and what was done */
		if (t == 0) {
			char line[120];

			snprintf(line, sizeof line, "battery thermistor: battery %u mV, pin not measured, left so\n", battery[l].mv);
			check(looked ? pin_is_said(p, battery[l].mv, off_now) : lines == 1 && !strcmp(said, line),
			      "the log has one line with the numbers and what was done", 0xc0, was.regs[0xc0], chip.regs[0xc0]);
		} else {
			check(!lines, "a board without the tree's line has none in its log", 0, 0, 0);
		}

		/* The battery's temp file, before the registers are looked at: the
		 * pin's number where it is measured, and none where it is not */
		{
			const int mv = others[k] & 0x0c ? (int)pins[p].then / 2 : 0;
			struct regmap now = chip;

			chip.pin = chip.then;
			bat_temp.intval = 0;
			check(axp2202_get_temp(&bat_file, &bat_temp) == ((found[i] & 0x02) && !off_now ? 0 : -ENODATA) &&
			      bat_temp.intval == ((found[i] & 0x02) && !off_now ? mv : 0),
			      "the battery has a temperature only where its thermistor is measured", 0xc0, was.regs[0xc0], chip.regs[0xc0]);
			chip = now;
		}

		for (reg = 0; reg < 256; reg++) {
			unsigned int mask = held(start, sizeof start / sizeof *start, reg, &was, &chip);

			if (off_now) mask |= held(off, sizeof off / sizeof *off, reg, &was, &chip);
			if (looked && reg == 0xcd) mask |= 0x03; /* the thermistor's channel is selected */
			if (looked && (reg == 0xce || reg == 0xcf)) continue; /* the chip's own numbers */
			if (reg == 0x0c && battery[l].curve >= 0) {
				mask = 0xff;
				check((int)chip.regs[reg] == battery[l].curve, "the gauge's mark is the driver's own", reg,
				      was.regs[reg], chip.regs[reg]);
			}
			check(!((chip.regs[reg] ^ was.regs[reg]) & ~mask),
			      reg == 0xc0 ? "every other measurement stays as it is, and a thermistor's" : "a start changes nothing else in the chip",
			      reg, was.regs[reg], chip.regs[reg]);
		}
	}
}

/* A chip that lost all its power, by the data sheet: only the battery's voltage
 * and the thermistor are measured, so the chip's own temperature has no number */
static struct regmap lost_power(size_t p, unsigned int status, unsigned int vbat)
{
	return (struct regmap) {
		.regs = { [0x00] = status, [0x08] = 0x01, [0x50] = 0x06, [0x5c] = 0x02, [0x5d] = 0x58, [0xc0] = 0x03, [0xc4] = vbat >> 8, [0xc5] = vbat & 0xff },
		.pin = pins[p].first, .then = pins[p].then,
	};
}
static int set_up(struct regmap *chip)
{
	on_chip(chip);
	lines = 0;
	return axp2202_bat_dt_parse(&node, &bat.dts_info) ? -EINVAL : axp2202_init_chip(&bat);
}

/* That chip with each pin: one that takes its battery's model again, one that does
 * not, where the set-up ends, one whose converter has not run yet, by a battery of
 * 0 mV, and one with no battery. Then each read up to the end of the thermistor's
 * part fails once: until the thermistor is off, that leaves it as it is, and later
 * it is off with the fixed number in its place */
static void power_lost(void)
{
	enum { TAKES, NO_MODEL, NOT_RUN, NO_BATTERY, KINDS };

	for (size_t p = 0; p < sizeof pins / sizeof *pins; p++)
	for (int i = 0; i < KINDS; i++) {
		const struct regmap lost = lost_power(p, i == NO_BATTERY ? 0x20 : 0x28, i == NOT_RUN ? 0 : 3900);
		int fail = 0, last = 0;

		model_fails = i == NO_MODEL;
		do {
			struct regmap chip = lost;

			chip.fail = fail;
			check(set_up(&chip) == (i == NO_MODEL ? -EIO : 0), "a chip that lost its power is set up as far as its model goes", 0, 0, 0);
			if (!fail) last = chip.set_up;
			if (!fail && i != NO_BATTERY)
				check(chip.vbat_at && chip.vbat_at < chip.pin_at, "the battery's voltage is read before the pin", 0, 0, 0);
			if (i == NO_BATTERY)
				check(!!(chip.regs[0x50] & AXP2202_TS_ENABLE_MARK), "with no battery the driver keeps the pin out of the charger", 0x50, 0x06, chip.regs[0x50]);
			if (i == NOT_RUN)
				check(pin_is_left(&lost, &chip), "a converter that has not run yet turns no thermistor off", 0xc0, 0x03, chip.regs[0xc0]);
			else if (i == NO_BATTERY)
				check(pin_is_left(&lost, &chip) && !chip.pins && !strcmp(said, "battery thermistor: no battery, left as it is\n"),
				      "a chip with no battery keeps its thermistor, and the pin is not looked at", 0xc0, 0x03, chip.regs[0xc0]);
			else if (!fail)
				check(pins[p].none ? pin_is_off(&chip) : pin_is_left(&lost, &chip), pins[p].what, 0xc0, 0x03, chip.regs[0xc0]);
			else if (chip.failed_on || !pins[p].none)
				check(pin_is_left(&lost, &chip), "a failed read turns no thermistor off", 0xc0, 0x03, chip.regs[0xc0]);
			else
				check(pin_is_off(&chip), "a read that fails later leaves the fixed number", 0x5c, 0x02, chip.regs[0x5c]);
			check(lines == 1 && !!strstr(said, ", turned off\n") == !(chip.regs[0xc0] & 0x02), "the log says off only where it is off",
			      0xc0, 0x03, chip.regs[0xc0]);
		} while (++fail < last);
		check(i == NO_BATTERY || last > 1, "the thermistor is looked at before the battery's model", 0, 0, 0);
	}
	model_fails = false;
}

/* And the USB driver's file, which the kernel reads by itself 10 ms after that driver
 * has started, at each moment of the set-up: between the select and the first reading
 * and between the two as well. The chip's own temperature has no number yet, or 34.6 C */
static void usb_in_between(void)
{
	static const unsigned int dies[] = { 0, 693 };

	for (size_t p = 0; p < sizeof pins / sizeof *pins; p++)
	for (size_t d = 0; d < 2; d++) {
		const struct regmap lost = lost_power(p, 0x28, 3900);
		int all = 0;

		cut = 0;
		do {
			struct regmap chip = lost;

			chip.die = dies[d];
			moments = others_run = 0;
			other = read_usb;
			check(!set_up(&chip) && others_run == !!cut && !waits, "the set-up and the USB driver's reading both end", 0, 0, 0);
			other = NULL;
			if (!cut) all = moments;
			check(pins[p].none ? pin_is_off(&chip) : pin_is_left(&lost, &chip), "the USB driver's reading turns no thermistor off, and keeps none on",
			      0xc0, 0x03, chip.regs[0xc0]);
			check(pin_is_said(p, 3900, pins[p].none), "the log has the pin's numbers, not the chip's own", 0xcd, 0x00, chip.regs[0xcd]);
			check(!cut || usb_temp.intval == die_tenths(&chip), "the USB driver has the chip's number", 0xcd, 0x01, chip.regs[0xcd]);
		} while (++cut <= all);
	}
	cut = 0;
}

int main(void)
{
	/* ntc_status in the tree: the board's own, none, and a board that has a thermistor */
	const int trees[] = { (int)tree_u32("ntc_status", (u32)-1), -1, 1 };

	check(trees[0] == 0, "the board's tree has ntc_status 0, as TrimUI's", 0, 0, 0);
	shared.irq = 1;
	check(!axp20x_device_probe(&shared), "the chip's core starts", 0, 0, 0);
	one_at_a_time();
	starts(trees);
	ntc_status = trees[0];
	power_lost();
	usb_in_between();

	/* A tree without the thermistor's table has no limit for an open pin */
	{
		struct regmap chip = lost_power(5, 0x28, 3900);
		const struct regmap was = chip;

		on_chip(&chip);
		check(!axp2202_bat_dt_parse(&node, &bat.dts_info), "the tree is read", 0, 0, 0);
		bat.dts_info.pmu_bat_temp_para2 = 0;
		check(!axp2202_init_chip(&bat) && pin_is_left(&was, &chip), "no table, no thermistor turned off", 0xc0, 0x03, chip.regs[0xc0]);
	}

	printf("smartpros measure-start-check: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
