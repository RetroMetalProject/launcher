// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// rmboot's notice, drawn without Circle (rmui), so the PC's drafts use the same code: the screen an app shows instead of
// itself when a Pi 4's display is on HDMI1, in the emulators' look (emu_platform's
// EmuDrawProgress without its bar).
#ifndef RM_RMBOOTDRAW_H
#define RM_RMBOOTDRAW_H

#include "rmui.h"

struct TRMBootNotice
{
	const char	*pTitle;	// black on yellow, top left: the app's name
	const char	*pRight;	// beside it: "APPS/240p/  Pi 400"
	const char	*pHeading;	// "CONNECT TO HDMI0", four times as big (less if it doesn't fit)
	const char	*pLine;		// grey
	const char	*pStep;		// yellow, twice as big
	const char	*pDetail;	// grey: where HDMI0 is on this board
	const char	*pBuild;	// right in the footer band: "240p 09d932c"
};

// The font for a frame this tall: Terminus Bold 32 x 16 at 1080 lines, 20 x 10 at 720, 16 x 8 below
const TRMFont &RMBootFont (int nHeight);

void RMBootDrawNotice (const TRMSurface &rSurface, const TRMFont &rFont, const TRMBootNotice &rNotice);

#endif
