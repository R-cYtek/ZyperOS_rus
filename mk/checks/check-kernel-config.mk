CHECKS += check-kernel-config
#| the Pixel 2's kernel config (`plastron/buildroot/board/px2/linux.config`, the R36S's too, with
#| its fragment) is what plastron's `scripts/kernel-config.sh` makes from `linux.config.rocknix`
#| and `linux-px2.config`, never a hand edit that the script's next run drops: its first lines
#| name the sha256 of both sources and of the config below them, and both must match, so a source
#| changed without `make kernel-config` in `plastron/`, or an option put in `linux.config` alone
#| (`CONFIG_RTW88_8821CU`, once), fails; and every option `linux-px2.config` sets, its last word on
#| each, holds in it. And every USB Wi-Fi driver Linux 7.1.2 has is in one of two lists there: built,
#| with each firmware file it loads put in the root by a linux-firmware option of both defconfigs or
#| by `plastron/buildroot/external.mk` (`RT73USB` and `rt73.bin` for a Ralink RT2573, once missing),
#| or left out with its reason; a config of another kernel fails until the lists are read again
#| against it. The chip's own id, from which each handheld's place on its USB cable is made
#| (src/cableid.h): `CONFIG_NVMEM`, `CONFIG_NVMEM_SYSFS` and `CONFIG_NVMEM_ROCKCHIP_OTP` built in,
#| no R36S or G350 fragment turning one off, the RK3326S's own OTP read protocol patch kept, and no
#| RK3326 board's device tree or overlay turning the OTP off. No kernel and no Docker: `make kernel-config-check` in `plastron/` makes the file again
#| in Docker and compares it whole

check-kernel-config:
	@sh tools/kernelconfig-check.sh
