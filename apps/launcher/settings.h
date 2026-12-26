// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// The launcher's SETTINGS page (no V): the video output and mode as
// rows, chosen with Left and Right and applied with Enter (V is gone), the keyboard's layout, the clock's zone, a
// restart. In rmlook's look. rmvideo's question after a switch (the KEEP dialog) is
// drawn over any page by the kernel.
#ifndef RM_LAUNCHER_SETTINGS_H
#define RM_LAUNCHER_SETTINGS_H

#include "rmlook.h"

struct TLauncherSettingsModel
{
	const TRMLookSetting	*pRows = 0;
	int			nRows = 0;
	int			nSelected = 0;
	const char		*pAsk = 0;		// the selected row's question ("ENTER: switch and restart"), amber
	const char		*pClock = 0, *pBoard = 0, *pVideo = 0;
	const char		*pMessage = 0;		// in the footer in place of the keys
};

void LauncherDrawSettings (const TRMSurface &rSurface, const TRMFont &rFont, const TLauncherSettingsModel &rModel);

#endif
