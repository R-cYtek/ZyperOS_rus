################################################################################
#
# aic8800-firmware: the AIC8800D80's firmware, linux-firmware's
#
################################################################################

AIC8800_FIRMWARE_VERSION = c46910a4cbd8332ac45205424c5383dfbcb99ac5
AIC8800_FIRMWARE_SITE = /smartpros-aic
AIC8800_FIRMWARE_SITE_METHOD = local
AIC8800_FIRMWARE_LICENSE = LicenseRef-LICENSE.aic
AIC8800_FIRMWARE_LICENSE_FILES = LICENSE.aic

AIC8800_FIRMWARE_FILES = fmacfw_8800d80_u02.bin fw_adid_8800d80_u02.bin fw_patch_8800d80_u02.bin \
	fw_patch_table_8800d80_u02.bin

# The chip's transmit power, rate by rate (aic_userconfig_8800d80.txt): AIC's
# file in the form the A523 BSP's driver reads, one value a line
# (rwnx_plat_userconfig_parsing3), the same bytes package/aic8800 installs
# ("AIC USERCONFIG 2022/0803/1707"). Not linux-firmware's ("2025/0328"): it
# has five values a line, one a region, and the driver joins every digit of
# a line into one number and keeps its low byte. "15 17 15 15 15" became
# 27 dBm; every 5 GHz 11a/n/ac rate -94, the 2.4 GHz OFDM rates -33, others
# 49, 80 and 124, as a Smart Pro S's kernel log showed them with the
# driver's own debug lines on (get_userconfig_txpwr_lvl_v3_in_fdrv), and its
# get_txpwr_max said -127 (124 and the 5 dB loss, in a byte). With those
# powers its frames often did not get out (a confirm status 0, where 9 is
# sent and acknowledged; a router's 'reason code:16' drop), and nothing past
# the join got an answer: no DNS, no network time, a browser timing out on
# Wi-Fi File Transfer.
#
# Every key line in it one value, checked as it is installed: a file in the
# other form fails the build rather than the radio.
define AIC8800_FIRMWARE_USERCONFIG_CHECK
	awk -F= '/^[a-z0-9_]+=/ && $$2 !~ /^-?[0-9]+$$/ { \
		print "aic8800-firmware: " FILENAME ":" FNR ": not one value: " $$0; bad = 1 } \
		END { exit bad }' $(AIC8800_FIRMWARE_PKGDIR)/aic_userconfig_8800d80.txt
endef

define AIC8800_FIRMWARE_INSTALL_TARGET_CMDS
	$(foreach f,$(AIC8800_FIRMWARE_FILES),
		$(INSTALL) -D -m 0644 $(@D)/$(f) $(TARGET_DIR)/lib/firmware/aic8800d80/$(f))
	$(AIC8800_FIRMWARE_USERCONFIG_CHECK)
	$(INSTALL) -D -m 0644 $(AIC8800_FIRMWARE_PKGDIR)/aic_userconfig_8800d80.txt \
		$(TARGET_DIR)/lib/firmware/aic8800d80/aic_userconfig_8800d80.txt
endef

$(eval $(generic-package))
