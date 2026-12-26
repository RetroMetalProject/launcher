// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// The launcher's NETWORK page: rmnetui's section (where its drawing moved) under the
// launcher's band, with the launcher's footer.
#include "page.h"
#include "ui.h"

void LauncherDrawNetwork (const TRMSurface &rSurface, const TRMFont &rFont, const TRMFont &rStrong,
			  const TLauncherNetworkModel &rModel)
{
	const TUiLayout L = UiLayout (rSurface, rFont);
	const TUiBand B = {4, 0, rModel.pClock, rModel.pBoard, rModel.pVideo};	// NETWORK, the fifth
	UiDrawBand (rSurface, rFont, rStrong, L, B);
	const TRMNetLayout N = {rSurface, &rFont, L.nPadX, L.nPadY, L.nRow, L.nRowPad, L.nTop, L.nBottom};
	RMNetDraw (N, rModel);

	if (rModel.View == NetworkFiles)
	{
		static const char *const Keys[][2] = {{"Esc", "stop the file server"}, {"Enter", "PIN on or off"}};
		UiDrawFooter (rSurface, rFont, L, Keys, 2, rModel.pMessage, rModel.pBuild);
		return;
	}
	if (rModel.View == NetworkZone)
	{
		static const char *const Keys[][2] = {{"Up Down", "choose"}, {"Enter", "set"}, {"Esc", "back"}};
		UiDrawFooter (rSurface, rFont, L, Keys, 3, rModel.pMessage, rModel.pBuild);
		return;
	}
	if (rModel.View == NetworkJoin || rModel.View == NetworkForget)
	{
		const bool bJoin = rModel.View == NetworkJoin;
		static const char *const JoinKeys[][2] =
			{{"Up Down", "choose"}, {"Enter", "this one"}, {"R", "look again"}, {"Esc", "back"}};
		static const char *const ForgetKeys[][2] = {{"Up Down", "choose"}, {"Enter", "forget it"}, {"Esc", "back"}};
		UiDrawFooter (rSurface, rFont, L, bJoin ? JoinKeys : ForgetKeys, bJoin ? 4 : 3, rModel.pMessage,
			      rModel.pBuild);
		return;
	}
	if (rModel.View == NetworkText)
	{
		static const char *const Keys[][2] =
			{{"Enter", "done"}, {"Backspace", "delete"}, {"F2", "show or hide"}, {"Esc", "back"}};
		UiDrawFooter (rSurface, rFont, L, Keys, 4, rModel.pMessage, rModel.pBuild);
		return;
	}
	static const char *const Keys[][2] =
	{
		{"Left Right", "action"}, {"Enter", "do it"}, {"Ctrl < >", "section"},
	};
	UiDrawFooter (rSurface, rFont, L, Keys, sizeof Keys / sizeof Keys[0], rModel.pMessage, rModel.pBuild);
}
