// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// catalog.cpp: the launcher's CATALOG and ABOUT sections on the Pi. The
// catalog at settings.txt's `catalog` address is checked once a boot when the network is up, in a task of its own
// (rmcatalog, rmhttps), its serial kept in `catalog_serial` so an older one is refused; installs and UPDATE ALL run in
// the same task, the CPU at its full clock meanwhile (the launcher idles at its low one), the progress drawn over the
// page. The page shows a snapshot taken when a job ends, so it never reads the catalog while the task changes it.
#include "kernel.h"

#include <circle/logger.h>
#include <circle/sched/task.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "catalogkeys.h"
#include "version.h"
#include "rmkeys.h"
#include "rmsettings.h"
#include "ui.h"

static const char From[] = "catalog";

// The catalog read when settings.txt names none (the RetroMetalProject organisation's, on GitHub Pages and
// at the repository's raw address);
// settings.txt's `catalog` (the link's `catalog url`) still points elsewhere: a private catalog, a test one
static const char DefaultCatalog[] = RM_CATALOG_URL;

#ifndef CATALOG_EMPTY_TEXT
#define CATALOG_EMPTY_TEXT	"No apps in the catalog yet."
#endif

static std::string CatalogVersion (const char *pVersion)	// a version as one word, as a catalog line holds it
{
	std::string Word (pVersion);
	for (char &c : Word)
	{
		if (c == ' ')
		{
			c = '-';
		}
	}
	return Word;
}

static const char *CatalogAddress (void)		// copy it at once: settings.txt's text may move
{
	const char *pURL = CRMSettings::Get ()->GetString ("catalog");
	return pURL != 0 && *pURL != '\0' ? pURL : DefaultCatalog;
}
static const char KeysFolder[] = RM_CATALOG_KEYS_DIR;	// a development card's test key (catalogkeys.h)
static const unsigned AskMs = 5000;			// Enter again within it

// The job: a check, or installs one after the other
class CCatalogTask : public CTask
{
public:
	CCatalogTask (CRMCatalog *pCatalog, const char *pURL, u32 nFloor, const char *pChannel, TCatalogJob *pJob)
	:	CTask (128 * 1024, TRUE),
		m_pCatalog (pCatalog),
		m_URL (pURL),
		m_nFloor (nFloor),
		m_Channel (pChannel),
		m_pJob (pJob)
	{
		Start ();
	}

	void Run (void)
	{
		if (m_pJob->nKind == CatalogCheck)
		{
			m_pJob->bOK = m_pCatalog->Fetch (m_URL.c_str (), m_nFloor);
			m_pJob->Report = m_pCatalog->GetReport ();
		}
		else
		{
			m_pJob->bOK = TRUE;
			for (unsigned i = 0; i < m_pJob->Ids.size (); i++)
			{
				m_pJob->nIndex = i;
				if (!m_pCatalog->Install (m_pJob->Ids[i].c_str (), m_Channel.c_str (), RASPPI))
				{
					m_pJob->bOK = FALSE;
					m_pJob->Report = m_pJob->Ids[i] + ": " + m_pCatalog->GetReport ();
					break;
				}
				m_pJob->Report = m_pCatalog->GetReport ();
			}
		}
		m_pJob->bDone = TRUE;
		m_pJob->bRunning = FALSE;	// the last thing: the scheduler deletes this task once Run returns
	}

private:
	CRMCatalog	*m_pCatalog;
	std::string	m_URL;
	u32		m_nFloor;
	std::string	m_Channel;
	TCatalogJob	*m_pJob;
};

static std::string InstalledVersion (const std::string &rId)
{
	FILE *pFile = fopen (("APPS/" + rId + "/installed.txt").c_str (), "r");
	if (pFile == 0)
	{
		return "";
	}
	std::string Version;
	char Line[160];
	while (fgets (Line, sizeof Line, pFile) != 0)
	{
		if (strncmp (Line, "version ", 8) == 0)
		{
			Version = Line + 8;
			while (!Version.empty () && (Version.back () == '\n' || Version.back () == '\r'))
			{
				Version.pop_back ();
			}
		}
	}
	fclose (pFile);
	return Version;
}

static const char *Channel (void)
{
	return strcmp (CRMSettings::Get ()->GetString ("channel", "stable"), "test") == 0 ? "test" : "stable";
}

void CKernel::CatalogStartUp (void)
{
	m_pHTTPS = new CRMHTTPS (m_Net.GetNet ());
	m_pHTTPS->LoadBuiltinRoots ();
	m_pCatalog = new CRMCatalog (m_pHTTPS);
	unsigned nKeys = 0;
	for (const char *pKey : s_CatalogKeys)
	{
		if (pKey != 0 && m_pCatalog->AddKey (pKey, strlen (pKey)))
		{
			nKeys++;
		}
	}
	const unsigned nCard = m_Files.IsMounted () ? m_pCatalog->AddKeysIn (KeysFolder) : 0;
	m_CatalogURL = CatalogAddress ();
	m_Logger.Write (From, LogNotice, "catalog %s, %u keys built in, %u on the card",
			m_CatalogURL.GetLength () > 0 ? (const char *) m_CatalogURL : "(none set)", nKeys, nCard);
	if (m_pLink != 0)
	{
		m_pLink->Register ("catalog", CmdCatalog, this, "catalog [check|state|install <id>|update|delete <id>|url <address>|url -]: RetroMetal's catalog (url -: the built-in one)");
	}
}

void CKernel::CatalogStart (int nKind, const std::vector<std::string> &rIds)
{
	if (m_pCatalog == 0 || m_Job.bRunning || m_Job.bDone || m_CatalogURL.GetLength () == 0)
	{
		return;
	}
	m_Job.nKind = nKind;
	m_Job.Ids = rIds;
	m_Job.nIndex = 0;
	m_Job.bOK = FALSE;
	m_Job.Report.clear ();
	m_Job.bRunning = TRUE;
	m_nCatAsk = 0;
	m_CatFailed = "";
	m_CPU.SetSpeed (CPUSpeedMaximum);	// TLS and the unzipping at the full clock (the launcher idles at its low one)
	u32 nFloor = (u32) strtoul (CRMSettings::Get ()->GetString ("catalog_serial", "0"), 0, 10);
	new CCatalogTask (m_pCatalog, m_CatalogURL, nFloor, Channel (), &m_Job);	// the scheduler deletes it when done
	m_bDirty = TRUE;
}

void CKernel::CatalogPoll (void)
{
	if (m_pCatalog == 0)
	{
		return;
	}
	if (   !m_bCatalogTried && m_CatalogURL.GetLength () > 0 && m_Net.IsRunning ()
	    && !m_Job.bRunning && !m_Job.bDone)
	{
		m_bCatalogTried = TRUE;		// once a boot; R checks again
		CatalogStart (CatalogCheck, std::vector<std::string> ());
	}
	if (m_Job.bDone)
	{
		CatalogFinish ();
	}
	if (m_Job.bRunning)
	{
		if (m_nFrame % 60 == 0)
		{
			m_CPU.Update ();	// the temperature's throttle at the full clock
		}
		if (m_nPage == PageCatalog && m_nFrame % 6 == 0)
		{
			m_bDirty = TRUE;	// the progress
		}
	}
	if (m_nCatAsk != 0 && CTimer::GetClockTicks64 () >= m_nCatAsk)
	{
		m_nCatAsk = 0;			// not confirmed in time
		m_bDirty = TRUE;
	}
}

void CKernel::CatalogFinish (void)
{
	m_Job.bDone = FALSE;
	m_CPU.SetSpeed (CPUSpeedLow);
	m_Logger.Write (From, m_Job.bOK ? LogNotice : LogWarning, "%s %s: %s",
			m_Job.nKind == CatalogCheck ? "check" : "install", m_Job.bOK ? "ok" : "failed", m_Job.Report.c_str ());
	if (m_Job.nKind == CatalogCheck)
	{
		m_bCatalogUntrusted = !m_Job.bOK && m_Job.Report.find ("signature_") != std::string::npos;
		m_bCatalogRead = FALSE;			// a failed check read nothing (rmcatalog dropped the last one)
		if (m_Job.bOK)
		{
			m_bCatalogRead = TRUE;
			const u32 nFloor = (u32) strtoul (CRMSettings::Get ()->GetString ("catalog_serial", "0"), 0, 10);
			if (m_pCatalog->GetSerial () > nFloor)
			{
				char Serial[16];
				snprintf (Serial, sizeof Serial, "%u", m_pCatalog->GetSerial ());
				CRMSettings::Get ()->SetString ("catalog_serial", Serial);	// an older catalog refused from now on
				CRMSettings::Get ()->Save ();
			}
		}
		else if (!m_bCatalogUntrusted)
		{
			// in words; the link's `catalog state` and the log keep rmcatalog's report
			const std::string &R = m_Job.Report;
			if (R.find ("_below_") != std::string::npos)
				m_CatFailed = "This catalog is older than the last one read: ignored.";
			else if (R.find ("_download") != std::string::npos)
				m_CatFailed = "The catalog could not be downloaded: R to try again.";
			else
				m_CatFailed = "The catalog could not be read: R to try again.";
		}
	}
	else
	{
		Scan ();				// the new folders into APPS
		if (m_Job.bOK && m_Job.Ids.size () == 1 && m_Job.Ids[0] == "launcher")
		{
			SetMessage ("Launcher updated: restarting");
			m_bCatalogRestart = TRUE;	// the main loop restarts into the new slot
		}
		else if (m_Job.bOK)
		{
			if (m_Job.Ids.size () == 1)
			{
				std::string Name = m_Job.Ids[0];
				for (const TCatalogRow &rRow : m_CatRows)
				{
					if (rRow.Id == m_Job.Ids[0]) Name = rRow.Name;
				}
				CString Done;
				Done.Format ("%s installed", Name.c_str ());
				SetMessage (Done);
			}
			else
			{
				CString Done;
				Done.Format ("%u apps updated", (unsigned) m_Job.Ids.size ());
				SetMessage (Done);
			}
		}
		else
		{
			m_CatFailed.Format ("Not installed: %.140s", m_Job.Report.c_str ());
		}
	}
	CatalogSnapshot ();
	m_bDirty = TRUE;
}

void CKernel::CatalogSnapshot (void)
{
	m_CatRows.clear ();
	if (m_bCatalogRead)
	{
		const std::string Model = "pi" + std::to_string (RASPPI);
		const std::string Wanted = Channel ();
		for (const CRMCatalog::TEntry &rEntry : m_pCatalog->GetEntries ())
		{
			TCatalogRow Row;
			Row.Id = rEntry.Id;
			Row.Name = rEntry.Name.empty () ? rEntry.Id : rEntry.Name;
			Row.Kind = rEntry.Kind;
			Row.Text = rEntry.Text;
			Row.Licence = rEntry.Licence;
			// the launcher's installed version is the one running, as the catalog writes it: its spaces as
			// hyphens ("0.9.0 beta": 0.9.0-beta)
			Row.Installed = rEntry.Id == "launcher" ? CatalogVersion (LAUNCHER_VERSION) : InstalledVersion (rEntry.Id);
			Row.nBytes = 0;
			const CRMCatalog::TRelease *pRelease = 0;
			for (const CRMCatalog::TRelease &rRelease : rEntry.Releases)
			{
				if (rRelease.Channel == Wanted || (pRelease == 0 && rRelease.Channel == "stable"))
				{
					pRelease = &rRelease;
				}
			}
			for (unsigned i = 0; pRelease != 0 && i < pRelease->Zips.size (); i++)
			{
				const std::string List = "," + pRelease->Zips[i].Models + ",";
				if (List.find ("," + Model + ",") != std::string::npos)
				{
					Row.Offered = pRelease->Version;
					Row.nBytes = (unsigned) pRelease->Zips[i].nSize;
				}
			}
			m_CatRows.push_back (Row);
		}
	}
	m_CatApps.clear ();
	unsigned nUpdates = 0, nNew = 0;
	for (const TCatalogRow &rRow : m_CatRows)
	{
		TLauncherCatalogApp App;
		App.pId = rRow.Id.c_str ();
		App.pName = rRow.Name.c_str ();
		App.pKind = rRow.Kind.c_str ();
		App.pText = rRow.Text.c_str ();
		App.pLicence = rRow.Licence.c_str ();
		App.pInstalled = rRow.Installed.empty () ? 0 : rRow.Installed.c_str ();
		App.pOffered = rRow.Offered.empty () ? 0 : rRow.Offered.c_str ();
		App.nBytes = rRow.nBytes;
		if (LauncherOffer (App) == LauncherOfferNew) nNew++;
		if (LauncherOffer (App) == LauncherOfferUpdate) nUpdates++;	// not an OLDER one
		m_CatApps.push_back (App);
	}
	if (m_Cat.nSelected >= (int) m_CatApps.size ())
	{
		m_Cat.nSelected = m_CatApps.empty () ? 0 : (int) m_CatApps.size () - 1;
	}
	if (m_bCatPickNew && !m_CatApps.empty ())	// CATALOG opened at boot (no apps): the first app to install
	{						//, once, when the rows first come
		m_bCatPickNew = FALSE;
		for (unsigned i = 0; i < m_CatApps.size (); i++)
		{
			if (LauncherOffer (m_CatApps[i]) == LauncherOfferNew)
			{
				m_Cat.nSelected = (int) i;
				break;
			}
		}
	}
	if (nUpdates + nNew == 0)
	{
		m_CatWhere = "RETROMETAL   up to date";
		m_CatNews = "";
	}
	else
	{
		m_CatWhere.Format ("RETROMETAL   %u UPDATE%s   %u NEW", nUpdates, nUpdates == 1 ? "" : "S", nNew);
		m_CatNews.Format ("%u UPDATE%s AND %u NEW APP%s IN CATALOG", nUpdates, nUpdates == 1 ? "" : "S", nNew,
				  nNew == 1 ? "" : "S");
	}
}

void CKernel::KeyCatalog (unsigned nKey)
{
	if (m_Job.bRunning)
	{
		return;				// nothing while a job runs
	}
	if (m_bCatalogUntrusted)
	{
		if (nKey == RMKeyEnter || nKey == RMKeyEscape)
		{
			m_bCatalogUntrusted = FALSE;	// back to the page (empty: the catalog was not read)
			m_bDirty = TRUE;
		}
		return;
	}
	const int nRows = (int) m_CatApps.size ();
	int nSelected = m_Cat.nSelected;
	switch (nKey)
	{
	case RMKeyUp:		nSelected--;		break;
	case RMKeyDown:		nSelected++;		break;
	case RMKeyLeft:
	case RMKeyPageUp:	nSelected -= 10;	break;
	case RMKeyRight:
	case RMKeyPageDown:	nSelected += 10;	break;
	case RMKeyHome:		nSelected = 0;		break;
	case RMKeyEnd:		nSelected = nRows - 1;	break;
	case RMKeyEscape:		m_nCatAsk = 0;		m_bDirty = TRUE;	return;

	case 'r':					// check again (a pad's Y)
		m_bCatalogTried = TRUE;
		CatalogStart (CatalogCheck, std::vector<std::string> ());
		return;

	case 'u':					// UPDATE ALL (a pad's X: 'o')
	case 'o':
	{
		std::vector<std::string> Ids;
		unsigned nBytes = 0;
		for (const TLauncherCatalogApp &rApp : m_CatApps)
		{
			if (   LauncherOffer (rApp) == LauncherOfferUpdate		// not an OLDER one
			    && strcmp (rApp.pId, "launcher") != 0 && strcmp (rApp.pId, "base") != 0)	// these two ask alone
			{
				Ids.push_back (rApp.pId);
				nBytes += rApp.nBytes;
			}
		}
		if (Ids.empty ())
		{
			SetMessage ("Nothing to update");
			return;
		}
		if (m_nCatAsk != 0 && m_nCatAskRow == -2)
		{
			CatalogStart (CatalogInstall, Ids);
			return;
		}
		m_bCatAskDelete = FALSE;
		char Size[32];
		UiFormatSize (Size, nBytes);
		m_CatAsk.Format ("U again: update %u app%s, %s", (unsigned) Ids.size (), Ids.size () == 1 ? "" : "s", Size);
		m_nCatAsk = CTimer::GetClockTicks64 () + AskMs * 1000ULL;
		m_nCatAskRow = -2;
		m_bDirty = TRUE;
		return;
	}

	case RMKeyEnter:
	{
		if (nSelected < 0 || nSelected >= nRows)
		{
			return;
		}
		const TLauncherCatalogApp &A = m_CatApps[nSelected];
		const TLauncherOffer Offer = LauncherOffer (A);
		const boolean bUpdate = Offer == LauncherOfferUpdate || Offer == LauncherOfferOlder;
		if (Offer == LauncherOfferNone || Offer == LauncherOfferCurrent)
		{
			return;				// nothing for this board, or up to date
		}
		if (m_nCatAsk != 0 && m_nCatAskRow == nSelected && !m_bCatAskDelete)
		{
			CatalogStart (CatalogInstall, std::vector<std::string> (1, A.pId));
			return;
		}
		m_bCatAskDelete = FALSE;
		char Size[32], Shown[48];
		UiFormatSize (Size, A.nBytes);
		m_CatAsk.Format ("ENTER again: %s %s%s%s%s",
				 Offer == LauncherOfferOlder ? "go back to" : bUpdate ? "update to" : "install",
				 bUpdate ? LauncherShownVersion (A.pOffered, Shown, sizeof Shown) : Size,
				 bUpdate ? "" : " (", bUpdate ? "" : (A.pLicence[0] != 0 ? A.pLicence : "licence in its source"),
				 bUpdate ? "" : ")");
		m_nCatAsk = CTimer::GetClockTicks64 () + AskMs * 1000ULL;
		m_nCatAskRow = nSelected;
		m_bDirty = TRUE;
		return;
	}

	case 'd':					// delete an installed app (a pad's Select alone: 'v')
	case 'v':
	{
		if (nSelected < 0 || nSelected >= nRows)
		{
			return;
		}
		const TLauncherCatalogApp &A = m_CatApps[nSelected];
		if (A.pInstalled == 0 || strcmp (A.pId, "launcher") == 0 || strcmp (A.pId, "base") == 0)
		{
			return;				// not installed; the launcher (its slots, not APPS/)
		}
		const std::string Id (A.pId), Name (A.pName);	// the rows are made again by the delete
		if (m_nCatAsk != 0 && m_nCatAskRow == nSelected && m_bCatAskDelete)
		{
			m_nCatAsk = 0;
			CString Done;
			Done.Format (CatalogDelete (Id.c_str ()) ? "%s deleted" : "%s could not be deleted", Name.c_str ());
			SetMessage (Done);
			return;
		}
		m_CatAsk.Format ("D again: delete %s", Name.c_str ());
		m_nCatAsk = CTimer::GetClockTicks64 () + AskMs * 1000ULL;
		m_nCatAskRow = nSelected;
		m_bCatAskDelete = TRUE;
		m_bDirty = TRUE;
		return;
	}

	default:
		return;
	}
	if (nRows == 0)
	{
		return;
	}
	if (nSelected >= nRows) nSelected = nRows - 1;
	if (nSelected < 0) nSelected = 0;
	if (nSelected != m_Cat.nSelected)
	{
		m_Cat.nSelected = nSelected;
		m_nCatAsk = 0;			// the question was for the row left
		m_bDirty = TRUE;
	}
}

boolean CKernel::CatalogDelete (const char *pId)
{
	const std::string Id (pId);
	if (m_Job.bRunning || Id == "launcher" || Id == "base")
	{
		return FALSE;
	}
	const boolean bOK = CRMCatalog::Delete (Id.c_str ());
	m_Logger.Write (From, bOK ? LogNotice : LogWarning, "delete %s: %s", Id.c_str (), bOK ? "ok" : "failed");
	if (bOK)
	{
		RemoveRecent (Id.c_str ());
		// after a rescue app.txt still boots the app (os_prefix): the launcher again, so no boot looks for it
		char Buffer[256];
		UINT nRead = 0;
		FIL File;
		if (f_open (&File, "SD:/app.txt", FA_READ) == FR_OK)
		{
			f_read (&File, Buffer, sizeof Buffer - 1, &nRead);
			f_close (&File);
		}
		Buffer[nRead] = '\0';
		const std::string Prefix = "os_prefix=" RMAPPS_FOLDER "/" + Id + "/";
		CString Error;
		if (strstr (Buffer, Prefix.c_str ()) != 0 && !m_Apps.SetNext (0, &Error))
		{
			m_Logger.Write (From, LogWarning, "app.txt: %s", (const char *) Error);
		}
	}
	Scan ();					// APPS without it
	CatalogSnapshot ();				// its row NEW again
	m_bDirty = TRUE;
	return bOK;
}

void CKernel::DrawCatalog (const TRMSurface &S, const TRMFont &F)
{
	const TRMLook K = UiLook (S, F);
	if (m_Job.bRunning && m_Job.nKind == CatalogInstall && m_pHTTPS != 0)
	{
		// an install's progress, over the page
		const unsigned nIndex = m_Job.nIndex < m_Job.Ids.size () ? m_Job.nIndex : 0;
		const std::string &rId = m_Job.Ids.empty () ? std::string () : m_Job.Ids[nIndex];
		std::string Name = rId, Version;
		for (const TCatalogRow &rRow : m_CatRows)
		{
			if (rRow.Id == rId)
			{
				Name = rRow.Name;
				Version = rRow.Offered;
			}
		}
		const u64 nBytes = m_pHTTPS->GetBytes ();
		const s64 nExpected = m_pHTTPS->GetExpected ();
		const char *pStep = m_pHTTPS->GetStep ();
		char Line[96], Step[96];
		char Shown[48];
		snprintf (Line, sizeof Line, "%s %s", Name.c_str (), LauncherShownVersion (Version.c_str (), Shown, sizeof Shown));
		int nPercent = 0;
		if (strcmp (pStep, "body") == 0 && nExpected > 0)
		{
			char Got[32], All[32];
			UiFormatSize (Got, (unsigned) nBytes);
			UiFormatSize (All, (unsigned) nExpected);
			snprintf (Step, sizeof Step, "DOWNLOADING  %s of %s", Got, All);
			nPercent = (int) (nBytes * 90 / (u64) nExpected);	// the last tenth: unpacking and checking
		}
		else if (strcmp (pStep, "done") == 0)
		{
			snprintf (Step, sizeof Step, "UNPACKING AND CHECKING");
			nPercent = 95;
		}
		else
		{
			snprintf (Step, sizeof Step, "CONNECTING");
		}
		char Heading[48], Detail[64];
		if (m_Job.Ids.size () > 1)
		{
			snprintf (Heading, sizeof Heading, "UPDATING %u OF %u", nIndex + 1, (unsigned) m_Job.Ids.size ());
		}
		else
		{
			snprintf (Heading, sizeof Heading, "INSTALLING");
		}
		snprintf (Detail, sizeof Detail, "then unpacking, then checking each file");
		RMLookProgress (K, Heading, Line, nPercent, Step, Detail, "the catalog's files, checked", m_Build, m_Video);
		return;
	}
	if (m_bCatalogUntrusted)
	{
		RMLookNotice (K, "CATALOG NOT TRUSTED", "Its signature does not match RetroMetal's key.", "Nothing was installed.",
			      "The catalog was changed after it was signed, or it is not RetroMetal's. Try again later.",
			      "ENTER to go back", m_Build, m_Video);
		return;
	}

	m_Cat.pApps = m_CatApps.data ();
	m_Cat.nApps = (int) m_CatApps.size ();
	m_Cat.pClock = m_Clock[0] != '\0' ? m_Clock : 0;
	m_Cat.pBoard = m_Board;
	m_Cat.pVideo = m_Video;
	m_Cat.pAsk = m_nCatAsk != 0 ? (const char *) m_CatAsk : 0;
	m_Cat.pMessage = m_Model.pMessage;
	m_Cat.pEmpty = 0;
	m_Cat.pWhere = m_CatWhere;
	if (m_CatalogURL.GetLength () == 0)
	{
		m_Cat.pWhere = "RETROMETAL";
		m_Cat.pEmpty = "No catalog address yet (settings.txt: catalog).";
	}
	else if (m_Job.bRunning)
	{
		m_Cat.pWhere = "RETROMETAL   checking...";
		if (!m_bCatalogRead) m_Cat.pEmpty = "Checking the catalog...";
	}
	else if (m_CatFailed.GetLength () > 0 && !m_bCatalogRead)
	{
		m_Cat.pWhere = "RETROMETAL";
		m_Cat.pEmpty = m_CatFailed;
	}
	else if (!m_Net.IsRunning () && !m_bCatalogRead)
	{
		m_Cat.pWhere = "RETROMETAL";
		m_Cat.pEmpty = "No network: plug in a cable, or JOIN a Wi-Fi network in NETWORK.";
	}
	else if (!m_bCatalogRead)
	{
		m_Cat.pWhere = "RETROMETAL";
		m_Cat.pEmpty = "Not checked yet: R to check.";
	}
	else if (m_CatApps.empty ())
	{
		m_Cat.pWhere = "RETROMETAL";
		m_Cat.pEmpty = CATALOG_EMPTY_TEXT;		// a catalog with no entries (the first one published)
	}
	if (m_CatFailed.GetLength () > 0 && m_bCatalogRead && m_Model.pMessage == 0)
	{
		m_Cat.pMessage = m_CatFailed;		// an install that failed, over the keys
	}
	LauncherDrawCatalog (S, F, m_Cat);
}

void CKernel::DrawAbout (const TRMSurface &S, const TRMFont &F)
{
	m_About.pVersion = LAUNCHER_VERSION;
	m_About.pBuild = RM_BUILD;
	const char cSlot = CRMCatalog::LauncherSlot ();
	m_AboutSlot.Format (cSlot != 0 ? "slot %c" : "the card's own", cSlot);
	m_About.pSlot = m_AboutSlot;
	// the address the catalog was taken from (the built-in ones are two), or the first one before it is read
	std::string Shown (m_pCatalog != 0 && *m_pCatalog->GetURL () != '\0' ? m_pCatalog->GetURL () : (const char *) m_CatalogURL);
	m_AboutCatalog = Shown.substr (0, Shown.find (' ')).c_str ();
	m_About.pCatalog = m_AboutCatalog.GetLength () > 0 ? (const char *) m_AboutCatalog : 0;
	m_About.pClock = m_Clock[0] != '\0' ? m_Clock : 0;
	m_About.pBoard = m_Board;
	m_About.pVideo = m_Video;
	m_About.pMessage = m_Model.pMessage;
	LauncherDrawAbout (S, F, m_About);
}

boolean CKernel::CmdCatalog (int argc, char **argv, CString *pReply, void *pParam)
{
	CKernel *pThis = static_cast<CKernel *> (pParam);
	const char *pWhat = argc >= 2 ? argv[1] : "state";
	if (strcmp (pWhat, "check") == 0)
	{
		pThis->m_bCatalogTried = TRUE;
		pThis->CatalogStart (CatalogCheck, std::vector<std::string> ());
	}
	else if (strcmp (pWhat, "install") == 0 && argc >= 3)
	{
		pThis->CatalogStart (CatalogInstall, std::vector<std::string> (1, argv[2]));
	}
	else if (strcmp (pWhat, "delete") == 0 && argc >= 3)
	{
		if (!pThis->CatalogDelete (argv[2]))
		{
			pReply->Format ("not deleted: %s", argv[2]);
			return FALSE;
		}
	}
	else if (strcmp (pWhat, "url") == 0 && argc >= 3)
	{
		// the catalog's address into settings.txt (a private catalog, a test one), checked at once; the main loop saves
		CRMSettings::Get ()->SetString ("catalog", strcmp (argv[2], "-") == 0 ? "" : argv[2]);
		CRMSettings::Get ()->SetString ("catalog_serial", "");	// another catalog: its own serials
		pThis->m_bSaveSettings = TRUE;
		pThis->m_CatalogURL = CatalogAddress ();		// "-": back to the built-in one
		pThis->m_bCatalogTried = FALSE;
		pThis->m_bCatalogRead = FALSE;
		pThis->m_CatFailed = "";
		pThis->CatalogSnapshot ();
	}
	else if (strcmp (pWhat, "update") == 0)
	{
		std::vector<std::string> Ids;
		for (const TLauncherCatalogApp &rApp : pThis->m_CatApps)
		{
			if (   LauncherOffer (rApp) == LauncherOfferUpdate		// not an OLDER one
			    && strcmp (rApp.pId, "launcher") != 0 && strcmp (rApp.pId, "base") != 0)
			{
				Ids.push_back (rApp.pId);
			}
		}
		pThis->CatalogStart (CatalogInstall, Ids);
	}
	else if (strcmp (pWhat, "state") != 0)
	{
		*pReply = "usage: catalog [check|state|install <id>|update|delete <id>|url <address>|url -]";
		return FALSE;
	}
	pReply->Format ("url=%s running=%d read=%d untrusted=%d rows=%u serial_floor=%s where=\"%s\" last=\"%.300s\"",
			pThis->m_CatalogURL.GetLength () > 0 ? (const char *) pThis->m_CatalogURL : "-",
			pThis->m_Job.bRunning ? 1 : 0, pThis->m_bCatalogRead ? 1 : 0, pThis->m_bCatalogUntrusted ? 1 : 0,
			(unsigned) pThis->m_CatApps.size (), CRMSettings::Get ()->GetString ("catalog_serial", "0"),
			(const char *) pThis->m_CatWhere, pThis->m_Job.Report.c_str ());
	return TRUE;
}
