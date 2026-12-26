// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// aboutpage: the launcher's ABOUT section. See aboutpage.h.
#include "aboutpage.h"

#include <stdio.h>
#include <string.h>

#include "ui.h"

void LauncherDrawAbout (const TRMSurface &S, const TRMFont &F, const TLauncherAboutModel &M)
{
	const TUiLayout Layout = UiLayout (S, F);
	const TUiBand B = {LauncherAboutPage, 0, M.pClock, M.pBoard, M.pVideo};
	RMFill (S, 0, 0, S.nWidth, S.nHeight, UiBlack);
	UiDrawBand (S, F, F, Layout, B);
	const TRMLook L = UiLook (S, F);
	const TRMFont &T = *L.pText, &Small = *L.pSmall;

	// the name in big letters, the decoration beside it
	static const char Name[] = "RETROMETAL";
	int y = Layout.nTop + RMLookC (L, 6, 36);
	const int k = L.bComposite ? 2 : RMLookBig (L), tw = RMTextWidth (Name, *L.pTitle) * k, th = L.pTitle->nHeight * k;
	const int gap = RMLookC (L, 8, 24), dw = RMLookDecoWidth (UiDeco (), th), nx = (S.nWidth - tw - gap - dw) / 2;
	RMTextScaled (S, nx, y, Name, *L.pTitle, k, RMLookHeadText, RMLookBack);
	RMLookDecorate (S, UiDeco (), nx + tw + gap + dw, y, th, RMLookBack);
	y += th + RMLookC (L, 6, 24);

	static const char Full[] = "Retro Metal Project";
	RMText (S, (S.nWidth - RMTextWidth (Full, T)) / 2, y, Full, T, RMLookText, RMLookBack);
	y += T.nHeight + RMLookC (L, 1, 8);
	char Build[64];
	snprintf (Build, sizeof Build, "launcher %s (build %s)%s%s", M.pVersion != 0 ? M.pVersion : "",
		  M.pBuild != 0 ? M.pBuild : "", M.pSlot != 0 ? ", " : "", M.pSlot != 0 ? M.pSlot : "");
	RMText (S, (S.nWidth - RMTextWidth (Build, T)) / 2, y, Build, T, RMLookDim, RMLookBack);
	y += T.nHeight + RMLookC (L, 4, 24);

	const int w = S.nWidth - 2 * L.nPad - RMLookC (L, 0, 160);
	y = RMLookParagraph (L, y, w, "Emulators and Games for the Raspberry Pi, without Linux.", Small, RMLookText)
	    + RMLookC (L, 3, 16);
	char Catalog[200];
	snprintf (Catalog, sizeof Catalog, "Catalog: %s", M.pCatalog != 0 ? M.pCatalog : "none set");
	y = RMLookParagraph (L, y, w, Catalog, Small, RMLookDim) + RMLookC (L, 3, 16);
	y = RMLookParagraph (L, y, w, "Free software: GPL-3.0-or-later as a whole, built on Circle and Mbed TLS. Each app's "
				 "source is where its catalog entry says.", Small, RMLookDim) + RMLookC (L, 3, 16);
	RMLookParagraph (L, y, w, "Raspberry Pi is a trademark of Raspberry Pi Ltd.", Small, RMLookDim);

	// the board at the right (the video is the footer's)
	if (M.pMessage != 0) RMLookStatusLine (L, Name, M.pMessage, RMLookFolder);
	else RMLookStatusLine (L, Name, M.pBoard != 0 ? M.pBoard : "");
	static const char *const Keys[][2] = {{"Ctrl < >", "section"}};
	UiDrawFooter (S, F, Layout, Keys, sizeof Keys / sizeof Keys[0], 0, 0);
}
