// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// The launcher's shared drawing (ui.h).
#include "ui.h"

#include <stdio.h>

// The logos, made at build time (art/logo.mk): the icon at the right end of every band, the
// chrome one on ABOUT; NTSC's composite pixels and PAL's have their own widths
#include "rmpicon.h"
#include "rmpiconpal.h"
#include "rmplogo.h"
#include "rmplogopal.h"

static const int nIcons = (int) (sizeof rmpicon / sizeof rmpicon[0]);
static const int nLogos = (int) (sizeof rmplogo / sizeof rmplogo[0]);
static const int nIconsHD = nIcons - (int) (sizeof rmpiconpal / sizeof rmpiconpal[0]);	// PAL's have no HDMI sizes
static const int nLogosHD = nLogos - (int) (sizeof rmplogopal / sizeof rmplogopal[0]);
static_assert (nIconsHD == 2 && nLogosHD == 1, "art/logo.mk's sizes");
static rmlook_icon_t s_Icons[nIcons], s_Logos[nLogos];
static rmlook_deco_t s_Deco = {RMLOOK_DECO_ICON, 0, {0}, s_Icons};

void UiSetPAL (bool bPAL)
{
	auto Pick = [] (rmlook_icon_t *pOut, const auto &rFrom)
	{
		for (const auto &P : rFrom) *pOut++ = {P.nWidth, P.nHeight, P.pPixels};
	};
	Pick (s_Icons, rmpicon);
	Pick (s_Logos, rmplogo);
	if (bPAL)
	{
		Pick (s_Icons + nIconsHD, rmpiconpal);
		Pick (s_Logos + nLogosHD, rmplogopal);
	}
	s_Deco.count = nIcons;
}

const rmlook_deco_t *UiDeco (void)
{
	if (s_Deco.count == 0) UiSetPAL (false);
	return &s_Deco;
}

const rmlook_icon_t &UiLogo (const TRMLook &L)
{
	UiDeco ();
	return s_Logos[!L.bComposite ? 0 : L.S.nHeight < 400 ? 1 : 2];		// art/logo.mk's order
}

static const char *s_pVideo;		// the band's, for the footer's right (the look's footer shows the video)

TRMLook UiLook (const TRMSurface &rSurface, const TRMFont &rFont)
{
	const bool bHDMI = rSurface.nWidth >= 1280;
	TRMLook L = RMLookLayout (rSurface, !bHDMI, false, false, UiName, UiDeco ());
	if (!bHDMI)				// the launcher's own safe area already: no margins of the look's
	{
		const bool bTall = rSurface.nHeight >= 400;
		L.S = L.Full = rSurface;
		L.pTitle = L.pText = L.pSmall = &rFont;
		L.nTitleScale = 2;
		L.nRow = bTall ? 20 : 10;
		L.nHead = bTall ? 40 : 20;
		L.nFoot = bTall ? 24 : 12;
		L.nPad = 4;
	}
	return L;
}

TUiLayout UiLayout (const TRMSurface &rSurface, const TRMFont &rFont)
{
	TUiLayout L;
	L.nPadX = rFont.nWidth;
	L.nPadY = rFont.nHeight / 4 > 2 ? rFont.nHeight / 4 : 2;
	L.nBand = rFont.nHeight + 2 * L.nPadY;
	// 8-pixel text (composite's 8 x 8 cells, as the CVBS launcher) gets 8-pixel rows: its glyphs keep
	// their own spacing
	L.nRowPad = rFont.nHeight <= 8 ? 0 : rFont.nHeight / 8 > 1 ? rFont.nHeight / 8 : 1;
	L.nRow = rFont.nHeight + 2 * L.nRowPad;
	L.nTop = L.nBand;
	const TRMLook K = UiLook (rSurface, rFont);	// the look's bands
	L.nTop = K.nHead + RMLookC (K, 1, 2);
	L.nBottom = rSurface.nHeight - K.nFoot;
	L.nBand = K.nFoot;

	return L;
}

void UiDrawBand (const TRMSurface &S, const TRMFont &F, const TRMFont &Strong, const TUiLayout &L,
		 const TUiBand &B)
{
	// the look's header: LAUNCHER, the pages, the decoration; the clock (and APPS' order) left of the decoration
	(void) Strong, (void) L;
	// CATALOG second, ABOUT last; INPUT; FILES
	static const char *const LookPages[] = {"APPS", "CATALOG", "FILES", "INPUT", "NETWORK", "SETTINGS", "ABOUT"};
	const int nActive = B.nPage;
	const int nPages = (int) (sizeof LookPages / sizeof LookPages[0]);
	const TRMLook K = UiLook (S, F);
	RMLookHeader (K, LookPages, nPages, nActive);
	s_pVideo = B.pVideo;
	int xr = S.nWidth - RMLookC (K, 2, 16) - RMLookDecoWidth (&s_Deco, K.nHead) - RMLookC (K, 6, 20);
	const TRMFont &T = *K.pText;
	const int ty = (K.nHead - T.nHeight) / 2;
	int xEnd = K.nPad + RMTextWidth (UiName, *K.pTitle) * K.nTitleScale + RMLookC (K, 16, 40);
	for (int i = 0; i < nPages; i++) xEnd += RMTextWidth (LookPages[i], T) + 2 * RMLookC (K, 4, 12) + RMLookC (K, 2, 6);
	if (B.pClock != 0 && xr - RMTextWidth (B.pClock, T) > xEnd)
	{
		xr -= RMTextRight (S, xr, ty, B.pClock, T, RMLookHeadText, RMLookHead) + 2 * T.nWidth;
	}
	if (B.pOrder != 0 && xr - RMTextWidth (B.pOrder, T) > xEnd)
	{
		RMTextRight (S, xr, ty, B.pOrder, T, RMLookFolder, RMLookHead);
	}
}

void UiDrawFooter (const TRMSurface &S, const TRMFont &F, const TUiLayout &L, const char *const (*pKeys)[2],
		   int nKeys, const char *pMessage, const char *pRight)
{
	// the look's footer: each key cyan in capitals, what it does dim; a message amber instead; the video at the right
	(void) L, (void) pRight;
	const TRMLook K = UiLook (S, F);
	const TRMFont &T = *K.pSmall;
	const int h = K.nFoot, y = S.nHeight - h, ty = y + (h - T.nHeight) / 2;
	RMFill (S, 0, y, S.nWidth, h, RMLookFoot);
	if (!K.bComposite) RMFill (S, 0, y, S.nWidth, 1, RMLookEdge);
	char Right[64];
	snprintf (Right, sizeof Right, "%s", s_pVideo != 0 ? s_pVideo : "");
	const int xEnd = S.nWidth - K.nPad - RMTextWidth (Right, T) - 2 * T.nWidth;
	if (pMessage != 0)
	{
		RMText (S, K.nPad, ty, pMessage, T, RMLookFolder, RMLookFoot, xEnd - K.nPad);
	}
	else
	{
		int x = K.nPad;
		for (int i = 0; i < nKeys; i++)
		{
			char Key[32];
			UiUpper (Key, pKeys[i][0], sizeof Key);
			const int w = RMTextWidth (Key, T) + T.nWidth + RMTextWidth (pKeys[i][1], T);
			if (x + w > xEnd) break;		// a narrow frame: the keys that fit
			x += RMText (S, x, ty, Key, T, RMLookCyan, RMLookFoot) + T.nWidth;
			x += RMText (S, x, ty, pKeys[i][1], T, RMLookTabText, RMLookFoot) + RMLookC (K, 16, 28);
		}
	}
	RMTextRight (S, S.nWidth - K.nPad, ty, Right, T, RMLookTabText, RMLookFoot);
}

int UiEqual (const char *a, const char *b)
{
	if (a == 0 || b == 0)
	{
		return 0;
	}
	while (*a != '\0' && *a == *b)
	{
		a++, b++;
	}

	return *a == *b;
}

void UiFormatSize (char *pOut, unsigned nBytes)
{
	char Digits[16];
	unsigned n, nTenths = 0;
	const char *pUnit;
	if (nBytes >= 1024 * 1024)
	{
		n = nBytes / (1024 * 1024);
		nTenths = nBytes % (1024 * 1024) * 10 / (1024 * 1024);
		pUnit = " MB";
	}
	else
	{
		n = (nBytes + 1023) / 1024;
		pUnit = " KB";
	}

	int i = 0;
	do
	{
		Digits[i++] = '0' + n % 10;
		n /= 10;
	}
	while (n != 0);
	while (i > 0)
	{
		*pOut++ = Digits[--i];
	}
	if (pUnit[1] == 'M')
	{
		*pOut++ = '.';
		*pOut++ = '0' + nTenths;
	}
	while (*pUnit != '\0')
	{
		*pOut++ = *pUnit++;
	}
	*pOut = '\0';
}

void UiUpper (char *pOut, const char *pIn, int nMax)
{
	int i = 0;
	for (; pIn[i] != '\0' && i < nMax - 1; i++)
	{
		const char ch = pIn[i];
		pOut[i] = ch >= 'a' && ch <= 'z' ? ch - 32 : ch;
	}
	pOut[i] = '\0';
}

const char *UiWrapLine (const char *pText, int nChars, char *pLine)
{
	while (*pText == ' ')
	{
		pText++;
	}
	int nLength = 0, nBreak = -1;
	while (pText[nLength] != '\0' && nLength < nChars)
	{
		if (pText[nLength] == ' ')
		{
			nBreak = nLength;
		}
		nLength++;
	}
	if (pText[nLength] != '\0' && pText[nLength] != ' ' && nBreak > 0)
	{
		nLength = nBreak;
	}
	for (int i = 0; i < nLength; i++)
	{
		pLine[i] = pText[i];
	}
	pLine[nLength] = '\0';

	return pText + nLength;
}
