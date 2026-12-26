// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// The launcher's pages: APPS, INPUT (once CONTROLLERS; rminputui's),
// NETWORK, drawn with rmui. Portable: the kernel and the PC draft tool (apps/launcher/host) draw the same picture from
// the same model.
#ifndef RM_LAUNCHER_PAGE_H
#define RM_LAUNCHER_PAGE_H

#include "rmui.h"

/* ---------------------------------------------------------------- APPS */

struct TLauncherApp
{
	const char	*pFolder;	// APPS/<folder>/
	const char	*pTitle;	// info.txt's title, else the folder
	const char	*pKind;		// "game", "system", "tool" or ""
	const char	*pText;		// info.txt's text, or ""
	const char	*pVersion;	// info.txt's version, or ""
	unsigned	nKernelBytes;	// 0: no kernel for this board
};

// A row of the list in an order: an app, or a heading ("GAMES") in the order by kind
struct TLauncherRow
{
	int		nApp;		// index into pApps; -1 for a heading
	const char	*pHeading;
};

struct TLauncherModel
{
	const TLauncherApp	*pApps = 0;
	int			nApps = 0;
	const TLauncherRow	*pRows = 0;	// the list in its order; 0: the apps as they are
	int			nRows = 0;
	int			nSelected = 0;	// a row (an app's row, never a heading)
	int			nTop = 0;	// first row shown; LauncherDrawApps keeps the selection visible
	const char		*pLast = 0;	// folder app.txt named last, or 0
	const char		*pOrder = 0;	// "A-Z", "BY KIND", "RECENT"
	const char		*pClock = 0;	// "22:58", or 0 until the clock is known
	const char		*pBoard = 0;	// "Pi 3 Model B+"
	const char		*pVideo = 0;	// "HDMI 720p60"
	const char		*pBuild = 0;	// the launcher's build
	const char		*pKernel = 0;	// the kernel file name for this board, "kernel8.img"
	const char		*pMessage = 0;	// shown in the footer in place of the keys, or 0
};

// Draws the whole page. Adjusts rModel.nTop so that the selection is on screen. pStrong, a font of the
// same cell size (e.g. its bold), if given, draws the apps' titles and the page's name.
void LauncherDrawApps (const TRMSurface &rSurface, const TRMFont &rFont, TLauncherModel &rModel,
		       const TRMFont *pStrong = 0);

// Rows of the list at this font and screen (for PgUp and PgDn)
int LauncherListRows (const TRMSurface &rSurface, const TRMFont &rFont);

/* ---------------------------------------------------------------- INPUT */

// rminputui's section (every app's INPUT) under the launcher's band, its keys in the launcher's footer; the
// model and state filled and run by rminputui_pi's CRMInputHost on the Pi, by hand in the PC's draft
#include "rminputui.h"

struct TLauncherInputFrame
{
	const char	*pClock = 0;
	const char	*pBoard = 0;
	const char	*pVideo = 0;
	const char	*pMessage = 0;	// in the footer in place of the keys, or 0
};

void LauncherDrawInput (const TRMSurface &rSurface, const TRMFont &rFont, const TRMFont &rStrong,
			const TRMInputModel &rModel, TRMInputState *pState, const TLauncherInputFrame &rFrame);

/* ---------------------------------------------------------------- NETWORK */

// rmnetui's section (the launcher's page moved there, every app's NETWORK) under the launcher's band, its keys
// in the launcher's footer; the launcher's names for its types kept
#include "rmnetui.h"

typedef TRMNetView TNetworkView;
static const TRMNetView NetworkMain = RMNetMain, NetworkZone = RMNetZone, NetworkFiles = RMNetFiles,
			NetworkJoin = RMNetJoin, NetworkText = RMNetText, NetworkForget = RMNetForget;
typedef TRMNetWiFi TLauncherWiFi;

struct TLauncherNetworkModel : TRMNetModel
{
	const char		*pClock = 0;		// the title band's "22:58"
	const char		*pBoard = 0;
	const char		*pVideo = 0;
	const char		*pBuild = 0;
	const char		*pMessage = 0;
};

void LauncherDrawNetwork (const TRMSurface &rSurface, const TRMFont &rFont, const TRMFont &rStrong,
			  const TLauncherNetworkModel &rModel);

#endif
