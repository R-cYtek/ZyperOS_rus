/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The parts of three more files of Allwinner's BSP (bsp/drivers/power at
 * 2045a3ca, the commit scripts/build-smartpros-kernel.sh takes) that the Smart
 * Pro S's battery driver shares its power chip with, before ZyperOS's patches:
 * the structure that the chip's drivers have in common, the core's
 * axp20x_device_probe, and the USB driver's struct and its reading of the chip's
 * temperature. As they stand there, the rest left out. plastron's `make
 * measure-start-check` writes each part to the file its line names, puts the
 * kernel patches on them and on measure-start-driver.c, and runs what comes out.
 *
 * Copyright (C) 2013, Carlo Caione <carlo@caione.org>
 * Copyright(c) 2020 - 2023 Allwinner Technology Co.,Ltd. All rights reserved.
 */
/* FILE bsp/drivers/power/include/axp2101.h */
struct axp20x_dev {
	struct device			*dev;
	int				irq;
	struct regmap			*regmap;
	struct regmap_irq_chip_data	*regmap_irqc;
	long				variant;
	int                             nr_cells;
	struct mfd_cell                 *cells;
	const struct regmap_config	*regmap_cfg;
	const struct regmap_irq_chip	*regmap_irq_chip;
	void (*dts_parse)(struct axp20x_dev *);
};
/* FILE bsp/drivers/power/mfd/axp2101.c */
int axp20x_device_probe(struct axp20x_dev *axp20x)
{
	int ret;

	/*
	 * on some board ex. qaqc test board, there's no interrupt for axp20x
	 */
	if (axp20x->irq) {
		ret = regmap_add_irq_chip(axp20x->regmap, axp20x->irq,
					  IRQF_ONESHOT | IRQF_SHARED, -1,
					  axp20x->regmap_irq_chip,
					  &axp20x->regmap_irqc);
		if (ret) {
			PMIC_DEV_ERR(axp20x->dev, "failed to add irq chip: %d\n", ret);
			return ret;
		}
	}

	if (axp20x->dts_parse)
		axp20x->dts_parse(axp20x);

	ret = mfd_add_devices(axp20x->dev, 0, axp20x->cells,
			      axp20x->nr_cells, NULL, 0, NULL);

	if (ret) {
		PMIC_DEV_ERR(axp20x->dev, "failed to add MFD devices: %d\n", ret);

		if (axp20x->irq)
			regmap_del_irq_chip(axp20x->irq, axp20x->regmap_irqc);

		return ret;
	}

	axp20x_pm_power_off = axp20x;
	axp_sysfs_init(axp20x);
	if (!pm_power_off) {
		pm_power_off = axp20x_power_off;
	}

	PMIC_DEV_INFO(axp20x->dev, "AXP20X driver loaded\n");

	return 0;
}
EXPORT_SYMBOL(axp20x_device_probe);
/* FILE bsp/drivers/power/supply/axp2202_usb_power.c */
struct axp2202_usb_power {
	char                      *name;
	struct device             *dev;
	struct regmap             *regmap;
	struct power_supply       *usb_supply;
	struct axp_config_info  dts_info;
	struct delayed_work        usb_supply_mon;
	struct delayed_work        usb_chg_state;
	struct delayed_work        usb_det_mon;
	struct extcon_dev         *edev;
	struct axp_gpio_para axp_vbus_det;
	struct axp_gpio_para usbid_drv;
	int vbus_det_used;

	bool battery_supply_exist;
	atomic_t set_current_limit;
};

/* read temperature */
static int axp2202_get_ic_temp(struct power_supply *ps,
			     union power_supply_propval *val)
{
	struct axp2202_usb_power *usb_power = power_supply_get_drvdata(ps);
	struct regmap *regmap = usb_power->regmap;
	uint8_t i = 0;

	uint8_t data[2];
	int temp, old_temp;
	int ret = 0;

	ret = regmap_update_bits(regmap, AXP2202_ADC_DATA_SEL, 0x03, AXP2202_ADC_TDIE_SEL); /* ADC channel select */
	if (ret < 0)
		return ret;
	mdelay(1);

	ret = regmap_bulk_read(regmap, AXP2202_ADC_DATA_H, data, 2);
	if (ret < 0)
		return ret;
	old_temp = (753 - ((data[0] << 8) + data[1])) * 1000 / 173;

	/* read until abs(old_temp - temp) < 10*/
	ret = regmap_bulk_read(regmap, AXP2202_ADC_DATA_H, data, 2);
	if (ret < 0)
		return ret;
	temp = (753 - ((data[0] << 8) + data[1])) * 1000 / 173;

	PMIC_DEBUG("old_temp:%d, temp:%d\n", old_temp, temp);
	while ((abs(old_temp - temp) > 100) && (i < 10)) {
		old_temp = temp;
		ret = regmap_bulk_read(regmap, AXP2202_ADC_DATA_H, data, 2);
		if (ret < 0)
			return ret;
		temp = (753 - ((data[0] << 8) + data[1])) * 1000 / 173;
		i++;
		PMIC_DEBUG("turn[%d]:old_temp:%d, temp:%d\n", i, old_temp, temp);
	}

	val->intval = temp;

	return 0;
}
