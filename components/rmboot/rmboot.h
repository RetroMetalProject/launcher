// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// rmboot: what every app does as it starts, so the Pi 4 family's choices reach the apps outside emu_platform (
//emu_platform's own copy, stays in its kernel):
//
// - Keys, in Initialize after USB and the card are up and before any framebuffer: C, H or A tapped while the app starts
//   (composite, HDMI or auto: CRMVideo::BootKey), held or pressed, until 1.5 s after the first keyboard is found (2 s
//   without one); then, on auto, the Pi 4 family's rule (CRMVideo::AutoSwitch: composite when no HDMI display answers).
//   Another output restarts into this app at once, without a frame: a Pi 4 with no display gets none from the firmware,
//   and a framebuffer's failure halts the kernel, so the way out has to come first.
// - HDMIPort, in Run after the link starts: a Pi 4's display on HDMI1 gets neither config.txt's mode nor sound,
//   so the app shows "CONNECT TO HDMI0" instead of itself (wording), redrawn every second, the link running;
//   any key or pad button restarts into this app, and the firmware finds the display at boot.
//
// A restart into this app: app.txt names it again when it was launched (even in development mode), the clock's time is
// left for the next boot, and the Pi reboots, as each app's video restart does.
#ifndef RM_RMBOOT_H
#define RM_RMBOOT_H

#include <circle/types.h>

class CRMInput;
class CRMApps;

class CRMBoot
{
public:
	static void Keys (CRMInput *pInput, CRMApps *pApps);			// returns unless it restarts
	static void HDMIPort (CRMInput *pInput, CRMApps *pApps, const char *pTitle);	// returns unless on HDMI1

	static void Restart (CRMApps *pApps);					// into this app; never returns

private:
	static unsigned s_nDisplayW, s_nDisplayH;	// the firmware's display, asked in Keys (before any framebuffer)
};

#endif
