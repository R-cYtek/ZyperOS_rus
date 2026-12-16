################################################################################
#
# zoneinfo: the time zone database, at a newer release than Buildroot's tzdata
#
################################################################################

# Buildroot 2026.02.3's tzdata is 2026b (April 2026). The releases since then
# change clocks people live by: Alberta and Morocco (2026c), Canada's
# Northwest Territories (2026d), Manitoba (2026e) and Cuba (2026f). With
# 2026b, a handheld there went back an hour on 2026-11-01, though the zone
# Date & Time's Auto found was right. So this builds the newest release
# exactly as Buildroot's tzdata.mk builds its own: the same zones, zic -b fat
# with Buildroot's host zic (2026b, which Buildroot's master also builds its
# tzdata 2026e with), posix/ and right/, the .tab files and leap-seconds.list,
# each posix zone linked at the top, and /etc/localtime at Etc/UTC
# (BR2_TARGET_LOCALTIME's default). The hash is the one in the release's
# announcement on tz-announce.
ZONEINFO_VERSION = 2026f
ZONEINFO_SOURCE = tzdata$(ZONEINFO_VERSION).tar.gz
ZONEINFO_SITE = https://www.iana.org/time-zones/repository/releases
ZONEINFO_STRIP_COMPONENTS = 0
ZONEINFO_DEPENDENCIES = host-zic
ZONEINFO_LICENSE = Public domain
ZONEINFO_LICENSE_FILES = LICENSE

# Buildroot's TZDATA_DEFAULT_ZONELIST, in its order (a zone may need one
# compiled before it)
ZONEINFO_ZONELIST = \
	africa antarctica asia australasia europe northamerica \
	southamerica etcetera backward factory

define ZONEINFO_BUILD_CMDS
	(cd $(@D); \
		for zone in $(ZONEINFO_ZONELIST); do \
			$(ZIC) -b fat -d _output/posix $$zone || exit 1; \
			$(ZIC) -b fat -d _output/right -L leapseconds $$zone || exit 1; \
		done; \
	)
endef

define ZONEINFO_INSTALL_TARGET_CMDS
	$(INSTALL) -d -m 0755 $(TARGET_DIR)/usr/share/zoneinfo
	cp -a $(@D)/_output/* $(@D)/*.tab $(@D)/leap-seconds.list $(TARGET_DIR)/usr/share/zoneinfo
	cd $(TARGET_DIR)/usr/share/zoneinfo; \
	for zone in posix/*; do \
	    ln -sfn "$${zone}" "$${zone##*/}"; \
	done
	ln -sf ../usr/share/zoneinfo/Etc/UTC $(TARGET_DIR)/etc/localtime
	echo "Etc/UTC" > $(TARGET_DIR)/etc/timezone
endef

$(eval $(generic-package))
