/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The Smart Pro S's battery status and percentage in Allwinner's BSP
 * (bsp/drivers/power/supply/axp2202_battery.c at 2045a3ca, the commit
 * scripts/build-smartpros-kernel.sh takes), before ZyperOS's patches: the
 * battery's struct, the functions that read the two and the one that reads
 * the device tree, as they stand there, the rest left out. plastron's `make
 * battery-level-check` puts linux/patches/0012-...patch on this file and
 * runs what comes out, so its test is of the whole choice and not of the
 * patch's rule alone.
 *
 * Copyright(c) 2020 - 2023 Allwinner Technology Co.,Ltd. All rights reserved.
 */
struct axp2202_bat_power {
	char                      *name;
	struct device             *dev;
	struct regmap             *regmap;
	struct power_supply       *bat_supply;
	struct delayed_work        bat_supply_mon;
	struct delayed_work        bat_power_curve;
	struct axp_config_info     dts_info;
	struct wakeup_source       *ws;

	bool			qc_supply_exist;
	bool			qc_supply_probe_finish;
	bool			qc_bat_exist;
	struct power_supply	*qc_psy;
	struct device_node	*qc_supply_np;

	int			charger_cooler_type;

	/* charge_limit_process */
	atomic_t		pmu_limit_status;

	/* charge_cycle_count */
	atomic_t	 	charge_cycle_count;
};

static int _axp2202_get_bat_status(struct axp2202_bat_power *bat_power,
				  union power_supply_propval *val)
{
	struct regmap *regmap = bat_power->regmap;
	unsigned int data;
	int ret;

	ret = regmap_read(regmap, AXP2202_COMM_STAT1, &data);
	if (ret < 0) {
		PMIC_DEBUG("error read AXP2202_COM_STAT1\n");
		return ret;
	}

	/* chg_stat = bit[2:0] */
	switch (data & 0x07) {
	case AXP2202_CHARGING_TRI:
	case AXP2202_CHARGING_NCHG:
		val->intval = POWER_SUPPLY_STATUS_DISCHARGING;
		break;
	case AXP2202_CHARGING_PRE:
	case AXP2202_CHARGING_CC:
	case AXP2202_CHARGING_CV:
		val->intval = POWER_SUPPLY_STATUS_CHARGING;
		break;
	case AXP2202_CHARGING_DONE:
		val->intval = POWER_SUPPLY_STATUS_FULL;
		break;
	default:
		val->intval = POWER_SUPPLY_STATUS_UNKNOWN;
		break;
	}

	if (bat_power->qc_supply_exist) {
		power_supply_get_property(bat_power->qc_psy, POWER_SUPPLY_PROP_STATUS, val);
	}

	ret = regmap_read(bat_power->regmap, AXP2202_COMM_STAT0, &data);
	if (ret < 0)
		return ret;

	if (data & 0x20) {
		ret = regmap_read(regmap, AXP2202_GAUGE_SOC, &data);
		if (ret < 0)
			return ret;
		if (data == 100)
			val->intval = POWER_SUPPLY_STATUS_FULL;
	}

	return 0;
}

static int axp2202_get_bat_status(struct power_supply *ps,
				  union power_supply_propval *val)
{
	struct axp2202_bat_power *bat_power = power_supply_get_drvdata(ps);
	int ret;

	ret = _axp2202_get_bat_status(bat_power, val);

	return ret;
}

static int axp2202_get_soc(struct power_supply *ps,
			    union power_supply_propval *val)
{
	struct axp2202_bat_power *bat_power = power_supply_get_drvdata(ps);
	struct regmap *regmap = bat_power->regmap;
	unsigned int data;
	int ret = 0;

	ret = regmap_read(bat_power->regmap, AXP2202_CURVE_CHECK, &data);
	if (ret < 0)
		return ret;

	if (data & 0x80) {
		ret = regmap_read(regmap, AXP2202_CURVE_CHECK, &data);
		data &= 0x7F;
	} else {
		ret = regmap_read(regmap, AXP2202_GAUGE_SOC, &data);
	}

	if (ret < 0)
		return ret;

	axp2202_get_bat_status(ps, val);
	if ((val->intval == POWER_SUPPLY_STATUS_FULL) && data == 99)
		data = 100;

	if (data > AXP2202_SOC_MAX)
		data = AXP2202_SOC_MAX;
	else if (data < AXP2202_SOC_MIN)
		data = AXP2202_SOC_MIN;

	val->intval = data;

	return 0;
}

static void axp2202_bat_parse_device_tree(struct axp2202_bat_power *bat_power)
{
	int ret;
	struct axp_config_info *axp_config;

	/* set input current limit */
	if (!bat_power->dev->of_node) {
		PMIC_INFO("can not find device tree\n");
		return;
	}

	axp_config = &bat_power->dts_info;
	ret = axp2202_bat_dt_parse(bat_power->dev->of_node, axp_config);
	if (ret) {
		PMIC_INFO("can not parse device tree err\n");
		return;
	}
}

