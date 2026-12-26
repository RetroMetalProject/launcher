// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// rmboot's notice. See rmbootdraw.h. The layout and colours are emu_platform's (emu_screens.cpp: Layout, EmuDrawProgress).
#include "rmbootdraw.h"

#include "fonts/terminusbold16x8.h"
#include "fonts/terminusbold20x10.h"
#include "fonts/terminusbold32x16.h"

static const uint32_t Black	= RMUI_RGB (0x00, 0x00, 0x00);
static const uint32_t Band	= RMUI_RGB (0x10, 0x2C, 0x84);
static const uint32_t BandText	= RMUI_RGB (0xD8, 0xDC, 0xE8);
static const uint32_t Tab	= RMUI_RGB (0xFF, 0xD2, 0x3C);
static const uint32_t White	= RMUI_RGB (0xFF, 0xFF, 0xFF);
static const uint32_t Grey	= RMUI_RGB (0xA0, 0xA0, 0xA8);
static const uint32_t Yellow	= RMUI_RGB (0xFF, 0xE0, 0x66);

const TRMFont &RMBootFont (int nHeight)
{
	return nHeight >= 1080 ? terminusbold32x16 : nHeight >= 700 ? terminusbold20x10 : terminusbold16x8;
}

static void Centred (const TRMSurface &S, const TRMFont &F, int y, const char *p, int nScale, uint32_t Fg)
{
	if (p == 0 || *p == '\0') return;
	const int w = RMTextWidth (p, F) * nScale;
	const int x = w < S.nWidth ? (S.nWidth - w) / 2 : 0;
	if (nScale == 1) RMText (S, x, y, p, F, Fg, Black, S.nWidth - x);
	else RMTextScaled (S, x, y, p, F, nScale, Fg, Black);
}

void RMBootDrawNotice (const TRMSurface &S, const TRMFont &F, const TRMBootNotice &N)
{
	const int nPadX = F.nWidth;
	const int nPadY = F.nHeight / 4 > 2 ? F.nHeight / 4 : 2;
	const int nBand = F.nHeight + 2 * nPadY;
	RMFill (S, 0, 0, S.nWidth, S.nHeight, Black);

	// the title band
	RMFill (S, 0, 0, S.nWidth, nBand, Band);
	const int nTab = nPadX + RMTextWidth (N.pTitle, F) + nPadX;
	RMFill (S, 0, 0, nTab, nBand, Tab);
	RMText (S, nPadX, nPadY, N.pTitle, F, Black, Tab);
	if (N.pRight != 0) RMText (S, nTab + nPadX, nPadY, N.pRight, F, BandText, Band, S.nWidth - nTab - 2 * nPadX);

	// the block, centred between the bands, in rows of the font: the heading 4 times as big (less if it doesn't fit),
	// 1.5 rows, the line, 2.5, the step twice as big, 1, the detail
	int nScale = 4;
	const int nHeadW = RMTextWidth (N.pHeading, F);
	while (nScale > 1 && nHeadW * nScale > S.nWidth - 4 * nPadX) nScale--;
	const int h = F.nHeight;
	int nStepScale = 2;
	while (nStepScale > 1 && RMTextWidth (N.pStep, F) * nStepScale > S.nWidth - 2 * nPadX) nStepScale--;
	const int nBlock = nScale * h + 3 * h / 2 + h + 5 * h / 2 + nStepScale * h + h + h;
	const int nBody = S.nHeight - 2 * nBand;
	int y = nBand + (nBody > nBlock ? (nBody - nBlock) / 2 : 0);
	Centred (S, F, y, N.pHeading, nScale, White);
	y += nScale * h + 3 * h / 2;
	Centred (S, F, y, N.pLine, 1, Grey);
	y += h + 5 * h / 2;
	Centred (S, F, y, N.pStep, nStepScale, Yellow);
	y += nStepScale * h + h;
	Centred (S, F, y, N.pDetail, 1, Grey);

	// the footer band
	const int yf = S.nHeight - nBand;
	RMFill (S, 0, yf, S.nWidth, nBand, Band);
	if (N.pBuild != 0) RMTextRight (S, S.nWidth - nPadX, yf + nPadY, N.pBuild, F, BandText, Band);
}
