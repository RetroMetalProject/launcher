// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// catalogpage: the launcher's CATALOG section: the catalog's apps, each one's
// state against the card (NEW, UPDATE, INSTALLED), the selected one's question, an install's progress, a catalog that
// fails its signature. Drafts: `tools/rpi draft launcher --define LAUNCHER_CATALOG`.
#ifndef RM_LAUNCHER_CATALOGPAGE_H
#define RM_LAUNCHER_CATALOGPAGE_H

#include "rmui.h"

struct TLauncherCatalogApp
{
	const char	*pId;		// APPS/<id>/
	const char	*pName;
	const char	*pKind;		// "game", "system", "tool"
	const char	*pText;
	const char	*pLicence;
	const char	*pInstalled;	// installed.txt's version, or 0
	const char	*pOffered;	// the catalog's version on the chosen channel, or 0: none for this board
	unsigned	nBytes;		// this board's zip
};

struct TLauncherCatalogModel
{
	const TLauncherCatalogApp	*pApps = 0;
	int				nApps = 0;
	int				nSelected = 0;
	int				nTop = 0;
	const char			*pWhere = 0;	// the line over the list: where it came from, when, its counts
	const char			*pEmpty = 0;	// in place of the list (no network, not checked yet)
	const char			*pAsk = 0;	// the selected row's question, amber ("ENTER again: ...")
	const char			*pClock = 0, *pBoard = 0, *pVideo = 0;
	const char			*pMessage = 0;	// in the footer in place of the keys
};

void LauncherDrawCatalog (const TRMSurface &rSurface, const TRMFont &rFont, TLauncherCatalogModel &rModel);

// A catalog version as people read it: its hyphens back to spaces ("0.9.0-beta": "0.9.0 beta": a version's
// only hyphens are its spaces). pOut holds nOut bytes.
const char *LauncherShownVersion (const char *pVersion, char *pOut, unsigned nOut);

// What a row offers. A version that differs is an UPDATE when it is newer, or when either isn't a version's numbers (a build ID
// from before 0.9.0 beta); OLDER when the installed one is newer (a test build, a starter card ahead of the
// catalog): ENTER still goes back to it, UPDATE ALL leaves it
enum TLauncherOffer { LauncherOfferNone, LauncherOfferNew, LauncherOfferUpdate, LauncherOfferOlder, LauncherOfferCurrent };
TLauncherOffer LauncherOffer (const TLauncherCatalogApp &rApp);

// The page's section in the header (UiDrawBand): the second, after APPS
static const int LauncherCatalogPage = 1;

#endif
