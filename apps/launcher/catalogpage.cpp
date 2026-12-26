// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// catalogpage: the launcher's CATALOG section. See catalogpage.h. In rmlook's list: the name, the kind, the
// state (UPDATE amber with the new version, OLDER grey with the catalog's, NEW, INSTALLED green), the size to download at the right; the selected app's
// text in the status line with the action, or the question once asked.
#include "catalogpage.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "ui.h"

static void Size (char *pOut, size_t nOut, unsigned nBytes)
{
	char Text[32];
	UiFormatSize (Text, nBytes);
	snprintf (pOut, nOut, "%s", Text);
}

const char *LauncherShownVersion (const char *pVersion, char *pOut, unsigned nOut)
{
	snprintf (pOut, nOut, "%s", pVersion != 0 ? pVersion : "");
	for (char *p = pOut; *p != '\0'; p++)
	{
		if (*p == '-')
		{
			*p = ' ';
		}
	}
	return pOut;
}

// A version's numbers, A.B.C or A.B.C.D, then nothing, " beta" or "-beta"; false for anything else
static bool VersionNumbers (const char *p, unsigned long N[4])
{
	unsigned n = 0;
	N[0] = N[1] = N[2] = N[3] = 0;
	while (n < 4)
	{
		if (*p < '0' || *p > '9')
		{
			return false;
		}
		unsigned long v = 0;
		while (*p >= '0' && *p <= '9')
		{
			v = v * 10 + (unsigned long) (*p++ - '0');
		}
		N[n++] = v;
		if (*p != '.')
		{
			break;
		}
		p++;
	}

	return n >= 3 && (*p == '\0' || *p == '-' || *p == ' ');
}

TLauncherOffer LauncherOffer (const TLauncherCatalogApp &A)
{
	if (A.pOffered == 0)
	{
		return LauncherOfferNone;
	}
	if (A.pInstalled == 0)
	{
		return LauncherOfferNew;
	}
	if (strcmp (A.pInstalled, A.pOffered) == 0)
	{
		return LauncherOfferCurrent;
	}
	unsigned long I[4], O[4];
	if (!VersionNumbers (A.pInstalled, I) || !VersionNumbers (A.pOffered, O))
	{
		return LauncherOfferUpdate;
	}
	for (unsigned i = 0; i < 4; i++)
	{
		if (O[i] != I[i])
		{
			return O[i] > I[i] ? LauncherOfferUpdate : LauncherOfferOlder;
		}
	}

	return LauncherOfferCurrent;			// the same numbers ("0.9.0" and "0.9.0.0")
}

void LauncherDrawCatalog (const TRMSurface &S, const TRMFont &F, TLauncherCatalogModel &M)
{
	const TUiLayout L = UiLayout (S, F);
	const TUiBand B = {LauncherCatalogPage, 0, M.pClock, M.pBoard, M.pVideo};
	RMFill (S, 0, 0, S.nWidth, S.nHeight, UiBlack);
	UiDrawBand (S, F, F, L, B);
	const TRMLook K = UiLook (S, F);

	std::vector<TRMLookRow> Rows (M.nApps);
	std::vector<std::string> Notes (M.nApps), Rights (M.nApps);
	for (int i = 0; i < M.nApps; i++)
	{
		const TLauncherCatalogApp &A = M.pApps[i];
		char Text[48];
		uint32_t nNoteInk = UiWhite;
		const TLauncherOffer Offer = LauncherOffer (A);
		if (Offer == LauncherOfferNone)
		{
			Notes[i] = "NOT FOR THIS PI";
			nNoteInk = UiDim;
		}
		else if (Offer == LauncherOfferNew)
		{
			Notes[i] = "NEW";
			Size (Text, sizeof Text, A.nBytes);
			Rights[i] = Text;
		}
		else if (Offer == LauncherOfferUpdate || Offer == LauncherOfferOlder)
		{
			Notes[i] = std::string (Offer == LauncherOfferUpdate ? "UPDATE " : "OLDER ")
				   + LauncherShownVersion (A.pOffered, Text, sizeof Text);
			nNoteInk = Offer == LauncherOfferUpdate ? UiYellow : UiGrey;
			Size (Text, sizeof Text, A.nBytes);
			Rights[i] = Text;
		}
		else
		{
			Notes[i] = "INSTALLED";
			nNoteInk = UiGreen;
			Rights[i] = LauncherShownVersion (A.pInstalled, Text, sizeof Text);
		}
		Rows[i] = {A.pName, A.pOffered != 0 ? UiWhite : UiDim, A.pKind, Notes[i].c_str (), nNoteInk,
			   Rights[i].c_str (), 0};
	}
	// offline, or not checked yet: the message alone, no rows
	RMLookListBody (K, L.nTop + RMLookC (K, 4, 16), M.pWhere, Rows.data (), M.pEmpty != 0 ? 0 : M.nApps, M.nSelected,
			&M.nTop, M.pEmpty);

	// the status line: the selected app's text, and what Enter does (or the question, once asked)
	std::string Right;
	const char *pLeft = "";
	if (M.pEmpty == 0 && M.nSelected >= 0 && M.nSelected < M.nApps)
	{
		const TLauncherCatalogApp &A = M.pApps[M.nSelected];
		pLeft = A.pText;
		char Text[32];
		Size (Text, sizeof Text, A.nBytes);
		const TLauncherOffer Offer = LauncherOffer (A);
		if (M.pAsk != 0)			Right = M.pAsk;
		else if (Offer == LauncherOfferNone)	Right = "";
		else if (Offer == LauncherOfferNew)	Right = std::string ("ENTER to install, ") + Text;
		else if (Offer == LauncherOfferUpdate)	Right = std::string ("ENTER to update, ") + Text;
		else if (Offer == LauncherOfferOlder)	Right = std::string ("ENTER to go back, ") + Text;
		else					Right = "up to date";
	}
	RMLookStatusLine (K, pLeft, Right.c_str (), M.pAsk != 0 ? RMLookFolder : RMLookDim);

	static const char *const Keys[][2] =
	{
		{"Enter", "install"}, {"U", "update all"}, {"D", "delete"}, {"R", "check again"}, {"Up Down", "move"},
		{"Ctrl < >", "section"},
	};
	static const char *const EmptyKeys[][2] =	// no list (empty, offline, not checked): only what still does something
	{
		{"R", "check again"}, {"Ctrl < >", "section"},
	};
	if (M.pEmpty != 0 || M.nApps == 0)
	{
		UiDrawFooter (S, F, L, EmptyKeys, sizeof EmptyKeys / sizeof EmptyKeys[0], M.pMessage, 0);
	}
	else
	{
		UiDrawFooter (S, F, L, Keys, sizeof Keys / sizeof Keys[0], M.pMessage, 0);
	}
}
