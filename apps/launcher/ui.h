// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// What the launcher's pages share: colours, the layout at a font, the title band
// with the pages' names, the footer's keys, small text helpers. Internal to apps/launcher; portable.
#ifndef RM_LAUNCHER_UI_H
#define RM_LAUNCHER_UI_H

#include "rmui.h"

// The look, every app's (MetalNext's look for every app; the launcher in it
// since step 5): rmlook's colours under the launcher's names
#include "rmlook.h"
static const uint32_t UiBlack		= RMLookBack;
static const uint32_t UiBand		= RMLookHead;
static const uint32_t UiBandText	= RMLookHeadText;
static const uint32_t UiTab		= RMLookCyan;
static const uint32_t UiAmber		= RMLookCyan;		// the selection
static const uint32_t UiWhite		= RMLookText;
static const uint32_t UiGrey		= RMLookDim;
static const uint32_t UiDim		= RMUI_RGB (0x50, 0x56, 0x60);
static const uint32_t UiYellow		= RMLookFolder;		// headings, marks
static const uint32_t UiGreen		= RMLookState;
static const uint32_t UiRed		= RMUI_RGB (0xE8, 0x50, 0x50);
static const uint32_t UiCyan		= RMLookCyan;
static const uint32_t UiDivider		= RMLookEdge;
static const uint32_t UiPanel		= RMLookPanel;
// The look for a page's surface and font: HDMI's frame, or composite's safe area as the launcher draws it
TRMLook UiLook (const TRMSurface &rSurface, const TRMFont &rFont);
static const char UiName[] = "LAUNCHER";	// the header's (once RETROMETAL)
const rmlook_deco_t *UiDeco (void);		// the launcher's decoration, the RMP icon
const rmlook_icon_t &UiLogo (const TRMLook &L);	// the RMP logo for ABOUT at this output's size
void UiSetPAL (bool bPAL);			// a 50 Hz TV frame: its pixels are wider than NTSC's (the logos' widths)
// The players' colours, as the CVBS bridge's light bars: blue, red, green, pink
static const uint32_t UiPlayer[4] =
{
	RMUI_RGB (0x3C, 0x78, 0xFF), RMUI_RGB (0xE8, 0x40, 0x40), RMUI_RGB (0x40, 0xC8, 0x50),
	RMUI_RGB (0xF0, 0x70, 0xC8)
};

struct TUiLayout
{
	int nPadX, nPadY;	// around text in the bands
	int nBand;		// height of the title and footer bands
	int nRow;		// height of a list row
	int nRowPad;
	int nTop;		// first pixel row under the title band
	int nBottom;		// first pixel row of the footer band
};

TUiLayout UiLayout (const TRMSurface &rSurface, const TRMFont &rFont);

// Composite: the pages are drawn into the safe area, a window of the frame; then each row's
// edge colours are carried into the margins, so the bands and the selection bar run to the picture's
// edges while the text stays where a TV shows it (the CVBS launcher's panels, its)
inline TRMSurface UiSafeArea (const TRMSurface &rFull, int nMarginX, int nMarginY)
{
	return RMSafeArea (rFull, nMarginX, nMarginY);
}
inline void UiExtendMargins (const TRMSurface &rFull, int nMarginX, int nMarginY)
{
	RMExtendMargins (rFull, nMarginX, nMarginY);
}

struct TUiBand
{
	int		nPage;		// 0 APPS, 1 CATALOG, 2 FILES, 3 INPUT, 4 NETWORK, 5 SETTINGS, 6 ABOUT
	const char	*pOrder;	// APPS' order ("BY KIND"), or 0
	const char	*pClock;	// "22:58", or 0
	const char	*pBoard;	// "Pi 3 Model B+"
	const char	*pVideo;	// "HDMI 720p60", "composite NTSC 4.43 240p"
};

// The look's header: LAUNCHER, the pages' names (the current one underlined), the decoration; the clock and APPS'
// order left of it (the board no longer shown, the video in the footer)
void UiDrawBand (const TRMSurface &S, const TRMFont &F, const TRMFont &Strong, const TUiLayout &L,
		 const TUiBand &B);

// The footer: pairs of key and what it does ({"Enter", "start"}...), each key in capitals, or pMessage instead; the
// video at the right (the band's; pRight is no longer shown)
void UiDrawFooter (const TRMSurface &S, const TRMFont &F, const TUiLayout &L, const char *const (*pKeys)[2],
		   int nKeys, const char *pMessage, const char *pRight);

// A narrow frame (composite): under 80 columns of the font
inline bool UiNarrow (const TRMSurface &S, const TRMFont &F)	{ return S.nWidth < 80 * F.nWidth; }

int UiEqual (const char *a, const char *b);
void UiFormatSize (char *pOut, unsigned nBytes);		// "612 KB", "1.4 MB"
void UiUpper (char *pOut, const char *pIn, int nMax);
const char *UiWrapLine (const char *pText, int nChars, char *pLine);	// returns where the rest starts

#endif
