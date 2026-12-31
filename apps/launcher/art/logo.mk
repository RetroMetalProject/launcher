# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 David Crespo Tascón
#
# The launcher's logos: RMP in chrome on ABOUT (rmp-logo.png) and the red, green and blue icon at
# the right end of its bands (rmp-icon.png), made into build/art/ headers by tools/logo2c.py at the sizes drawn; the file
# server's icon (rmp-icon-web.png, twice its 46 x 44) by tools/bin2c.py. The sizes: HDMI 720p's square pixels; composite's
# 240 rows and 480 (interlaced) with NTSC's narrow pixels, PAL's wider ones apart, in the
# same order without HDMI's (ui.cpp picks). The icon's heights are
# rmlook's for a band's (RMLookDecorate): the header's and a box's title band. Included by the kernel's Makefile;
# `tools/rpi draft launcher` runs it on its own, with RASPMETAL the repository's root.
RMP_ART    = $(RASPMETAL)/apps/launcher/art
RMP_H      = $(RASPMETAL)/build/art/rmplogo.h $(RASPMETAL)/build/art/rmplogopal.h $(RASPMETAL)/build/art/rmpicon.h \
	     $(RASPMETAL)/build/art/rmpiconpal.h $(RASPMETAL)/build/art/rmpiconweb.h

rmp-art: $(RMP_H)
.PHONY: rmp-art

$(RASPMETAL)/build/art/rmplogo.h: SIZES    = 192x192 126x56 126x112
$(RASPMETAL)/build/art/rmplogopal.h: SIZES = 105x56 105x112
$(RASPMETAL)/build/art/rmpicon.h: SIZES    = 45x44 37x36 37x16 28x12 37x32 23x20
$(RASPMETAL)/build/art/rmpiconpal.h: SIZES = 31x16 23x12 31x32 19x20

$(RASPMETAL)/build/art/rmplogo.h $(RASPMETAL)/build/art/rmplogopal.h: $(RMP_ART)/rmp-logo.png
$(RASPMETAL)/build/art/rmpicon.h $(RASPMETAL)/build/art/rmpiconpal.h: $(RMP_ART)/rmp-icon.png
$(filter-out %web.h,$(RMP_H)): $(RASPMETAL)/tools/logo2c.py $(RMP_ART)/logo.mk
	@mkdir -p $(dir $@)
	python3 $(RASPMETAL)/tools/logo2c.py $(filter %.png,$^) $(basename $(notdir $@)) $(SIZES) > $@.tmp && mv $@.tmp $@

$(RASPMETAL)/build/art/rmpiconweb.h: $(RMP_ART)/rmp-icon-web.png $(RASPMETAL)/tools/bin2c.py
	@mkdir -p $(dir $@)
	python3 $(RASPMETAL)/tools/bin2c.py $< rmpiconweb > $@.tmp && mv $@.tmp $@
