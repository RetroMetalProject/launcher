// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// The launcher's SETTINGS page (settings.h).
#include "settings.h"

#include <string>
#include "ui.h"

void LauncherDrawSettings (const TRMSurface &S, const TRMFont &F, const TLauncherSettingsModel &M)
{
	const TUiLayout L = UiLayout (S, F);
	const TUiBand B = {5, 0, M.pClock, M.pBoard, M.pVideo};	// SETTINGS, the sixth
	RMFill (S, 0, 0, S.nWidth, S.nHeight, UiBlack);
	UiDrawBand (S, F, F, L, B);
	const TRMLook K = UiLook (S, F);
	RMLookSettingsBody (K, L.nTop + RMLookC (K, 4, 16), M.pRows, M.nRows, M.nSelected);
	std::string Left;
	const char *pRight = "";
	if (M.nSelected >= 0 && M.nSelected < M.nRows)
	{
		const TRMLookSetting &R = M.pRows[M.nSelected];
		Left = std::string (R.pLabel) + ": " + (R.pValue != 0 ? R.pValue : "");
		pRight = M.pAsk != 0 ? M.pAsk : R.bChange ? "< > change" : "";
	}
	RMLookStatusLine (K, Left.c_str (), pRight, M.pAsk != 0 ? RMLookFolder : RMLookDim);
	static const char *const Keys[][2] = {{"Up Down", "choose"}, {"< >", "change"}, {"Enter", "apply"}, {"Ctrl < >", "section"}};
	UiDrawFooter (S, F, L, Keys, sizeof Keys / sizeof Keys[0], M.pMessage, 0);
}
