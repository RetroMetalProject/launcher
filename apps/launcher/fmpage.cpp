// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// The launcher's FILES page (fmpage.h), drawn as every emulator's FILES (emu_outer.cpp's DrawFiles) in the launcher's
// band and footer.
#include "fmpage.h"

#include "ui.h"

void LauncherDrawFiles (const TRMSurface &S, const TRMFont &F, const TLauncherFilesModel &M)
{
	const TUiLayout L = UiLayout (S, F);
	const TUiBand B = {2, 0, M.pClock, M.pBoard, M.pVideo};	// FILES, the third
	RMFill (S, 0, 0, S.nWidth, S.nHeight, UiBlack);
	UiDrawBand (S, F, F, L, B);
	const TRMLook K = UiLook (S, F);
	const TRMFont &T = *K.pText;
	const int w = S.nWidth - 2 * K.nPad, nLine = T.nHeight + RMLookC (K, 2, 8);
	int y = L.nTop + RMLookC (K, 8, 30);
	RMText (S, K.nPad, y, "FILE COMMANDER", T, RMLookCyan, RMLookBack, w);
	y += nLine + RMLookC (K, 4, 14);
	RMText (S, K.nPad, y, "Copy, move and delete the card's files.", T, RMLookText, RMLookBack, w);
	y += nLine + RMLookC (K, 6, 24);
	static const char *const Keys[][2] = {
		{"ENTER, A", "open File Commander"}, {"F10, HOME HELD", "back here"}, {"F1", "its keys, inside"}, {0, 0}};
	const int kx = K.nPad + RMTextWidth ("F10, HOME HELD", T) + RMLookC (K, 12, 30);
	for (int i = 0; Keys[i][0] != 0; i++, y += nLine)
	{
		RMText (S, K.nPad, y, Keys[i][0], T, RMLookCyan, RMLookBack);
		RMText (S, kx, y, Keys[i][1], T, RMLookText, RMLookBack, S.nWidth - kx - K.nPad);
	}
	if (M.bServerOn)			// the server and File Commander never write the card at once
	{
		y += RMLookC (K, 6, 24);
		RMText (S, K.nPad, y, "The file server is on: opening File Commander stops it.", T, RMLookFolder, RMLookBack, w);
	}
	RMLookStatusLine (K, "FILES", "SD card");
	static const char *const Foot[][2] = {{"Enter", "open"}, {"Ctrl < >", "section"}};
	UiDrawFooter (S, F, L, Foot, sizeof Foot / sizeof Foot[0], M.pMessage, 0);
}
