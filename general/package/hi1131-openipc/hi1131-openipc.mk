################################################################################
#
# hi1131-openipc
#
################################################################################

HI1131_OPENIPC_SITE = $(call github,dicamarques14,OpenIPC-hi1131,$(HI1131_OPENIPC_VERSION))
HI1131_OPENIPC_VERSION = fcfbce2338227e8a3e08f794c63a24286e420578

HI1131_OPENIPC_LICENSE = GPL-2.0

# The vendor's Kconfig is not part of the kernel tree, so what it would set is
# given here. HW_CHR is the vendor's Android crash reporter. RELEASE_TYPE is
# DEBUG unless set, whose memory and timer tracking adds about 1.3 MB of static
# RAM. The driver logs are the same in both.
HI1131_OPENIPC_MODULE_MAKE_OPTS = \
	KERNEL_DIR=$(LINUX_DIR) \
	RELEASE_TYPE=RELEASE \
	CONFIG_HI1131_BOARD_HI3518EV200=y \
	CONFIG_HI110X_KERNEL_MODULES_BUILD_SUPPORT=yes \
	CONFIG_HI1102_PLAT_OAL=y \
	CONFIG_HI1102_PLAT_FRW=y \
	CONFIG_HI1102_PLAT_OAM=y \
	CONFIG_HI1102_PLAT_SDT=y \
	CONFIG_HI1102_PLAT_PM=y \
	CONFIG_HI1102_PLAT_MAIN=y \
	CONFIG_HI1102_PLAT_PS=y \
	CONFIG_HI1102_PLAT_HW_CHR=n \
	CONFIG_HI1102_WIFI_WAL=y \
	CONFIG_HI1102_WIFI_MAIN=y \
	CONFIG_HI1102_WIFI_HMAC=y

# The chip needs RW_asic_3516.bin in /lib/firmware/hi1131, which this package
# does not install. The address and the memory bank value in files/wifi_cfg
# belong to that file.
define HI1131_OPENIPC_INSTALL_TARGET_CMDS
	$(INSTALL) -m 755 -d $(TARGET_DIR)/lib/firmware/hi1131
	$(INSTALL) -m 644 $(HI1131_OPENIPC_PKGDIR)/files/wifi_cfg $(TARGET_DIR)/lib/firmware/hi1131/wifi_cfg
	$(INSTALL) -m 644 $(HI1131_OPENIPC_PKGDIR)/files/hi1131.ini $(TARGET_DIR)/lib/firmware/hi1131/hi1131.ini
endef

$(eval $(kernel-module))
$(eval $(generic-package))
