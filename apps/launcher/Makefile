# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 David Crespo Tascón
#
# launcher: build with `tools/rpi build launcher`. A standard-library kernel
# (as every other app, so rmlook and the shared parts come as they
# are); Wi-Fi from circle-stdlib's own Circle, which builds addon/wlan and its WPA supplicant against newlib.

COMPONENTS = rmlink rmfiles rmsettings rmnet rmapps rmui rmlook rminput rminputui rmnetui rmvideo rmboot filecmd \
	     rmhttps rmunzip rmcatalog

include ../../mk/circle-stdlib.mk

EXTRAINCLUDE += -I$(RASPMETAL)/build/art

OBJS	= main.o kernel.o page.o ui.o settings.o inputpage.o network.o fmpage.o rmui.o rmlook.o rmlink.o rmsettings.o rmclock.o rmnet.o rmfiles.o rmapps.o rminput.o rmpadmap.o rmvideo.o rmboot.o rmfan.o rmbootdraw.o usbdevicefactory.o usbgamepadxboxone.o udpconnection.o \
	  fm.o fmscreen.o fmkeys.o fmhost.o rmlookvideo.o rmimage.o rmimagedevice.o rminputui.o rminputui_pi.o rmnetui.o rmnetui_pi.o rmfileserver.o qrcodegen.o \
	  catalog.o catalogpage.o aboutpage.o rmhttps.o rmunzip.o rmcatalog.o dnsclient.o tcpconnection.o

# before circle-stdlib's own list (newlib, then Circle's libraries, which these use)
EXTRALIBS = $(CIRCLEHOME)/addon/wlan/hostap/wpa_supplicant/libwpa_supplicant.a \
	    $(CIRCLEHOME)/addon/wlan/libwlan.a

# File Commander (components/filecmd) is C17, as in its own app
C_STANDARD = -std=gnu17

include $(CIRCLEHOME)/Rules.mk
include ../../mk/mbedtls.mk
include ../../mk/circle-stdlib-end.mk

include art/logo.mk				# the logos, made at build time (build/art/)
ui.o ui.d kernel.o kernel.d: $(RMP_H)		# .d too: Circle's rules make it first (-MG), which named a missing header bare

-include $(DEPS)
