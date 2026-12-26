// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// The launcher's INPUT page: rminputui's section, every app's INPUT, under the launcher's band; its keys
// as the launcher's footer pairs. Replaces controllers.cpp (CONTROLLERS), whose drawing moved into rminputui.
#include "page.h"
#include "ui.h"

void LauncherDrawInput (const TRMSurface &S, const TRMFont &F, const TRMFont &Strong, const TRMInputModel &M,
			TRMInputState *pState, const TLauncherInputFrame &Fr)
{
	const TUiLayout L = UiLayout (S, F);
	const TUiBand B = {3, 0, Fr.pClock, Fr.pBoard, Fr.pVideo};	// INPUT, the fourth
	UiDrawBand (S, F, Strong, L, B);
	RMFill (S, 0, L.nTop, S.nWidth, L.nBottom - L.nTop, UiBlack);
	const TRMLook K = UiLook (S, F);
	RMInputDraw (K, L.nTop + RMLookC (K, 2, 6), M, pState);
	pState->bShown = true;
	// the section's keys (key, what it does, ...) as the footer's pairs; Esc at the top goes nowhere in the launcher
	const char *const *pKeys = RMInputFooter (M, *pState, false);
	const char *Keys[8][2];
	int n = 0;
	for (; n < 8 && pKeys[2 * n] != 0; n++)
	{
		Keys[n][0] = pKeys[2 * n];
		Keys[n][1] = pKeys[2 * n + 1];
	}
	UiDrawFooter (S, F, L, Keys, n, Fr.pMessage, 0);
}
