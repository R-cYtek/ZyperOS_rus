################################################################################
#
# mesa3d-vulkan: a second Mesa, for ports that start with Vulkan (Config.in)
#
################################################################################

MESA3D_VULKAN_VERSION = 26.3.3
MESA3D_VULKAN_SOURCE = mesa-$(MESA3D_VULKAN_VERSION).tar.xz
MESA3D_VULKAN_SITE = https://archive.mesa3d.org
MESA3D_VULKAN_LICENSE = MIT, SGI, Khronos
MESA3D_VULKAN_LICENSE_FILES = docs/license.rst

# Where it lies, and where its parts look for each other: its libEGL and its
# GBM backend need its libgallium, whose name has the version in it. Not named
# _DIR: that one is Buildroot's own, the folder the package is built in
MESA3D_VULKAN_PLACE = /usr/lib/zyperos/vulkan

MESA3D_VULKAN_DEPENDENCIES = \
	host-bison \
	host-flex \
	host-mesa3d-vulkan \
	host-python-mako \
	host-python-pyyaml \
	expat \
	libdrm \
	libglvnd \
	zlib

# As package/mesa3d-px2, with Zink in Panfrost's place. With no Panfrost in
# it, kmsro (the display and the GPU are two devices) hands the GPU to Zink
MESA3D_VULKAN_CONF_OPTS = \
	-Dplatforms= \
	-Dgallium-drivers=zink \
	-Dvulkan-drivers=panfrost \
	-Degl=enabled \
	-Dgbm=enabled \
	-Dgles1=enabled \
	-Dgles2=enabled \
	-Dopengl=true \
	-Dglvnd=enabled \
	-Dglx=disabled \
	-Dshader-cache=enabled \
	-Dxmlconfig=disabled \
	-Dexpat=enabled \
	-Dzstd=disabled \
	-Dvalgrind=disabled \
	-Dlibunwind=disabled \
	-Dlmsensors=disabled \
	-Dselinux=false \
	-Dvideo-codecs= \
	-Dgallium-va=disabled \
	-Dgallium-rusticl=false \
	-Dmicrosoft-clc=disabled \
	-Dmesa-clc=system \
	-Dprecomp-compiler=system \
	-Dspirv-tools=disabled \
	-Dllvm=disabled \
	-Dperfetto=false \
	-Dteflon=false \
	-Dtools= \
	-Dbuild-tests=false \
	-Dhtml-docs=disabled

# The C++ library linked in, for a port that brings an old one of its own
# (package/mesa3d-px2)
MESA3D_VULKAN_LDFLAGS = $(TARGET_LDFLAGS) -static-libstdc++ -Wl,-rpath,$(MESA3D_VULKAN_PLACE)

# Mesa's three programs for the build machine (package/mesa3d-px2 says what
# for), from this Mesa and in a folder of their own: with the other Mesa's a
# build goes through, and the driver then fails at its first indexed draw
MESA3D_VULKAN_TOOLS = $(HOST_DIR)/lib/mesa3d-vulkan/bin
MESA3D_VULKAN_CONF_ENV = PATH="$(MESA3D_VULKAN_TOOLS):$(BR_PATH)"

HOST_MESA3D_VULKAN_DEPENDENCIES = $(HOST_MESA3D_PX2_DEPENDENCIES)
HOST_MESA3D_VULKAN_CONF_ENV = $(HOST_MESA3D_PX2_CONF_ENV)
HOST_MESA3D_VULKAN_CONF_OPTS = $(HOST_MESA3D_PX2_CONF_OPTS)

define HOST_MESA3D_VULKAN_INSTALL_CMDS
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/src/compiler/clc/mesa_clc $(MESA3D_VULKAN_TOOLS)/mesa_clc
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/src/compiler/spirv/vtn_bindgen2 $(MESA3D_VULKAN_TOOLS)/vtn_bindgen2
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/src/panfrost/clc/panfrost_compile $(MESA3D_VULKAN_TOOLS)/panfrost_compile
endef

define MESA3D_VULKAN_CHECK_TOOLS
	for tool in mesa_clc vtn_bindgen2 panfrost_compile; do \
		if ! grep -Fq "$(MESA3D_VULKAN_TOOLS)/$$tool" $(@D)/buildroot-build/build.ninja || \
		   grep -Fq "$(HOST_DIR)/bin/$$tool" $(@D)/buildroot-build/build.ninja; then \
			echo "mesa3d-vulkan: not its own $$tool" >&2; exit 1; \
		fi; \
	done
endef
MESA3D_VULKAN_POST_CONFIGURE_HOOKS += MESA3D_VULKAN_CHECK_TOOLS

# The parts a port is led to, and the two files that name them to libglvnd
# and to the Vulkan loader. No libgbm.so.1: the system's loads this backend
define MESA3D_VULKAN_INSTALL_TARGET_CMDS
	rm -rf $(@D)/image $(TARGET_DIR)$(MESA3D_VULKAN_PLACE)
	$(TARGET_MAKE_ENV) DESTDIR=$(@D)/image $(NINJA) $(NINJA_OPTS) -C $(@D)/buildroot-build install
	$(INSTALL) -D -m 0755 $(@D)/image/usr/lib/libgallium-$(MESA3D_VULKAN_VERSION).so \
		$(TARGET_DIR)$(MESA3D_VULKAN_PLACE)/libgallium-$(MESA3D_VULKAN_VERSION).so
	$(INSTALL) -D -m 0755 $(@D)/image/usr/lib/libEGL_mesa.so.0.0.0 \
		$(TARGET_DIR)$(MESA3D_VULKAN_PLACE)/libEGL_mesa.so.0
	$(INSTALL) -D -m 0755 $(@D)/image/usr/lib/gbm/dri_gbm.so \
		$(TARGET_DIR)$(MESA3D_VULKAN_PLACE)/gbm/dri_gbm.so
	$(INSTALL) -D -m 0755 $(@D)/image/usr/lib/libvulkan_panfrost.so \
		$(TARGET_DIR)$(MESA3D_VULKAN_PLACE)/libvulkan_panfrost.so
	printf '{ "file_format_version": "1.0.0", "ICD": { "library_path": "%s" } }\n' \
		$(MESA3D_VULKAN_PLACE)/libEGL_mesa.so.0 > $(TARGET_DIR)$(MESA3D_VULKAN_PLACE)/egl.json
	sed 's,"library_path": *"[^"]*","library_path": "$(MESA3D_VULKAN_PLACE)/libvulkan_panfrost.so",' \
		$(@D)/image/usr/share/vulkan/icd.d/panfrost_icd.*.json \
		> $(TARGET_DIR)$(MESA3D_VULKAN_PLACE)/vulkan.json
	grep -Fq '"$(MESA3D_VULKAN_PLACE)/libvulkan_panfrost.so"' $(TARGET_DIR)$(MESA3D_VULKAN_PLACE)/vulkan.json
endef

$(eval $(meson-package))
$(eval $(host-meson-package))
