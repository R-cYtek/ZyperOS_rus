/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * How Allwinner's BSP sets the Smart Pro S's power chip up at a start
 * (bsp/drivers/power/supply at 2045a3ca, the commit
 * scripts/build-smartpros-kernel.sh takes), before ZyperOS's patches: the
 * struct of the device tree's numbers (axp2202_charger.h) and, from
 * axp2202_battery.c, the battery's struct, axp2202_get_temp, axp2202_init_chip
 * and axp2202_bat_dt_parse, as they stand there, the rest left out. plastron's
 * `make measure-start-check` puts the kernel patches on this file and on
 * measure-start-shared.c, and runs what comes out.
 *
 * Copyright(c) 2020 - 2023 Allwinner Technology Co.,Ltd. All rights reserved.
 */
struct axp_config_info {
	u32 pmu_used;
	u32 pmu_id;
	u32 pmu_battery_rdc;
	u32 pmu_battery_cap;
	u32 pmu_batdeten;
	u32 pmu_button_bat_en;
	u32 pmu_chg_ic_temp;
	u32 pmu_runtime_chgcur;
	u32 pmu_suspend_chgcur;
	u32 pmu_shutdown_chgcur;
	u32 pmu_prechg_chgcur;
	u32 pmu_terminal_chgcur;
	u32 pmu_init_chgvol;
	u32 pmu_init_chgend_rate;
	u32 pmu_init_chg_enabled;
	u32 pmu_init_bc_en;
	u32 pmu_init_adc_freq;
	u32 pmu_init_adcts_freq;
	u32 pmu_init_chg_pretime;
	u32 pmu_init_chg_csttime;
	u32 pmu_batt_cap_correct;
	u32 pmu_chg_end_on_en;
	u32 ocv_coulumb_100;

	u32 pmu_bat_ts_current;

	u32 pmu_jetia_en;
	u32 pmu_jetia_cool;
	u32 pmu_jetia_warm;
	u32 pmu_jcool_ifall;
	u32 pmu_jwarm_ifall;

	/* battery cycle */
	u32 pmu_bat_cycle_life;
	u32 pmu_bat_cycle_cap_reduce;

	/* battery manufacture date */
	u32 pmu_bat_manufacture_year;
	u32 pmu_bat_manufacture_month;
	u32 pmu_bat_manufacture_day;

	/* For Gauge2.0 */
	u32 pmu_bat_para1;
	u32 pmu_bat_para2;
	u32 pmu_bat_para3;
	u32 pmu_bat_para4;
	u32 pmu_bat_para5;
	u32 pmu_bat_para6;
	u32 pmu_bat_para7;
	u32 pmu_bat_para8;
	u32 pmu_bat_para9;
	u32 pmu_bat_para10;
	u32 pmu_bat_para11;
	u32 pmu_bat_para12;
	u32 pmu_bat_para13;
	u32 pmu_bat_para14;
	u32 pmu_bat_para15;
	u32 pmu_bat_para16;
	u32 pmu_bat_para17;
	u32 pmu_bat_para18;
	u32 pmu_bat_para19;
	u32 pmu_bat_para20;
	u32 pmu_bat_para21;
	u32 pmu_bat_para22;
	u32 pmu_bat_para23;
	u32 pmu_bat_para24;
	u32 pmu_bat_para25;
	u32 pmu_bat_para26;
	u32 pmu_bat_para27;
	u32 pmu_bat_para28;
	u32 pmu_bat_para29;
	u32 pmu_bat_para30;
	u32 pmu_bat_para31;
	u32 pmu_bat_para32;

	u32 pmu_ac_vol;
	u32 pmu_ac_cur;
	u32 pmu_usbpc_vol;
	u32 pmu_usbpc_cur;
	u32 pmu_usbad_vol;
	u32 pmu_usbad_cur;
	u32 pmu_gpio_vol;
	u32 pmu_gpio_cur;
	u32 pmu_usb_typec_used;
	u32 pmu_pwroff_vol;
	u32 pmu_pwron_vol;
	u32 pmu_powkey_off_time;
	u32 pmu_powkey_off_en;
	u32 pmu_powkey_off_delay_time;
	u32 pmu_powkey_off_func;
	u32 pmu_powkey_long_time;
	u32 pmu_powkey_on_time;
	u32 pmu_powkey_wakeup_irq;
	u32 pmu_pwrok_time;
	u32 pmu_pwrnoe_time;
	u32 pmu_reset_shutdown_en;
	u32 pmu_battery_warning_level1;
	u32 pmu_battery_warning_level2;
	u32 pmu_restvol_adjust_time;
	u32 pmu_ocv_cou_adjust_time;
	u32 pmu_chgled_func;
	u32 pmu_chgled_type;
	u32 pmu_vbusen_func;
	u32 pmu_reset;
	u32 pmu_irq_wakeup;
	u32 pmu_hot_shutdown;
	u32 pmu_inshort;
	u32 power_start;
	u32 pmu_as_slave;
	u32 pmu_bat_unused;
	u32 pmu_ocv_en;
	u32 pmu_cou_en;
	u32 pmu_update_min_time;

	u32 pmu_bat_temp_enable;
	u32 pmu_bat_charge_ltf;
	u32 pmu_bat_charge_htf;
	u32 pmu_bat_shutdown_ltf;
	u32 pmu_bat_shutdown_htf;
	u32 pmu_bat_temp_para1;
	u32 pmu_bat_temp_para2;
	u32 pmu_bat_temp_para3;
	u32 pmu_bat_temp_para4;
	u32 pmu_bat_temp_para5;
	u32 pmu_bat_temp_para6;
	u32 pmu_bat_temp_para7;
	u32 pmu_bat_temp_para8;
	u32 pmu_bat_temp_para9;
	u32 pmu_bat_temp_para10;
	u32 pmu_bat_temp_para11;
	u32 pmu_bat_temp_para12;
	u32 pmu_bat_temp_para13;
	u32 pmu_bat_temp_para14;
	u32 pmu_bat_temp_para15;
	u32 pmu_bat_temp_para16;

	u32 wakeup_usb_in;
	u32 wakeup_usb_out;
	u32 wakeup_typec_in;
	u32 wakeup_typec_out;

	u32 wakeup_bat_in;
	u32 wakeup_bat_out;
	u32 wakeup_bat_charging;
	u32 wakeup_bat_charge_over;
	u32 wakeup_low_warning1;
	u32 wakeup_low_warning2;
	u32 wakeup_bat_untemp_work;
	u32 wakeup_bat_ovtemp_work;
	u32 wakeup_untemp_chg;
	u32 wakeup_ovtemp_chg;
	u32 wakeup_bat_ov;
	u32 wakeup_gpio;
	u32 wakeup_new_soc;

	u32 pmu_bc12_en;
	u32 pmu_cc_logic_en;
	u32 pmu_boost_en;
	u32 pmu_boost_vol;

	u32 pmu_bat_charge_control_lim;
};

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

/* read temperature */
static int axp2202_get_temp(struct power_supply *ps,
			     union power_supply_propval *val)
{
	struct axp2202_bat_power *bat_power = power_supply_get_drvdata(ps);
	struct regmap *regmap = bat_power->regmap;
	struct axp_config_info *axp_config = &bat_power->dts_info;

	uint8_t data[2];
	uint16_t temp;
	int ret = 0, i = 0, tmp, old_temp;

	ret = regmap_update_bits(regmap, AXP2202_ADC_DATA_SEL, 0x03, AXP2202_ADC_TS_SEL); /* ADC channel select */
	if (ret < 0)
		return ret;
	mdelay(1);

	ret = regmap_bulk_read(regmap, AXP2202_ADC_DATA_H, data, 2);
	if (ret < 0)
		return ret;
	temp = (((data[0] & GENMASK(5, 0)) << 0x08) | (data[1]));
	tmp = temp * 500 / 1000;

	old_temp = axp_vts_to_temp(tmp, axp_config);

	/* read until abs(old_temp - temp) < 10*/
	ret = regmap_bulk_read(regmap, AXP2202_ADC_DATA_H, data, 2);
	if (ret < 0)
		return ret;
	temp = (((data[0] & GENMASK(5, 0)) << 0x08) | (data[1]));
	tmp = temp * 500 / 1000;
	tmp = axp_vts_to_temp(tmp, axp_config);

	PMIC_DEBUG("old_temp:%d, temp:%d\n", old_temp, temp);
	while ((abs(old_temp - temp) > 100) && (i < 10)) {
		old_temp = temp;
		ret = regmap_bulk_read(regmap, AXP2202_ADC_DATA_H, data, 2);
		if (ret < 0)
			return ret;
		temp = (((data[0] & GENMASK(5, 0)) << 0x08) | (data[1]));
		tmp = temp * 500 / 1000;
		tmp = axp_vts_to_temp(tmp, axp_config);
		i++;
		PMIC_DEBUG("turn[%d]:old_temp:%d, temp:%d\n", i, old_temp, temp);
	}

	val->intval = tmp;

	return 0;
}

static int axp2202_init_chip(struct axp2202_bat_power *bat_power)
{
	struct axp_config_info *axp_config = &bat_power->dts_info;
	union power_supply_propval bat_val;
	int ret = 0;
	int val;
	uint8_t data[2];
	unsigned int reg_value, battery_exist = 1;

	if (bat_power == NULL)
		return -ENODEV;

	if (ret < 0) {
		PMIC_DEV_ERR(bat_power->dev, "axp2202 reg update, i2c communication err!\n");
		return ret;
	}

	/* init bat cycle*/
	atomic_set(&bat_power->charge_cycle_count, 0);
	axp_config->pmu_bat_cycle_cap_reduce *= axp_config->pmu_battery_cap * 10 / axp_config->pmu_bat_cycle_life;

	/* default sets */
	atomic_set(&bat_power->pmu_limit_status, 0);

	/* get battery exist*/
	if (!bat_power->qc_supply_exist) {
		regmap_read(bat_power->regmap, AXP2202_COMM_STAT0, &val);
		if (!(val & AXP2202_MASK_BAT_STAT))
			battery_exist = 0;
	} else {
		battery_exist = bat_power->qc_bat_exist;
	}

	/* update battery model*/
	if (battery_exist && !axp2202_model_update_check(bat_power->regmap)) {
		PMIC_DEV_ERR(bat_power->dev, "axp2202 model need update!\n");
		ret = axp2202_model_update(bat_power);
		if (ret < 0) {
			PMIC_DEV_ERR(bat_power->dev, "axp2202 model update fail!\n");
			return ret;
		}
	}
	PMIC_DEV_DEBUG(bat_power->dev, "axp2202 model update ok:battery_exist:%d\n", battery_exist);
	/*end of update battery model*/

	if (!bat_power->qc_supply_exist) {
		/* set pre-charge current to 128mA*/
		val = 0x02;
		regmap_update_bits(bat_power->regmap, AXP2202_IPRECHG_CFG, 0x0f, val);

		/* set terminal charge current */
		if (axp_config->pmu_terminal_chgcur < 64)
			val = 0x01;
		else if (axp_config->pmu_terminal_chgcur > 960)
			val = 0x0f;
		else
			val = axp_config->pmu_terminal_chgcur / 64;
		regmap_update_bits(bat_power->regmap, AXP2202_ITERM_CFG, 0x0f, val);
	}

	if (!battery_exist)
		axp_config->pmu_bat_temp_enable = 0;

	/* enable ntc */
	if (axp_config->pmu_bat_temp_enable) {
		regmap_update_bits(bat_power->regmap, AXP2202_TS_CFG, AXP2202_TS_ENABLE_MARK, 0);

		/* set ntc curr */
		regmap_read(bat_power->regmap, AXP2202_TS_CFG, &val);
		val &= 0xFC;
		if (axp_config->pmu_bat_ts_current < 40)
			val |= 0x00;
		else if (axp_config->pmu_bat_ts_current < 50)
			val |= 0x01;
		else if (axp_config->pmu_bat_ts_current < 60)
			val |= 0x02;
		else
			val |= 0x03;
		regmap_write(bat_power->regmap, AXP2202_TS_CFG, val);

		/* set ntc vol */
		if (axp_config->pmu_bat_charge_ltf) {
			if (axp_config->pmu_bat_charge_ltf < axp_config->pmu_bat_charge_htf)
				axp_config->pmu_bat_charge_ltf = axp_config->pmu_bat_charge_htf;

			val = axp_config->pmu_bat_charge_ltf / 32;
			regmap_write(bat_power->regmap, AXP2202_VLTF_CHG, val);
		}

		if (axp_config->pmu_bat_charge_htf) {
			if (axp_config->pmu_bat_charge_htf > 510)
				axp_config->pmu_bat_charge_htf = 510;

			val = axp_config->pmu_bat_charge_htf / 2;
			regmap_write(bat_power->regmap, AXP2202_VHTF_CHG, val);
		}

		/* set work vol */
		if (axp_config->pmu_bat_shutdown_ltf) {
			if (axp_config->pmu_bat_shutdown_ltf < axp_config->pmu_bat_charge_ltf)
				axp_config->pmu_bat_shutdown_ltf = axp_config->pmu_bat_charge_ltf;

			val = axp_config->pmu_bat_shutdown_ltf / 32;
			regmap_write(bat_power->regmap, AXP2202_VLTF_WORK, val);
		}

		if (axp_config->pmu_bat_shutdown_htf) {
			if (axp_config->pmu_bat_shutdown_htf > axp_config->pmu_bat_charge_htf)
				axp_config->pmu_bat_shutdown_htf = axp_config->pmu_bat_charge_htf;

			val = axp_config->pmu_bat_shutdown_htf / 2;
			regmap_write(bat_power->regmap, AXP2202_VHTF_WORK, val);
		}

		if (bat_power->qc_supply_exist) {
			val = axp_config->pmu_bat_charge_ltf / 32;
			regmap_write(bat_power->regmap, AXP2202_VLTF_WORK, val);
			val = axp_config->pmu_bat_charge_htf / 2;
			regmap_write(bat_power->regmap, AXP2202_VHTF_WORK, val);
		}
	} else {
		regmap_update_bits(bat_power->regmap, AXP2202_TS_CFG, AXP2202_TS_ENABLE_MARK, AXP2202_TS_ENABLE_MARK);
	}

	/* set jeita enable */
	if (axp_config->pmu_jetia_en && axp_config->pmu_bat_temp_enable) {
		regmap_update_bits(bat_power->regmap, AXP2202_JEITA_CFG, AXP2202_JEITA_ENABLE_MARK, 1);

		/* set jeita cool vol */
		if (axp_config->pmu_jetia_cool) {
			if (axp_config->pmu_jetia_cool < axp_config->pmu_jetia_warm)
				axp_config->pmu_jetia_cool = axp_config->pmu_jetia_warm;

			val = axp_config->pmu_jetia_cool / 16;
			regmap_write(bat_power->regmap, AXP2202_JEITA_COOL, val);
		}

		/* set jeita warm vol */
		if (axp_config->pmu_jetia_warm) {
			if (axp_config->pmu_jetia_warm > 2040)
				axp_config->pmu_jetia_warm = 2040;

			val = axp_config->pmu_jetia_warm / 8;
			regmap_write(bat_power->regmap, AXP2202_JEITA_WARM, val);
		}

		/* set jeita config */
		regmap_read(bat_power->regmap, AXP2202_JEITA_CV_CFG, &val);
		val &= 0x0F;
		if (axp_config->pmu_jwarm_ifall)
			val |= axp_config->pmu_jwarm_ifall << 6;

		if (axp_config->pmu_jcool_ifall)
			val |= axp_config->pmu_jcool_ifall << 4;

		regmap_write(bat_power->regmap, AXP2202_JEITA_CV_CFG, val);

		if (bat_power->qc_supply_exist) {
			val = axp_config->pmu_jetia_cool / 32;
			regmap_write(bat_power->regmap, AXP2202_VLTF_CHG, val);
			val = axp_config->pmu_jetia_warm / 2;
			regmap_write(bat_power->regmap, AXP2202_VHTF_CHG, val);
		}
	} else {
		regmap_update_bits(bat_power->regmap, AXP2202_JEITA_CFG, AXP2202_JEITA_ENABLE_MARK, 0);
	}

	if (!bat_power->qc_supply_exist) {
		/* set CHGLED */
		regmap_read(bat_power->regmap, AXP2202_CHGLED_CFG, &reg_value);
		reg_value &= 0xf8;
		if (axp_config->pmu_chgled_func) {
			reg_value |= axp_config->pmu_chgled_type;
			regmap_write(bat_power->regmap, AXP2202_CHGLED_CFG, reg_value);
		}
	}

	/* set charger voltage limit */
	if (axp_config->pmu_init_chgvol < 4100) {
		regmap_update_bits(bat_power->regmap, AXP2202_VTERM_CFG, 0x07, AXP2202_CHRG_CTRL1_TGT_4_0V);
	} else if (axp_config->pmu_init_chgvol < 4200) {
		regmap_update_bits(bat_power->regmap, AXP2202_VTERM_CFG, 0x07, AXP2202_CHRG_CTRL1_TGT_4_1V);
	} else if (axp_config->pmu_init_chgvol < 4350) {
		regmap_update_bits(bat_power->regmap, AXP2202_VTERM_CFG, 0x07, AXP2202_CHRG_CTRL1_TGT_4_2V);
	} else if (axp_config->pmu_init_chgvol < 4400) {
		regmap_update_bits(bat_power->regmap, AXP2202_VTERM_CFG, 0x07, AXP2202_CHRG_CTRL1_TGT_4_35V);
	} else if (axp_config->pmu_init_chgvol < 5000) {
		regmap_update_bits(bat_power->regmap, AXP2202_VTERM_CFG, 0x07, AXP2202_CHRG_CTRL1_TGT_4_4V);
	} else {
		regmap_update_bits(bat_power->regmap, AXP2202_VTERM_CFG, 0x07, AXP2202_CHRG_CTRL1_TGT_5_0V);
	}

	if (!bat_power->qc_supply_exist) {
		/*  charger change current can be divided by 64 */
		axp_config->pmu_runtime_chgcur = clamp_val(axp_config->pmu_runtime_chgcur, 0, 3072);
		axp_config->pmu_suspend_chgcur = clamp_val(axp_config->pmu_suspend_chgcur, 0, 3072);
		axp_config->pmu_shutdown_chgcur = clamp_val(axp_config->pmu_shutdown_chgcur, 0, 3072);
		axp_config->pmu_bat_charge_control_lim = clamp_val(axp_config->pmu_bat_charge_control_lim, 0, 3072);

		axp_config->pmu_runtime_chgcur = DIVIDE_BY_64(axp_config->pmu_runtime_chgcur);
		axp_config->pmu_suspend_chgcur = DIVIDE_BY_64(axp_config->pmu_suspend_chgcur);
		axp_config->pmu_shutdown_chgcur = DIVIDE_BY_64(axp_config->pmu_shutdown_chgcur);
		axp_config->pmu_bat_charge_control_lim = DIVIDE_BY_64(axp_config->pmu_bat_charge_control_lim);

		/*  set charger charge current */
		val = axp_config->pmu_runtime_chgcur / 64;
		regmap_update_bits(bat_power->regmap, AXP2202_ICC_CFG, GENMASK(5, 0),
					   val);
	}


	/* set gauge_thld */
	val = clamp_val(axp_config->pmu_battery_warning_level1 - 5, 0, 15) << 4;
	val |= clamp_val(axp_config->pmu_battery_warning_level2, 0, 15);
	regmap_write(bat_power->regmap, AXP2202_GAUGE_THLD, val);

	/* battery ratio check */
	regmap_read(bat_power->regmap, AXP2202_GAUGE_SOC, &val);
	PMIC_INFO("radio:%d", val);
	if (val > 60) {
		ret = regmap_bulk_read(bat_power->regmap, AXP2202_VBAT_H, data, 2);
		val = ((data[0] & GENMASK(5, 0)) << 0x08) | (data[1]);
		PMIC_WARN("bat_vol:%d\n\n", val);
		if (val < 3500) {
			_axp2202_get_bat_status(bat_power, &bat_val);
			if (bat_val.intval == POWER_SUPPLY_STATUS_CHARGING) {
				axp2202_reset_mcu(bat_power);
				regmap_write(bat_power->regmap, AXP2202_CURVE_CHECK, 0x81);
				PMIC_WARN("adapt reset gauge: soc > 60%% , bat_vol < 3500\n");
			}
		} else {
			regmap_write(bat_power->regmap, AXP2202_CURVE_CHECK, 0x00);
		}
	}

	/* init charger cooling type */
	if (of_find_property(bat_power->dev->of_node, "#cooling-cells", NULL)) {
		PMIC_INFO("charger cooling type: new\n");
		bat_power->charger_cooler_type = 1;
	} else {
		PMIC_INFO("charger cooling type: old\n");
		bat_power->charger_cooler_type = 0;
	}

	return ret;
}

static int axp2202_bat_dt_parse(struct device_node *node,
			 struct axp_config_info *axp_config)
{
	if (!of_device_is_available(node)) {
		PMIC_ERR("%s: failed\n", __func__);
		return -1;
	}

	AXP_OF_PROP_READ(pmu_battery_cap,                4000);
	AXP_OF_PROP_READ(pmu_chg_ic_temp,                   0);
	AXP_OF_PROP_READ(pmu_runtime_chgcur,              500);
	AXP_OF_PROP_READ(pmu_suspend_chgcur,             1200);
	AXP_OF_PROP_READ(pmu_shutdown_chgcur,            1200);
	AXP_OF_PROP_READ(pmu_prechg_chgcur,               100);
	AXP_OF_PROP_READ(pmu_terminal_chgcur,             128);
	AXP_OF_PROP_READ(pmu_init_chgvol,                4200);
	AXP_OF_PROP_READ(pmu_battery_warning_level1,       15);
	AXP_OF_PROP_READ(pmu_battery_warning_level2,        0);
	AXP_OF_PROP_READ(pmu_chgled_func,                   1);
	AXP_OF_PROP_READ(pmu_chgled_type,                   0);
	AXP_OF_PROP_READ(pmu_batdeten,                      1);

	AXP_OF_PROP_READ(pmu_bat_ts_current,               50);
	AXP_OF_PROP_READ(pmu_bat_charge_ltf,             1312);
	AXP_OF_PROP_READ(pmu_bat_charge_htf,              176);
	AXP_OF_PROP_READ(pmu_bat_shutdown_ltf,           1984);
	AXP_OF_PROP_READ(pmu_bat_shutdown_htf,            152);

	AXP_OF_PROP_READ(pmu_jetia_en,                      0);
	AXP_OF_PROP_READ(pmu_jetia_cool,                  880);
	AXP_OF_PROP_READ(pmu_jetia_warm,                  240);
	AXP_OF_PROP_READ(pmu_jcool_ifall,                   1);
	AXP_OF_PROP_READ(pmu_jwarm_ifall,                   0);

	AXP_OF_PROP_READ(pmu_bat_temp_enable,               0);
	AXP_OF_PROP_READ(pmu_bat_temp_para1,                0);
	AXP_OF_PROP_READ(pmu_bat_temp_para2,                0);
	AXP_OF_PROP_READ(pmu_bat_temp_para3,                0);
	AXP_OF_PROP_READ(pmu_bat_temp_para4,                0);
	AXP_OF_PROP_READ(pmu_bat_temp_para5,                0);
	AXP_OF_PROP_READ(pmu_bat_temp_para6,                0);
	AXP_OF_PROP_READ(pmu_bat_temp_para7,                0);
	AXP_OF_PROP_READ(pmu_bat_temp_para8,                0);
	AXP_OF_PROP_READ(pmu_bat_temp_para9,                0);
	AXP_OF_PROP_READ(pmu_bat_temp_para10,               0);
	AXP_OF_PROP_READ(pmu_bat_temp_para11,               0);
	AXP_OF_PROP_READ(pmu_bat_temp_para12,               0);
	AXP_OF_PROP_READ(pmu_bat_temp_para13,               0);
	AXP_OF_PROP_READ(pmu_bat_temp_para14,               0);
	AXP_OF_PROP_READ(pmu_bat_temp_para15,               0);
	AXP_OF_PROP_READ(pmu_bat_temp_para16,               0);

	AXP_OF_PROP_READ(pmu_bat_charge_control_lim,        600);
	AXP_OF_PROP_READ(pmu_bat_cycle_life,                800);
	AXP_OF_PROP_READ(pmu_bat_cycle_cap_reduce,          20);

	AXP_OF_PROP_READ(pmu_bat_manufacture_year,       2024);
	AXP_OF_PROP_READ(pmu_bat_manufacture_month,         1);
	AXP_OF_PROP_READ(pmu_bat_manufacture_day,           1);

	axp_config->wakeup_bat_in =
		of_property_read_bool(node, "wakeup_bat_in");
	axp_config->wakeup_bat_out =
		of_property_read_bool(node, "wakeup_bat_out");
	axp_config->wakeup_bat_charging =
		of_property_read_bool(node, "wakeup_bat_charging");
	axp_config->wakeup_bat_charge_over =
		of_property_read_bool(node, "wakeup_bat_charge_over");
	axp_config->wakeup_low_warning1 =
		of_property_read_bool(node, "wakeup_low_warning1");
	axp_config->wakeup_low_warning2 =
		of_property_read_bool(node, "wakeup_low_warning2");
	axp_config->wakeup_bat_untemp_work =
		of_property_read_bool(node, "wakeup_bat_untemp_work");
	axp_config->wakeup_bat_ovtemp_work =
		of_property_read_bool(node, "wakeup_bat_ovtemp_work");
	axp_config->wakeup_untemp_chg =
		of_property_read_bool(node, "wakeup_bat_untemp_chg");
	axp_config->wakeup_ovtemp_chg =
		of_property_read_bool(node, "wakeup_bat_ovtemp_chg");
	axp_config->wakeup_bat_ov =
		of_property_read_bool(node, "wakeup_bat_ov");
	axp_config->wakeup_new_soc =
		of_property_read_bool(node, "wakeup_new_soc");


	return 0;
}
