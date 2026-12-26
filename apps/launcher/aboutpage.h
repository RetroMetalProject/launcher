// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// aboutpage: the launcher's ABOUT section: RETROMETAL in big letters with the launcher's
// decoration, the full name (Retro Metal Project), the build, a few lines about the project, as the emulators' ABOUT
// (components/emu_platform). Drafts: `tools/rpi draft launcher --define LAUNCHER_CATALOG`.
#ifndef RM_LAUNCHER_ABOUTPAGE_H
#define RM_LAUNCHER_ABOUTPAGE_H

#include "rmui.h"

struct TLauncherAboutModel
{
	const char	*pVersion = 0;		// the launcher's version (version.h)
	const char	*pBuild = 0;		// the launcher's build
	const char	*pSlot = 0;		// where it runs from: "slot A", "slot B", "the card's own"
	const char	*pCatalog = 0;		// the catalog's address, or 0: none set
	const char	*pClock = 0, *pBoard = 0, *pVideo = 0;
	const char	*pMessage = 0;		// in the status line, amber
};

void LauncherDrawAbout (const TRMSurface &rSurface, const TRMFont &rFont, const TLauncherAboutModel &rModel);

// The page's section in the header (UiDrawBand): the last
static const int LauncherAboutPage = 6;

#endif
