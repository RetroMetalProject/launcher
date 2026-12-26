// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// The launcher's FILES page: File Commander, as every emulator's FILES (emu_outer.cpp's DrawFiles): what it
// does, Enter opens it full screen (the kernel runs components/filecmd's host), F10 or a pad's Home held 2 s come back.
// Opening it stops NETWORK's FILE SERVER, which the page says beforehand. Portable: the PC's drafts draw it.
#ifndef RM_LAUNCHER_FMPAGE_H
#define RM_LAUNCHER_FMPAGE_H

#include "rmui.h"

struct TLauncherFilesModel
{
	bool			bServerOn = false;	// NETWORK's FILE SERVER is on: opening File Commander stops it
	const char		*pClock = 0, *pBoard = 0, *pVideo = 0;
	const char		*pMessage = 0;		// in the footer in place of the keys
};

void LauncherDrawFiles (const TRMSurface &rSurface, const TRMFont &rFont, const TLauncherFilesModel &rModel);

#endif
