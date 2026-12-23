################################################################################
#
# zyper-meshnet: Private Network's Meshnet program (meshnet/README.md)
#
################################################################################

# libtelio's version: the program is one more binary of its command line
# client's crate (clis/tcli), so it is built with the crates of libtelio's own
# lock file and with nothing else
ZYPER_MESHNET_VERSION = 6.2.6
ZYPER_MESHNET_SITE = $(call github,NordSecurity,libtelio,v$(ZYPER_MESHNET_VERSION))
ZYPER_MESHNET_LICENSE = GPL-3.0-only
ZYPER_MESHNET_LICENSE_FILES = LICENSE
ZYPER_MESHNET_SUBDIR = clis/tcli
# protoc, for the messages Meshnet's devices send each other (telio-proto)
ZYPER_MESHNET_DEPENDENCIES = host-protobuf

ZYPER_MESHNET_SRC = /zyperos/meshnet
define ZYPER_MESHNET_ADD_PROGRAM
	mkdir -p $(@D)/clis/tcli/src/bin/zyper-meshnet
	cp $(addprefix $(ZYPER_MESHNET_SRC)/,main.rs proto.rs run.rs session.rs store.rs api.rs tunnel.rs) \
		$(@D)/clis/tcli/src/bin/zyper-meshnet/
endef
ZYPER_MESHNET_POST_PATCH_HOOKS += ZYPER_MESHNET_ADD_PROGRAM

# libtelio's build.rs wants a list of secrets to look for in the source, or this
ZYPER_MESHNET_CARGO_ENV = BYPASS_LLT_SECRETS=1
ZYPER_MESHNET_CARGO_BUILD_OPTS = --bin zyper-meshnet

# cargo install would put tcli beside it
define ZYPER_MESHNET_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/target/$(RUSTC_TARGET_NAME)/release/zyper-meshnet \
		$(TARGET_DIR)/usr/bin/zyper-meshnet
endef

$(eval $(cargo-package))
