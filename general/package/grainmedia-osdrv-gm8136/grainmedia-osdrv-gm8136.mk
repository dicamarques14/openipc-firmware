################################################################################
#
# grainmedia-osdrv-gm8136
#
################################################################################

GRAINMEDIA_OSDRV_GM8136_VERSION =
GRAINMEDIA_OSDRV_GM8136_SITE =
GRAINMEDIA_OSDRV_GM8136_LICENSE = MIT
GRAINMEDIA_OSDRV_GM8136_LICENSE_FILES = LICENSE

define GRAINMEDIA_OSDRV_GM8136_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -shared -fPIC $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/src/jrsflip.c $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/src/jrsaudio.c -o $(@D)/libjrsflip.so -ldl
endef

define GRAINMEDIA_OSDRV_GM8136_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 755 $(@D)/libjrsflip.so $(TARGET_DIR)/usr/lib/libjrsflip.so
	$(INSTALL) -m 755 -d $(TARGET_DIR)/etc/sensors
	$(INSTALL) -m 644 -t $(TARGET_DIR)/etc/sensors $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/sensor/config/*

	$(INSTALL) -m 755 -d $(TARGET_DIR)/lib/modules/3.3.0/grainmedia
	$(INSTALL) -m 644 -t $(TARGET_DIR)/lib/modules/3.3.0/grainmedia $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/kmod/*.ko

	$(INSTALL) -m 755 -d $(TARGET_DIR)/usr/bin
	$(INSTALL) -m 755 -t $(TARGET_DIR)/usr/bin $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/script/load*
	$(INSTALL) -m 755 -t $(TARGET_DIR)/usr/bin $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/sample/*

	$(INSTALL) -D -m 644 $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/majestic.yaml $(TARGET_DIR)/usr/share/jrs/majestic.yaml

	$(INSTALL) -m 755 -d $(TARGET_DIR)/etc/init.d
	$(INSTALL) -m 755 -t $(TARGET_DIR)/etc/init.d $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/script/S96sc1045
	$(INSTALL) -m 755 -t $(TARGET_DIR)/etc/init.d $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/script/S97reset
	$(INSTALL) -m 755 -t $(TARGET_DIR)/etc/init.d $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/script/S97center
	$(INSTALL) -m 755 -t $(TARGET_DIR)/etc/init.d $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/script/S94jrs

	$(INSTALL) -m 755 -d $(TARGET_DIR)/usr/lib/sensors
	#$(INSTALL) -m 644 -t $(TARGET_DIR)/usr/lib/sensors $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/sensor/*.so

	$(INSTALL) -m 755 -d $(TARGET_DIR)/usr/lib
	$(INSTALL) -m 644 -t $(TARGET_DIR)/usr/lib/ $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/lib/*.so
endef

# Kept in the tree, left out of the image: load_grainmedia never inserts the
# LCD controller (flcd200-*), PWM timer or power monitor drivers, and nothing
# runs the SDK's sample encoders; majestic encodes. About 320 KB of squashfs on
# gm8135_lite, which sat at its 5120 KB cap. A target-finalize hook on the
# merged $(TARGET_DIR), as hisilicon-opensdk prunes cv6xx lite, so an output
# directory built before this still loses them; depmod runs again after.
define GRAINMEDIA_OSDRV_GM8136_PRUNE
	rm -f $(addprefix $(TARGET_DIR)/lib/modules/3.3.0/grainmedia/, \
		flcd200-common.ko flcd200-pip.ko ftpwmtmr010.ko pmonitor.ko)
	rm -f $(TARGET_DIR)/usr/bin/encode_with_osd_v1 $(TARGET_DIR)/usr/bin/encode_with_snapshot
	$(LINUX_RUN_DEPMOD)
	# Horizontal flip for this board's picture, see files/src/jrsflip.c.
	grep -q libjrsflip $(TARGET_DIR)/etc/init.d/S95majestic || \
		sed -i '/^DAEMON_ARGS=/a export LD_PRELOAD=/usr/lib/libjrsflip.so' $(TARGET_DIR)/etc/init.d/S95majestic
	rm -f $(TARGET_DIR)/usr/sbin/fw_printenv $(TARGET_DIR)/usr/sbin/fw_setenv
	$(INSTALL) -m 755 $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/script/fw_printenv $(TARGET_DIR)/usr/sbin/fw_printenv
	printf '#!/bin/sh\nexit 1\n' > $(TARGET_DIR)/usr/sbin/fw_setenv
	chmod 755 $(TARGET_DIR)/usr/sbin/fw_setenv
	# The web UI asks for 5 steps per click at 10 ms each, which is slow on
	# this pan head: move 8 times as far, at 1 ms.
	if [ -f $(TARGET_DIR)/var/www/cgi-bin/j/ptz.cgi ]; then \
		sed -i 's/gpio-motors "$$HORIZONTAL" "$$VERTICAL" [0-9]*$$/gpio-motors "$$((HORIZONTAL * 8))" "$$((VERTICAL * 8))" 1/' $(TARGET_DIR)/var/www/cgi-bin/j/ptz.cgi; \
	fi
	echo mt7601sta-generic > $(TARGET_DIR)/etc/wlandev
	# Optional, holds the WiFi password: copy wlan.conf into files/ to bake it in.
	if [ -f $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/wlan.conf ]; then \
		$(INSTALL) -m 600 $(GRAINMEDIA_OSDRV_GM8136_PKGDIR)/files/wlan.conf $(TARGET_DIR)/etc/wlan.conf; \
	fi
endef
GRAINMEDIA_OSDRV_GM8136_TARGET_FINALIZE_HOOKS += GRAINMEDIA_OSDRV_GM8136_PRUNE

$(eval $(generic-package))
