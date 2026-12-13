################################################################################
#
# libpulse: PulseAudio's client libraries without its server, for the
# libraries PortMaster's ports carry from Debian and Ubuntu
#
################################################################################

# Buildroot's own pulseaudio release, and the same tarball in the same
# download folder
LIBPULSE_VERSION = 17.0
LIBPULSE_SOURCE = pulseaudio-$(LIBPULSE_VERSION).tar.xz
LIBPULSE_SITE = https://freedesktop.org/software/pulseaudio/releases
LIBPULSE_DL_SUBDIR = pulseaudio
# The client libraries are LGPL-2.1+; the GPL parts are the server's
# modules, which are not built
LIBPULSE_LICENSE = LGPL-2.1+
LIBPULSE_LICENSE_FILES = LICENSE LGPL
LIBPULSE_CPE_ID_VENDOR = pulseaudio
LIBPULSE_CPE_ID_PRODUCT = pulseaudio
LIBPULSE_DEPENDENCIES = host-pkgconf libsndfile $(TARGET_NLS_DEPENDENCIES)
LIBPULSE_LDFLAGS = $(TARGET_LDFLAGS) $(TARGET_NLS_LIBS)

# The client only (no server, so no modules, no libltdl, no database), and
# every optional part off, so nothing that happens to be in staging
# changes what is built. libsndfile is the one thing libpulsecommon needs
# whatever the options.
LIBPULSE_CONF_OPTS = \
	-Ddaemon=false \
	-Dclient=true \
	-Ddoxygen=false \
	-Dman=false \
	-Dtests=false \
	-Drunning-from-build-tree=false \
	-Ddatabase=simple \
	-Dbashcompletiondir=no \
	-Dzshcompletiondir=no \
	-Dalsa=disabled \
	-Dasyncns=disabled \
	-Davahi=disabled \
	-Dbluez5=disabled \
	-Dbluez5-gstreamer=disabled \
	-Dconsolekit=disabled \
	-Ddbus=disabled \
	-Delogind=disabled \
	-Dfftw=disabled \
	-Dglib=disabled \
	-Dgsettings=disabled \
	-Dgstreamer=disabled \
	-Dgtk=disabled \
	-Djack=disabled \
	-Dlirc=disabled \
	-Dopenssl=disabled \
	-Dorc=disabled \
	-Doss-output=disabled \
	-Dsamplerate=disabled \
	-Dsoxr=disabled \
	-Dspeex=disabled \
	-Dsystemd=disabled \
	-Dtcpwrap=disabled \
	-Dudev=disabled \
	-Dvalgrind=disabled \
	-Dwebrtc-aec=disabled \
	-Dx11=disabled

# Installed into a folder of its own, then only the three libraries go
# into the image, each under the name the loader asks for: libpulse.so.0
# and libpulse-simple.so.0 (both looking for libpulsecommon in
# /usr/lib/pulseaudio, as PulseAudio installs it). Nothing in staging, and
# no headers, .pc files, client programs (pactl, paplay...) or client.conf:
# a package that looked for libpulse would find it and build a PulseAudio
# output against it (Config.in)
define LIBPULSE_INSTALL_TARGET_CMDS
	rm -rf $(@D)/libpulse-install
	$(TARGET_MAKE_ENV) DESTDIR=$(@D)/libpulse-install \
		$(NINJA) $(NINJA_OPTS) -C $(@D)/buildroot-build install
	$(INSTALL) -D -m 0755 $(@D)/libpulse-install/usr/lib/libpulse.so.0 \
		$(TARGET_DIR)/usr/lib/libpulse.so.0
	$(INSTALL) -D -m 0755 $(@D)/libpulse-install/usr/lib/libpulse-simple.so.0 \
		$(TARGET_DIR)/usr/lib/libpulse-simple.so.0
	$(INSTALL) -D -m 0755 \
		$(@D)/libpulse-install/usr/lib/pulseaudio/libpulsecommon-$(LIBPULSE_VERSION).so \
		$(TARGET_DIR)/usr/lib/pulseaudio/libpulsecommon-$(LIBPULSE_VERSION).so
endef

$(eval $(meson-package))
