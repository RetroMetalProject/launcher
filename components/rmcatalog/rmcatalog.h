// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// rmcatalog: RetroMetal's catalog. Fetch downloads catalog.txt and
// catalog.sig, checks the signature (ECDSA P-256 over the SHA-256 of the catalog's bytes) against the public keys given,
// and reads the entries; Install downloads an entry's zip for this board, checks its size and SHA-256, extracts it into
// APPS/<id>.new/, carries the user's own files and the `keep` files over from APPS/<id>/, swaps the folders and writes
// APPS/<id>/installed.txt. Downloads through components/rmhttps, the zip through components/rmunzip, files through
// FatFs (components/rmfiles mounts the card). Blocking: call from a task of its own.
//
// An app builds with COMPONENTS += rmcatalog rmunzip rmhttps, OBJS += rmcatalog.o rmunzip.o rmhttps.o, and
// mk/mbedtls.mk.
#ifndef RM_RMCATALOG_H
#define RM_RMCATALOG_H

#include <circle/string.h>
#include <circle/types.h>
#include <mbedtls/pk.h>

#include <string>
#include <vector>

#include "rmhttps.h"

class CRMCatalog
{
public:
	struct TZip
	{
		std::string Models;		// "pi3", "pi4,pi5", ...
		u64 nSize;
		std::string SHA256;		// 64 hex digits
		std::string URL;
	};

	struct TRelease
	{
		std::string Channel;		// "stable", "test"
		std::string Version;
		std::string Notes;
		std::vector<TZip> Zips;
	};

	struct TEntry
	{
		std::string Id;
		std::string Name;
		std::string Kind;
		std::string Text;
		std::string Licence;
		std::string Source;
		std::vector<std::string> Keep;
		std::vector<TRelease> Releases;
	};

	static const unsigned API = 1;		// the platform contract this code follows

	CRMCatalog (CRMHTTPS *pHTTPS);
	~CRMCatalog (void);

	// A public key (PEM) the catalog may be signed with; the first added is key 1. FALSE if it does not parse
	boolean AddKey (const char *pPEM, size_t nLength);

	// The keys in a folder of the card, 1.pem then 2.pem (a development card's test key); returns how many
	unsigned AddKeysIn (const char *pDir);

	// What a cut install left in APPS/ put right, before the launcher reads it: an app folder renamed away and not
	// replaced (APPS/<id>.old without APPS/<id>) back in place; every other <id>.old, <id>.new and <id>.zip removed, and
	// what a cut delete left (<id>.del);
	// a launcher.tmp with no launcher.txt (cut between the two) made launcher.txt, any other removed, and
	// LAUNCHER/update.zip. Returns how many were put right
	static unsigned Recover (void);

	// An app deleted (the launcher's CATALOG, D twice): APPS/<id> renamed APPS/<id>.del,
	// then removed with all it holds, so a cut never leaves half an app that looks whole (Recover removes a .del). What
	// the app keeps elsewhere on the card stays. Not the launcher. FALSE if APPS/<id> isn't there or can't be renamed
	static boolean Delete (const char *pId);

	// Downloads pURL (".../catalog.txt") and its signature (the same address with ".sig"), checks it, reads it. A serial
	// below nMinSerial is refused (an old catalog replayed)
	boolean Fetch (const char *pURL, u32 nMinSerial = 0);

	u32 GetSerial (void) const				{ return m_nSerial; }
	unsigned GetAPI (void) const				{ return m_nAPI; }
	const std::vector<TEntry> &GetEntries (void) const	{ return m_Entries; }
	const TEntry *Find (const char *pId) const;

	// Installs entry pId's release on pChannel ("test" falls back on "stable") for Pi model nModel (3, 4, 5). The entry
	// "launcher" goes into the launcher's slot not in use (LAUNCHER/A/ or B/; its zip holds LAUNCHER/...), then
	// launcher.txt names that slot: the next boot runs it (the root's launcher stays as it is)
	boolean Install (const char *pId, const char *pChannel, unsigned nModel);

	// The slot launcher.txt names: 'A', 'B', or 0 (none: the root's launcher boots)
	static char LauncherSlot (void);

	const char *GetReport (void) const			{ return m_Report.c_str (); }

private:
	boolean Parse (const std::string &rText);
	boolean InstallSlot (const std::string &rZip, const TRelease &rRelease, const std::string &rSHA, u64 nStart);
	boolean Verify (const std::string &rText, const std::string &rSignature);
	void Fail (const char *pFormat, ...);

private:
	CRMHTTPS *m_pHTTPS;
	std::vector<mbedtls_pk_context *> m_Keys;
	std::string m_URL;
	u32 m_nSerial;
	unsigned m_nAPI;
	std::vector<TEntry> m_Entries;
	std::string m_Report;
};

#endif
