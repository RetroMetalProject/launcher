// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// rmcatalog: RetroMetal's catalog. See rmcatalog.h.
#include "rmcatalog.h"

#include "rmfatfs.h"
#include "rmunzip.h"

#include <circle/logger.h>
#include <circle/timer.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha256.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char From[] = "rmcatalog";
static const char Drive[] = "SD:/";
static const size_t TextMax = 1024 * 1024;		// a catalog, or its signature

static std::string Full (const std::string &rRelative)
{
	return std::string (Drive) + rRelative;
}

static boolean Exists (const std::string &rRelative)
{
	FILINFO Info;
	return f_stat (Full (rRelative).c_str (), &Info) == FR_OK;
}

static boolean IsFolder (const std::string &rRelative)
{
	FILINFO Info;
	return f_stat (Full (rRelative).c_str (), &Info) == FR_OK && (Info.fattrib & AM_DIR);
}

// The names in a folder (no "." or "..")
static std::vector<std::string> List (const std::string &rRelative)
{
	std::vector<std::string> Names;
	FATFS_DIR Dir;
	if (f_opendir (&Dir, Full (rRelative).c_str ()) != FR_OK)
	{
		return Names;
	}
	FILINFO Info;
	while (f_readdir (&Dir, &Info) == FR_OK && Info.fname[0] != '\0')
	{
		if (strcmp (Info.fname, ".") != 0 && strcmp (Info.fname, "..") != 0)
		{
			Names.push_back (Info.fname);
		}
	}
	f_closedir (&Dir);
	return Names;
}

// A file, or a folder with all it holds
static void RemoveTree (const std::string &rRelative)
{
	if (IsFolder (rRelative))
	{
		for (const std::string &rName : List (rRelative))
		{
			RemoveTree (rRelative + "/" + rName);
		}
	}
	f_unlink (Full (rRelative).c_str ());
}

static void MakeFolders (const std::string &rRelative)
{
	for (size_t nSlash = rRelative.find ('/'); nSlash != std::string::npos; nSlash = rRelative.find ('/', nSlash + 1))
	{
		f_mkdir (Full (rRelative.substr (0, nSlash)).c_str ());
	}
	f_mkdir (Full (rRelative).c_str ());
}

// What the old folder holds and the release does not (the user's own files: saves, settings), and the `keep` files,
// moved into the new folder; installed.txt is written again
static void CarryOver (const std::string &rOld, const std::string &rNew, const std::string &rPath,
		       const std::vector<std::string> &rKeep, unsigned *pnMoved)
{
	const std::string Here = rPath.empty () ? rOld : rOld + "/" + rPath;
	for (const std::string &rName : List (Here))
	{
		const std::string Relative = rPath.empty () ? rName : rPath + "/" + rName;
		if (Relative == "installed.txt")
		{
			continue;
		}
		const std::string From = rOld + "/" + Relative;
		const std::string To = rNew + "/" + Relative;
		boolean bKeep = FALSE;
		for (const std::string &rKept : rKeep)
		{
			bKeep = bKeep || strcasecmp (rKept.c_str (), Relative.c_str ()) == 0;
		}
		if (IsFolder (From) && Exists (To))
		{
			CarryOver (rOld, rNew, Relative, rKeep, pnMoved);
			continue;
		}
		if (bKeep && Exists (To))
		{
			f_unlink (Full (To).c_str ());
		}
		if (!Exists (To))
		{
			const size_t nSlash = To.rfind ('/');
			MakeFolders (To.substr (0, nSlash));
			if (f_rename (Full (From).c_str (), Full (To).c_str ()) == FR_OK)
			{
				(*pnMoved)++;
			}
		}
	}
}

static std::string Hex (const u8 *pData, size_t nLength)
{
	std::string Text;
	char Pair[3];
	for (size_t i = 0; i < nLength; i++)
	{
		snprintf (Pair, sizeof Pair, "%02x", pData[i]);
		Text += Pair;
	}
	return Text;
}

static boolean SinkText (const u8 *pData, unsigned nLength, void *pParam)
{
	std::string *pText = static_cast<std::string *> (pParam);
	if (pText->size () + nLength > TextMax)
	{
		return FALSE;
	}
	pText->append (reinterpret_cast<const char *> (pData), nLength);
	return TRUE;
}

struct TFileSink
{
	FIL File;
	mbedtls_sha256_context SHA;
	boolean bWritten;
};

static boolean SinkFile (const u8 *pData, unsigned nLength, void *pParam)
{
	TFileSink *pSink = static_cast<TFileSink *> (pParam);
	mbedtls_sha256_update (&pSink->SHA, pData, nLength);
	UINT nDone;
	if (f_write (&pSink->File, pData, nLength, &nDone) != FR_OK || nDone != nLength)
	{
		pSink->bWritten = FALSE;
	}
	return pSink->bWritten;
}

CRMCatalog::CRMCatalog (CRMHTTPS *pHTTPS)
:	m_pHTTPS (pHTTPS),
	m_nSerial (0),
	m_nAPI (0)
{
}

CRMCatalog::~CRMCatalog (void)
{
	for (mbedtls_pk_context *pKey : m_Keys)
	{
		mbedtls_pk_free (pKey);
		delete pKey;
	}
}

boolean CRMCatalog::AddKey (const char *pPEM, size_t nLength)
{
	std::string Text (pPEM, nLength);		// parsed with its terminating zero counted
	mbedtls_pk_context *pKey = new mbedtls_pk_context;
	mbedtls_pk_init (pKey);
	if (mbedtls_pk_parse_public_key (pKey, reinterpret_cast<const unsigned char *> (Text.c_str ()), Text.size () + 1) != 0)
	{
		mbedtls_pk_free (pKey);
		delete pKey;
		return FALSE;
	}
	m_Keys.push_back (pKey);
	return TRUE;
}

unsigned CRMCatalog::AddKeysIn (const char *pDir)
{
	unsigned nAdded = 0;
	for (unsigned nKey = 1; nKey <= 2; nKey++)
	{
		char Path[160];
		snprintf (Path, sizeof Path, "%s/%u.pem", pDir, nKey);
		FIL File;
		if (f_open (&File, Full (Path).c_str (), FA_READ) != FR_OK)
		{
			break;
		}
		char Text[1024];
		UINT nRead = 0;
		f_read (&File, Text, sizeof Text - 1, &nRead);
		f_close (&File);
		if (!AddKey (Text, nRead))
		{
			break;
		}
		nAdded++;
	}
	return nAdded;
}

char CRMCatalog::LauncherSlot (void)
{
	FIL File;
	if (f_open (&File, Full ("launcher.txt").c_str (), FA_READ) != FR_OK)
	{
		return 0;
	}
	char Text[256];
	UINT nRead = 0;
	f_read (&File, Text, sizeof Text - 1, &nRead);
	f_close (&File);
	Text[nRead] = '\0';
	static const char Prefix[] = "\nos_prefix=LAUNCHER/";
	const char *p = strstr (Text, Prefix);
	if (p == 0 && strncmp (Text, Prefix + 1, sizeof Prefix - 2) == 0)
	{
		p = Text - 1;			// on the first line
	}
	if (p == 0)
	{
		return 0;
	}
	const char c = p[sizeof Prefix - 1];
	return c == 'A' || c == 'B' ? c : 0;
}

unsigned CRMCatalog::Recover (void)
{
	unsigned nFixed = 0;
	// the launcher's slot: launcher.txt is written as launcher.tmp, the old one deleted, the new one renamed
	if (Exists ("launcher.tmp"))
	{
		if (!Exists ("launcher.txt") && f_rename (Full ("launcher.tmp").c_str (), Full ("launcher.txt").c_str ()) == FR_OK)
		{
			CLogger::Get ()->Write (From, LogWarning, "a cut launcher update: launcher.txt from launcher.tmp");
		}
		else
		{
			f_unlink (Full ("launcher.tmp").c_str ());
		}
		nFixed++;
	}
	if (Exists ("LAUNCHER/update.zip"))
	{
		f_unlink (Full ("LAUNCHER/update.zip").c_str ());
		nFixed++;
	}
	const std::vector<std::string> Names = List ("APPS");
	for (const std::string &rName : Names)
	{
		const size_t nDot = rName.rfind ('.');
		if (nDot == std::string::npos)
		{
			continue;
		}
		const std::string Id = rName.substr (0, nDot), Ext = rName.substr (nDot);
		const std::string Path = "APPS/" + rName, Base = "APPS/" + Id;
		if (strcasecmp (Ext.c_str (), ".old") == 0)
		{
			if (!Exists (Base) && f_rename (Full (Path).c_str (), Full (Base).c_str ()) == FR_OK)
			{
				CLogger::Get ()->Write (From, LogWarning, "a cut install: %s put back", Base.c_str ());
			}
			else
			{
				RemoveTree (Path);
			}
			nFixed++;
		}
		else if (strcasecmp (Ext.c_str (), ".new") == 0 || strcasecmp (Ext.c_str (), ".zip") == 0)
		{
			RemoveTree (Path);
			CLogger::Get ()->Write (From, LogWarning, "a cut install: %s removed", Path.c_str ());
			nFixed++;
		}
		else if (strcasecmp (Ext.c_str (), ".del") == 0)
		{
			RemoveTree (Path);
			CLogger::Get ()->Write (From, LogWarning, "a cut delete: %s removed", Path.c_str ());
			nFixed++;
		}
	}
	return nFixed;
}

boolean CRMCatalog::Delete (const char *pId)
{
	const std::string Id (pId != 0 ? pId : "");
	if (Id.empty () || Id.find_first_of ("/\\.:") != std::string::npos || Id == "launcher")
	{
		return FALSE;
	}
	const std::string Base = "APPS/" + Id, Gone = Base + ".del";
	if (!IsFolder (Base))
	{
		return FALSE;
	}
	RemoveTree (Gone);				// a cut delete's leftover, if any
	if (f_rename (Full (Base).c_str (), Full (Gone).c_str ()) != FR_OK)
	{
		return FALSE;
	}
	RemoveTree (Gone);
	CLogger::Get ()->Write (From, LogNotice, "%s deleted%s", Base.c_str (),
				Exists (Gone) ? " (something left in it: removed at the next start)" : "");
	return TRUE;
}

// One address's catalog and signature downloaded and checked; rText: the catalog's bytes
boolean CRMCatalog::FetchOne (const std::string &rURL, std::string &rText)
{
	std::string SigURL = rURL;
	const size_t nDot = SigURL.rfind (".txt");
	if (nDot == std::string::npos || nDot + 4 != SigURL.size ())
	{
		Fail ("url_not_txt");
		return FALSE;
	}
	SigURL.replace (nDot, 4, ".sig");

	std::string Signature;
	rText.clear ();
	if (!m_pHTTPS->Get (rURL.c_str (), SinkText, &rText))
	{
		Fail ("catalog_download(%s)", m_pHTTPS->GetReport ());
		return FALSE;
	}
	if (!m_pHTTPS->Get (SigURL.c_str (), SinkText, &Signature))
	{
		Fail ("signature_download(%s)", m_pHTTPS->GetReport ());
		return FALSE;
	}
	return Verify (rText, Signature);	// Verify says why; a catalog that fails is not read
}

boolean CRMCatalog::Fetch (const char *pURLs, u32 nMinSerial)
{
	m_Report.clear ();
	m_Entries.clear ();
	m_nSerial = 0;
	m_nAPI = 0;
	m_URL.clear ();
	const u64 nStart = CTimer::GetClockTicks64 ();

	// every address asked, the highest serial taken (an address may serve an old catalog, validly signed);
	// between equal serials the first one. An address that fails is left out
	std::vector<std::string> URLs;
	const std::string All (pURLs != 0 ? pURLs : "");
	for (size_t nAt = 0; nAt < All.size (); )
	{
		size_t nEnd = All.find (' ', nAt);
		if (nEnd == std::string::npos)
		{
			nEnd = All.size ();
		}
		if (nEnd > nAt)
		{
			URLs.push_back (All.substr (nAt, nEnd - nAt));
		}
		nAt = nEnd + 1;
	}

	std::string BestText, Serials;
	boolean bHave = FALSE;
	u32 nBest = 0;
	for (const std::string &rURL : URLs)
	{
		std::string Text;
		m_Entries.clear ();
		m_nSerial = 0;
		m_nAPI = 0;
		const boolean bOK = FetchOne (rURL, Text) && Parse (Text);
		char Serial[16];
		snprintf (Serial, sizeof Serial, "%u", m_nSerial);
		Serials += (Serials.empty () ? "" : ",") + std::string (bOK ? Serial : "failed");
		if (bOK && (!bHave || m_nSerial > nBest))
		{
			bHave = TRUE;
			nBest = m_nSerial;
			BestText.swap (Text);
			m_URL = rURL;
		}
	}
	if (URLs.empty ())
	{
		Fail ("url_not_txt");
	}
	if (!bHave)
	{
		m_Entries.clear ();		// m_Report: why each address failed
		m_nSerial = 0;
		m_nAPI = 0;
		return FALSE;
	}
	if (m_nSerial != nBest || URLs.size () > 1)	// the members hold the last address's: the taken one read again
	{
		m_Entries.clear ();
		m_nSerial = 0;
		m_nAPI = 0;
		const std::string Failed = m_Report;
		m_Report.clear ();
		if (!Parse (BestText))
		{
			return FALSE;
		}
		m_Report = Failed;
	}
	if (m_nSerial < nMinSerial)
	{
		Fail ("serial_%u_below_%u", m_nSerial, nMinSerial);
		m_Entries.clear ();
		return FALSE;
	}

	const std::string Failed = m_Report;	// the addresses left out, after the line
	char Line[200];
	snprintf (Line, sizeof Line, "signature=ok serial=%u api=%u entries=%u bytes=%u ms=%u", m_nSerial, m_nAPI,
		  (unsigned) m_Entries.size (), (unsigned) BestText.size (),
		  (unsigned) ((CTimer::GetClockTicks64 () - nStart) / 1000));
	m_Report = Line;
	if (URLs.size () > 1)
	{
		m_Report += " serials=" + Serials + " from=" + m_URL;
	}
	for (const TEntry &rEntry : m_Entries)
	{
		m_Report += " " + rEntry.Id;
		for (const TRelease &rRelease : rEntry.Releases)
		{
			m_Report += ":" + rRelease.Channel + "=" + rRelease.Version;
		}
	}
	if (m_nAPI > API)
	{
		m_Report += " needs_newer_launcher";
	}
	if (!Failed.empty ())
	{
		m_Report += " left_out(" + Failed + ")";
	}
	CLogger::Get ()->Write (From, LogNotice, "%s", m_Report.c_str ());
	return TRUE;
}

boolean CRMCatalog::Verify (const std::string &rText, const std::string &rSignature)
{
	unsigned nKey = 0;
	std::string Base64;
	size_t nAt = 0;
	while (nAt < rSignature.size ())
	{
		size_t nEnd = rSignature.find ('\n', nAt);
		if (nEnd == std::string::npos)
		{
			nEnd = rSignature.size ();
		}
		std::string Line = rSignature.substr (nAt, nEnd - nAt);
		nAt = nEnd + 1;
		while (!Line.empty () && (Line.back () == '\r' || Line.back () == ' '))
		{
			Line.pop_back ();
		}
		if (Line.compare (0, 4, "key ") == 0)
		{
			nKey = (unsigned) atoi (Line.c_str () + 4);
		}
		else if (Line.compare (0, 4, "sig ") == 0)
		{
			Base64 = Line.substr (4);
		}
	}
	if (nKey == 0 || nKey > m_Keys.size ())
	{
		Fail ("signature_key_%u_unknown(have_%u)", nKey, (unsigned) m_Keys.size ());
		return FALSE;
	}
	u8 Raw[160];
	size_t nRaw = 0;
	if (   mbedtls_base64_decode (Raw, sizeof Raw, &nRaw, reinterpret_cast<const unsigned char *> (Base64.data ()),
				      Base64.size ()) != 0
	    || nRaw == 0)
	{
		Fail ("signature_not_base64");
		return FALSE;
	}
	u8 Hash[32];
	mbedtls_sha256 (reinterpret_cast<const unsigned char *> (rText.data ()), rText.size (), Hash, 0);
	const int nResult = mbedtls_pk_verify (m_Keys[nKey - 1], MBEDTLS_MD_SHA256, Hash, sizeof Hash, Raw, nRaw);
	if (nResult != 0)
	{
		Fail ("signature_bad(%d)", nResult);
		return FALSE;
	}
	return TRUE;
}

// UTF-8's Latin-1 letters (C2/C3 xx) as the fonts have them, one byte each; other characters above ASCII left out
static std::string Latin1 (const std::string &rText)
{
	std::string Result;
	for (size_t i = 0; i < rText.size (); i++)
	{
		const u8 c = (u8) rText[i];
		if ((c == 0xC2 || c == 0xC3) && i + 1 < rText.size () && ((u8) rText[i + 1] & 0xC0) == 0x80)
		{
			Result += (char) ((c & 0x03) << 6 | ((u8) rText[++i] & 0x3F));
		}
		else if (c < 0x80)
		{
			Result += (char) c;
		}
	}
	return Result;
}

boolean CRMCatalog::Parse (const std::string &rText)
{
	TEntry *pEntry = 0;
	TRelease *pRelease = 0;
	boolean bFirst = TRUE;
	unsigned nLine = 0;
	size_t nAt = 0;
	while (nAt < rText.size ())
	{
		size_t nEnd = rText.find ('\n', nAt);
		if (nEnd == std::string::npos)
		{
			nEnd = rText.size ();
		}
		std::string Line = rText.substr (nAt, nEnd - nAt);
		nAt = nEnd + 1;
		nLine++;
		while (!Line.empty () && (Line.back () == '\r' || Line.back () == ' ' || Line.back () == '\t'))
		{
			Line.pop_back ();
		}
		if (Line.empty () || Line[0] == '#')
		{
			continue;
		}
		const size_t nSpace = Line.find (' ');
		const std::string Key = Line.substr (0, nSpace);
		const std::string Value = nSpace == std::string::npos ? std::string () : Line.substr (nSpace + 1);

		if (bFirst)
		{
			if (Key != "retrometal-catalog" || atoi (Value.c_str ()) != 1)
			{
				Fail ("not_a_catalog");
				return FALSE;
			}
			bFirst = FALSE;
			continue;
		}
		if (Key.size () > 2 && Key[0] == '[' && Key.back () == ']')
		{
			m_Entries.push_back (TEntry ());
			pEntry = &m_Entries.back ();
			pEntry->Id = Key.substr (1, Key.size () - 2);
			pRelease = 0;
			continue;
		}
		if (pEntry == 0)			// the header
		{
			if (Key == "serial")
			{
				m_nSerial = (u32) strtoul (Value.c_str (), 0, 10);
			}
			else if (Key == "api")
			{
				m_nAPI = (unsigned) atoi (Value.c_str ());
			}
			continue;			// date, and keys this launcher doesn't know
		}
		if (Key == "release")
		{
			pEntry->Releases.push_back (TRelease ());
			pRelease = &pEntry->Releases.back ();
			const size_t nSplit = Value.find (' ');
			pRelease->Channel = Value.substr (0, nSplit);
			pRelease->Version = nSplit == std::string::npos ? std::string () : Value.substr (nSplit + 1);
		}
		else if (Key == "zip" && pRelease != 0)
		{
			// "<models> <size> <sha256> <address>", split by hand: this newlib's sscanf has no %llu
			std::vector<std::string> Words;
			for (size_t nWord = 0; nWord < Value.size (); )
			{
				const size_t nNext = Value.find (' ', nWord);
				const size_t nStop = nNext == std::string::npos ? Value.size () : nNext;
				if (nStop > nWord)
				{
					Words.push_back (Value.substr (nWord, nStop - nWord));
				}
				nWord = nStop + 1;
			}
			char *pEnd = 0;
			TZip Zip;
			if (Words.size () == 4)
			{
				Zip.nSize = strtoull (Words[1].c_str (), &pEnd, 10);
			}
			if (Words.size () != 4 || pEnd == 0 || *pEnd != '\0' || Words[2].size () != 64)
			{
				Fail ("bad_zip_line_%u", nLine);
				return FALSE;
			}
			Zip.Models = Words[0];
			Zip.SHA256 = Words[2];
			Zip.URL = Words[3];
			pRelease->Zips.push_back (Zip);
		}
		else if (Key == "file")
		{
			// "<path> <size> <sha256> <address>": the path has no spaces
			std::vector<std::string> Words;
			for (size_t nWord = 0; nWord < Value.size (); )
			{
				const size_t nNext = Value.find (' ', nWord);
				const size_t nStop = nNext == std::string::npos ? Value.size () : nNext;
				if (nStop > nWord)
				{
					Words.push_back (Value.substr (nWord, nStop - nWord));
				}
				nWord = nStop + 1;
			}
			char *pEnd = 0;
			TFile File;
			if (Words.size () == 4)
			{
				File.nSize = strtoull (Words[1].c_str (), &pEnd, 10);
			}
			const std::string &rPath = Words.empty () ? Value : Words[0];
			if (   Words.size () != 4 || pEnd == 0 || *pEnd != '\0' || Words[2].size () != 64
			    || rPath.empty () || rPath[0] == '/' || rPath.find ("..") != std::string::npos
			    || rPath.find_first_of ("\\:") != std::string::npos)
			{
				Fail ("bad_file_line_%u", nLine);
				return FALSE;
			}
			File.Path = Words[0];
			File.SHA256 = Words[2];
			File.URL = Words[3];
			pEntry->Files.push_back (File);
		}
		else if (Key == "notes" && pRelease != 0)	{ pRelease->Notes = Value; }
		else if (Key == "keep")				{ pEntry->Keep.push_back (Value); }
		else if (Key == "name")				{ pEntry->Name = Value; }
		else if (Key == "kind")				{ pEntry->Kind = Value; }
		else if (Key == "text")				{ pEntry->Text = Value; }
		else if (Key == "text-utf8")			{ pEntry->Text = Latin1 (Value); }	// after text: with its accents
		else if (Key == "licence")			{ pEntry->Licence = Value; }
		else if (Key == "source")			{ pEntry->Source = Value; }
	}
	if (bFirst)
	{
		Fail ("empty_catalog");
		return FALSE;
	}
	return TRUE;
}

const CRMCatalog::TEntry *CRMCatalog::Find (const char *pId) const
{
	for (const TEntry &rEntry : m_Entries)
	{
		if (rEntry.Id == pId)
		{
			return &rEntry;
		}
	}
	return 0;
}

boolean CRMCatalog::Install (const char *pId, const char *pChannel, unsigned nModel)
{
	m_Report.clear ();
	const u64 nStart = CTimer::GetClockTicks64 ();
	const TEntry *pEntry = Find (pId);
	if (pEntry == 0)
	{
		Fail ("no_entry=%s", pId);
		return FALSE;
	}
	const TRelease *pRelease = 0;
	for (const TRelease &rRelease : pEntry->Releases)
	{
		if (rRelease.Channel == pChannel || (pRelease == 0 && rRelease.Channel == "stable"))
		{
			pRelease = &rRelease;
		}
	}
	if (pRelease == 0)
	{
		Fail ("no_release=%s", pChannel);
		return FALSE;
	}
	char Model[8];
	snprintf (Model, sizeof Model, "pi%u", nModel);
	const TZip *pZip = 0;
	for (const TZip &rZip : pRelease->Zips)
	{
		const std::string List = "," + rZip.Models + ",";
		if (List.find (std::string (",") + Model + ",") != std::string::npos)
		{
			pZip = &rZip;
		}
	}
	if (pZip == 0)
	{
		Fail ("no_zip_for=%s", Model);
		return FALSE;
	}

	const boolean bLauncher = strcmp (pId, "launcher") == 0;
	const std::string Base = bLauncher ? std::string ("LAUNCHER") : std::string ("APPS/") + pId;
	const std::string ZipPath = bLauncher ? Base + "/update.zip" : Base + ".zip";
	const std::string NewPath = Base + ".new";
	const std::string OldPath = Base + ".old";
	if (bLauncher)
	{
		f_mkdir (Full (Base).c_str ());
	}
	else
	{
		RemoveTree (NewPath);		// what a cut install left
		RemoveTree (OldPath);
	}

	// the zip, into the card, checked; its folder made first (a new card has no APPS/ yet)
	const size_t nSlash = ZipPath.rfind ('/');
	if (nSlash != std::string::npos)
	{
		MakeFolders (ZipPath.substr (0, nSlash));
	}
	TFileSink Sink;
	Sink.bWritten = TRUE;
	if (f_open (&Sink.File, Full (ZipPath).c_str (), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
	{
		Fail ("create=%s", ZipPath.c_str ());
		return FALSE;
	}
	mbedtls_sha256_init (&Sink.SHA);
	mbedtls_sha256_starts (&Sink.SHA, 0);
	const boolean bGot = m_pHTTPS->Get (pZip->URL.c_str (), SinkFile, &Sink);
	const boolean bClosed = f_close (&Sink.File) == FR_OK;
	u8 Digest[32];
	mbedtls_sha256_finish (&Sink.SHA, Digest);
	mbedtls_sha256_free (&Sink.SHA);
	const std::string Got = Hex (Digest, sizeof Digest);
	const u64 nGotSize = m_pHTTPS->GetBytes ();
	m_Report = std::string ("version=") + pRelease->Version + " " + Model + " " + m_pHTTPS->GetReport ();
	if (!bGot || !bClosed || !Sink.bWritten || nGotSize != pZip->nSize || strcasecmp (Got.c_str (), pZip->SHA256.c_str ()) != 0)
	{
		f_unlink (Full (ZipPath).c_str ());
		Fail ("zip_not_as_listed(size=%llu/%llu sha=%s)", (unsigned long long) nGotSize,
		      (unsigned long long) pZip->nSize, Got.substr (0, 12).c_str ());
		return FALSE;
	}

	if (bLauncher)
	{
		return InstallSlot (ZipPath, *pRelease, Got, nStart);
	}

	// extracted into APPS/<id>.new
	CString Unzip;
	const boolean bUnzipped = RMUnzip (ZipPath.c_str (), (Base + "/").c_str (), NewPath.c_str (), &Unzip);
	m_Report += std::string (" ") + (const char *) Unzip;
	if (!bUnzipped)
	{
		RemoveTree (NewPath);
		f_unlink (Full (ZipPath).c_str ());
		Fail ("unzip");
		return FALSE;
	}

	// the user's files carried over, installed.txt, the folders swapped
	unsigned nMoved = 0;
	const boolean bOld = IsFolder (Base);
	if (bOld)
	{
		CarryOver (Base, NewPath, "", pEntry->Keep, &nMoved);
	}
	FIL Record;
	if (f_open (&Record, Full (NewPath + "/installed.txt").c_str (), FA_WRITE | FA_CREATE_ALWAYS) == FR_OK)
	{
		char Text[512];
		const int nText = snprintf (Text, sizeof Text,
					    "# What rmcatalog installed here\n"
					    "catalog %s\nserial %u\nchannel %s\nversion %s\nzip %s\n",
					    m_URL.c_str (), m_nSerial, pRelease->Channel.c_str (), pRelease->Version.c_str (),
					    Got.c_str ());
		UINT nDone;
		f_write (&Record, Text, (UINT) nText, &nDone);
		f_close (&Record);
	}
	if (bOld && f_rename (Full (Base).c_str (), Full (OldPath).c_str ()) != FR_OK)
	{
		Fail ("rename_old");
		return FALSE;
	}
	if (f_rename (Full (NewPath).c_str (), Full (Base).c_str ()) != FR_OK)
	{
		if (bOld)
		{
			f_rename (Full (OldPath).c_str (), Full (Base).c_str ());	// back as it was
		}
		Fail ("rename_new");
		return FALSE;
	}
	RemoveTree (OldPath);
	f_unlink (Full (ZipPath).c_str ());

	char Line[160];
	snprintf (Line, sizeof Line, " carried=%u replaced=%d install_ms=%u", nMoved, bOld ? 1 : 0,
		  (unsigned) ((CTimer::GetClockTicks64 () - nStart) / 1000));
	m_Report += Line;
	CLogger::Get ()->Write (From, LogNotice, "installed %s: %s", pId, m_Report.c_str ());
	return TRUE;
}

unsigned CRMCatalog::FetchFiles (const char *pId, TFileStep *pStep, void *pParam)
{
	m_Report.clear ();
	const TEntry *pEntry = Find (pId);
	if (pEntry == 0)
	{
		return 0;
	}
	unsigned nMissing = 0, nGot = 0, nIndex = 0;
	for (const TFile &rFile : pEntry->Files)
	{
		nMissing += Exists (rFile.Path) ? 0 : 1;
	}
	for (const TFile &rFile : pEntry->Files)
	{
		if (Exists (rFile.Path))
		{
			continue;
		}
		if (pStep != 0 && !(*pStep) (nIndex++, nMissing, rFile.Path.c_str (), pParam))
		{
			Fail ("stopped");
			break;
		}
		const std::string Part = rFile.Path + ".part";
		const size_t nSlash = rFile.Path.rfind ('/');
		if (nSlash != std::string::npos)
		{
			MakeFolders (rFile.Path.substr (0, nSlash));
		}
		TFileSink Sink;
		Sink.bWritten = TRUE;
		if (f_open (&Sink.File, Full (Part).c_str (), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
		{
			Fail ("create=%s", Part.c_str ());
			break;
		}
		mbedtls_sha256_init (&Sink.SHA);
		mbedtls_sha256_starts (&Sink.SHA, 0);
		const boolean bGot = m_pHTTPS->Get (rFile.URL.c_str (), SinkFile, &Sink);
		const boolean bClosed = f_close (&Sink.File) == FR_OK;
		u8 Digest[32];
		mbedtls_sha256_finish (&Sink.SHA, Digest);
		mbedtls_sha256_free (&Sink.SHA);
		const std::string Got = Hex (Digest, sizeof Digest);
		const u64 nGotSize = m_pHTTPS->GetBytes ();
		if (   !bGot || !bClosed || !Sink.bWritten || nGotSize != rFile.nSize
		    || strcasecmp (Got.c_str (), rFile.SHA256.c_str ()) != 0)
		{
			f_unlink (Full (Part).c_str ());
			Fail ("file_not_as_listed(%s size=%llu/%llu sha=%s)", rFile.Path.c_str (), (unsigned long long) nGotSize,
			      (unsigned long long) rFile.nSize, Got.substr (0, 12).c_str ());
			continue;			// the others may still be right
		}
		if (f_rename (Full (Part).c_str (), Full (rFile.Path).c_str ()) != FR_OK)
		{
			f_unlink (Full (Part).c_str ());
			Fail ("rename=%s", rFile.Path.c_str ());
			continue;
		}
		nGot++;
	}
	return nGot;
}

boolean CRMCatalog::InstallSlot (const std::string &rZip, const TRelease &rRelease, const std::string &rSHA, u64 nStart)
{
	const char cActive = LauncherSlot ();
	const char cTarget = cActive == 'A' ? 'B' : 'A';
	const std::string Slot = std::string ("LAUNCHER/") + cTarget;
	RemoveTree (Slot);			// the slot not in use: an older launcher, or a cut install's

	CString Unzip;
	const boolean bUnzipped = RMUnzip (rZip.c_str (), "LAUNCHER/", Slot.c_str (), &Unzip);
	m_Report += std::string (" ") + (const char *) Unzip;
	if (!bUnzipped)
	{
		RemoveTree (Slot);
		f_unlink (Full (rZip).c_str ());
		Fail ("unzip");
		return FALSE;
	}
	char Text[512];
	FIL File;
	if (f_open (&File, Full (Slot + "/installed.txt").c_str (), FA_WRITE | FA_CREATE_ALWAYS) == FR_OK)
	{
		const int n = snprintf (Text, sizeof Text,
					"# What rmcatalog installed here\n"
					"catalog %s\nserial %u\nchannel %s\nversion %s\nzip %s\n",
					m_URL.c_str (), m_nSerial, rRelease.Channel.c_str (), rRelease.Version.c_str (),
					rSHA.c_str ());
		UINT nDone;
		f_write (&File, Text, (UINT) n, &nDone);
		f_close (&File);
	}

	// launcher.txt names the new slot: written as launcher.tmp, the old one deleted, the new one renamed. A cut between
	// the two leaves no launcher.txt (the root's launcher boots) and a whole launcher.tmp, which Recover renames
	const int n = snprintf (Text, sizeof Text,
				"# RetroMetal's launcher: the slot the firmware boots, written by its update; missing, the\n"
				"# card's root (its own launcher). Version %s.\nos_prefix=LAUNCHER/%c/\n",
				rRelease.Version.c_str (), cTarget);
	UINT nDone = 0;
	if (   f_open (&File, Full ("launcher.tmp").c_str (), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK
	    || f_write (&File, Text, (UINT) n, &nDone) != FR_OK || nDone != (UINT) n
	    || f_close (&File) != FR_OK)
	{
		f_unlink (Full ("launcher.tmp").c_str ());
		f_unlink (Full (rZip).c_str ());
		Fail ("launcher_tmp");
		return FALSE;
	}
	f_unlink (Full ("launcher.txt").c_str ());
	if (f_rename (Full ("launcher.tmp").c_str (), Full ("launcher.txt").c_str ()) != FR_OK)
	{
		Fail ("launcher_txt");		// no launcher.txt: the root's launcher boots; Recover renames at its start
		return FALSE;
	}
	f_unlink (Full (rZip).c_str ());

	char Line[120];
	snprintf (Line, sizeof Line, " slot=%c was=%c install_ms=%u", cTarget, cActive != 0 ? cActive : '-',
		  (unsigned) ((CTimer::GetClockTicks64 () - nStart) / 1000));
	m_Report += Line;
	CLogger::Get ()->Write (From, LogNotice, "launcher installed: %s", m_Report.c_str ());
	return TRUE;
}

void CRMCatalog::Fail (const char *pFormat, ...)
{
	va_list Args;
	va_start (Args, pFormat);
	char Text[600];
	vsnprintf (Text, sizeof Text, pFormat, Args);
	va_end (Args);
	if (!m_Report.empty ())
	{
		m_Report += " ";
	}
	m_Report += std::string ("failed=") + Text;
	CLogger::Get ()->Write (From, LogWarning, "%s", m_Report.c_str ());
}
