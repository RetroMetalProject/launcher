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

	// the RMP logo and the full name in big letters: on HDMI the logo, 192 rows, over the name
	// in a line; on a TV's frame the logo at the left, the name in three lines as high at its right
	const rmlook_icon_t &Logo = UiLogo (L);
	const TRMFont &Title = *L.pTitle;
	auto Big = [&] (int x, int yText, const char *pText, int k)
	{
		RMTextScaled (S, x, yText, pText, Title, k, RMLookHeadText, RMLookBack);
	};
	int y = Layout.nTop + RMLookC (L, S.nHeight >= 400 ? 24 : 12, 30);
	if (L.bComposite)
	{
		static const char *const Words[] = {"RETRO", "METAL", "PROJECT"};
		const int k = 2, nGap = 3 * Title.nWidth, nStep = (Logo.height - Title.nHeight * k) / 2;
		const int wText = RMTextWidth (Words[2], Title) * k, x = (S.nWidth - wText - nGap - Logo.width) / 2;
		for (int i = 0; i < 3; i++) Big (x + Logo.width + nGap, y + i * nStep, Words[i], k);
		RMLookPicture (S, x, y, Logo);
		y += Logo.height + 8;
	}
	else
	{
		static const char Name[] = "RETRO METAL PROJECT";
		const int k = RMLookBig (L);
		RMLookPicture (S, (S.nWidth - Logo.width) / 2, y, Logo);
		y += Logo.height + 20;
		Big ((S.nWidth - RMTextWidth (Name, Title) * k) / 2, y, Name, k);
		y += Title.nHeight * k + 24;
	}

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
	if (M.pMessage != 0) RMLookStatusLine (L, UiName, M.pMessage, RMLookFolder);
	else RMLookStatusLine (L, UiName, M.pBoard != 0 ? M.pBoard : "");
	static const char *const Keys[][2] = {{"Ctrl < >", "section"}};
	UiDrawFooter (S, F, Layout, Keys, sizeof Keys / sizeof Keys[0], 0, 0);
}
