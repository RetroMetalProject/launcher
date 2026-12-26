// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// The launcher's APPS page. Colours after the ESP32 version's launcher:
// deep blue title and footer bands, the current page black on yellow, the selection black on amber,
// titles white, details grey, keys, headings and the last app's star yellow, states in colour. Panels
// run to the screen's edges.
#include "page.h"
#include "ui.h"

struct TAppsLayout
{
	TUiLayout	L;
	int		nListTop, nListRows;
	int		nInfoTop;	// the divider above the selected app's lines
};

static TAppsLayout AppsLayout (const TRMSurface &rSurface, const TRMFont &rFont)
{
	TAppsLayout A;
	A.L = UiLayout (rSurface, rFont);
	const int nInfo = 1 + A.L.nPadY + 3 * rFont.nHeight + A.L.nPadY;	// divider, three lines
	A.nInfoTop = A.L.nBottom - nInfo;
	A.nListTop = A.L.nTop + A.L.nRowPad;
	A.nListRows = (A.nInfoTop - A.nListTop) / A.L.nRow;

	return A;
}

int LauncherListRows (const TRMSurface &rSurface, const TRMFont &rFont)
{
	return AppsLayout (rSurface, rFont).nListRows;
}

static int RowCount (const TLauncherModel &M)
{
	return M.pRows != 0 ? M.nRows : M.nApps;
}

// The app on row r, or -1 for a heading (whose text goes to *ppHeading)
static int RowApp (const TLauncherModel &M, int r, const char **ppHeading)
{
	*ppHeading = 0;
	if (M.pRows == 0)
	{
		return r;
	}
	*ppHeading = M.pRows[r].pHeading;

	return M.pRows[r].nApp;
}

static void DrawList (const TRMSurface &S, const TRMFont &F, const TAppsLayout &A, const TLauncherModel &M,
		      const TRMFont &Strong)
{
	const TUiLayout &L = A.L;
	RMFill (S, 0, L.nTop, S.nWidth, A.nInfoTop - L.nTop, UiBlack);

	const int xStar = L.nPadX;
	const int xTitle = xStar + 2 * F.nWidth;
	const int xState = S.nWidth - 2 * F.nWidth;		// right edges of the columns; the last
								// character column holds the scroll marks
	// a narrow frame (composite, under 80 columns) leaves the size out: the panel below shows it
	const bool bNarrow = S.nWidth < 80 * F.nWidth;
	const int xSize = bNarrow ? xState : xState - 11 * F.nWidth;
	const int xKind = bNarrow ? xState - 11 * F.nWidth : xSize - 10 * F.nWidth;
	const int nRows = RowCount (M);
	if (nRows == 0)					// a new card (the starter card): where the apps come from
	{
		RMText (S, xTitle, A.nListTop, "No apps on this card yet: CATALOG installs them.", F, UiGrey, UiBlack);
	}

	for (int r = 0; r < A.nListRows; r++)
	{
		const int i = M.nTop + r;
		if (i >= nRows)
		{
			break;
		}
		const int y = A.nListTop + r * L.nRow;
		const int ty = y + L.nRowPad;
		const char *pHeading;
		const int nApp = RowApp (M, i, &pHeading);
		if (nApp < 0)
		{
			// a heading: yellow, a rule after it to the right edge
			const int w = RMText (S, xStar, ty, pHeading, Strong, UiYellow, UiBlack);
			RMFill (S, xStar + w + F.nWidth, y + L.nRow / 2, xState - xStar - w - F.nWidth, 1, UiDivider);
			continue;
		}

		const TLauncherApp &App = M.pApps[nApp];
		const int bSelected = i == M.nSelected;
		const int bRuns = App.nKernelBytes != 0;
		const uint32_t Bg = bSelected ? UiAmber : UiBlack;
		const uint32_t TitleColour = bSelected ? UiBlack : (bRuns ? UiWhite : UiDim);
		const uint32_t DetailColour = bSelected ? UiBlack : (bRuns ? UiGrey : UiDim);

		RMFill (S, 0, y, S.nWidth, L.nRow, Bg);

		if (UiEqual (App.pFolder, M.pLast))
		{
			RMText (S, xStar, ty, "*", F, bSelected ? UiBlack : UiYellow, Bg);
		}
		RMText (S, xTitle, ty, App.pTitle, Strong, TitleColour, Bg, xKind - (bNarrow ? 8 : 12) * F.nWidth - xTitle);

		char Kind[16];
		UiUpper (Kind, App.pKind, sizeof Kind);
		RMTextRight (S, xKind, ty, Kind, F, DetailColour, Bg);

		if (bRuns)
		{
			if (!bNarrow)
			{
				char Size[16];
				UiFormatSize (Size, App.nKernelBytes);
				RMTextRight (S, xSize, ty, Size, F, DetailColour, Bg);
			}
			RMTextRight (S, xState, ty, "READY", F, bSelected ? UiBlack : UiGreen, Bg);
		}
		else
		{
			RMTextRight (S, xState, ty, "NO KERNEL", F, DetailColour, Bg);
		}
	}

	// more above or below: a small mark at the right of the first or last row
	if (M.nTop > 0)
	{
		RMText (S, S.nWidth - F.nWidth, A.nListTop + L.nRowPad, "^", F, UiYellow,
			M.nSelected == M.nTop ? UiAmber : UiBlack);
	}
	if (M.nTop + A.nListRows < nRows)
	{
		const int r = A.nListRows - 1;
		RMText (S, S.nWidth - F.nWidth, A.nListTop + r * L.nRow + L.nRowPad, "v", F, UiYellow,
			M.nSelected == M.nTop + r ? UiAmber : UiBlack);
	}
}

static void DrawInfo (const TRMSurface &S, const TRMFont &F, const TAppsLayout &A, const TLauncherModel &M)
{
	const TUiLayout &L = A.L;
	RMFill (S, 0, A.nInfoTop, S.nWidth, 1, UiDivider);
	RMFill (S, 0, A.nInfoTop + 1, S.nWidth, L.nBottom - A.nInfoTop - 1, UiBlack);
	const char *pHeading;
	if (M.nSelected < 0 || M.nSelected >= RowCount (M))
	{
		return;
	}
	const int nApp = RowApp (M, M.nSelected, &pHeading);
	if (nApp < 0)
	{
		return;
	}

	const TLauncherApp &App = M.pApps[nApp];
	const int nChars = (S.nWidth - 2 * L.nPadX) / F.nWidth;
	int y = A.nInfoTop + 1 + L.nPadY;

	char Line[256];
	const char *pRest = App.pText;
	for (int i = 0; i < 2; i++)
	{
		pRest = UiWrapLine (pRest, nChars < 255 ? nChars : 255, Line);
		RMText (S, L.nPadX, y, Line, F, UiWhite, UiBlack);
		y += F.nHeight;
	}

	// APPS/<folder>/  kernel8.img  612 KB  version 1.0
	int x = L.nPadX;
	x += RMText (S, x, y, "APPS/", F, UiGrey, UiBlack);
	x += RMText (S, x, y, App.pFolder, F, UiGrey, UiBlack);
	x += RMText (S, x, y, "/  ", F, UiGrey, UiBlack);
	if (App.nKernelBytes != 0)
	{
		char Size[16];
		UiFormatSize (Size, App.nKernelBytes);
		x += RMText (S, x, y, M.pKernel, F, UiGrey, UiBlack);
		x += RMText (S, x, y, " ", F, UiGrey, UiBlack);
		x += RMText (S, x, y, Size, F, UiGrey, UiBlack);
	}
	else
	{
		x += RMText (S, x, y, "no ", F, UiGrey, UiBlack);
		x += RMText (S, x, y, M.pKernel, F, UiGrey, UiBlack);
		x += RMText (S, x, y, " for this board", F, UiGrey, UiBlack);
	}
	if (App.pVersion[0] != '\0')
	{
		x += RMText (S, x, y, "  version ", F, UiGrey, UiBlack);
		RMText (S, x, y, App.pVersion, F, UiGrey, UiBlack);
	}
}

void LauncherDrawApps (const TRMSurface &rSurface, const TRMFont &rFont, TLauncherModel &rModel,
		       const TRMFont *pStrong)
{
	const TRMFont &Strong = pStrong != 0 ? *pStrong : rFont;
	const TAppsLayout A = AppsLayout (rSurface, rFont);

	if (rModel.nSelected < rModel.nTop)
	{
		rModel.nTop = rModel.nSelected;
	}
	if (rModel.nSelected >= rModel.nTop + A.nListRows)
	{
		rModel.nTop = rModel.nSelected - A.nListRows + 1;
	}
	// a heading just above the selection comes into view with it
	const char *pHeading;
	if (rModel.nTop > 0 && rModel.nTop == rModel.nSelected && RowApp (rModel, rModel.nTop - 1, &pHeading) < 0)
	{
		rModel.nTop--;
	}
	if (rModel.nTop < 0)
	{
		rModel.nTop = 0;
	}

	const TUiBand B = {0, rModel.pOrder, rModel.pClock, rModel.pBoard, rModel.pVideo};
	UiDrawBand (rSurface, rFont, Strong, A.L, B);
	DrawList (rSurface, rFont, A, rModel, Strong);
	DrawInfo (rSurface, rFont, A, rModel);

	static const char *const Keys[][2] =
	{
		{"Enter", "start"}, {"Ctrl < >", "section"}, {"Left Right", "page"}, {"O", "order"}, {"Up Down", "move"},
		{"Home End", "first, last"},
	};
	static const char *const EmptyKeys[][2] = {{"Ctrl < >", "section"}};	// no apps: only what still does something
	if (RowCount (rModel) == 0)
	{
		UiDrawFooter (rSurface, rFont, A.L, EmptyKeys, 1, rModel.pMessage, rModel.pBuild);
	}
	else
	{
		UiDrawFooter (rSurface, rFont, A.L, Keys, sizeof Keys / sizeof Keys[0], rModel.pMessage, rModel.pBuild);
	}
}
