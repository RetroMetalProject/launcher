// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// catalogkeys.h: the public catalog's address and the public keys a catalog must be signed with (ECDSA P-256): key 1, the one in use, then key 2, the
// spare.
//
// The SHA-256 of each key's DER: key 1 0d9ef7c48bb1d15d..., key 2 556ce7425550befb...
// A development card may add a test key in RETROMETAL/keys/1.pem (tools/catalog key), after these.
#ifndef RM_LAUNCHER_CATALOGKEYS_H
#define RM_LAUNCHER_CATALOGKEYS_H

// The public catalog's two addresses, GitHub Pages and the repository's raw file (both asked, the highest
// serial taken; Pages needs a GitHub job after a push, the raw file none). settings.txt's `catalog` names another: a
// private one on the home network
#define RM_CATALOG_URL	"https://retrometalproject.github.io/catalog/catalog.txt " \
			"https://raw.githubusercontent.com/RetroMetalProject/catalog/main/catalog.txt"
#define RM_CATALOG_KEYS_DIR	"RETROMETAL/keys"	// a development card's test key, after the ones here

static const char *const s_CatalogKeys[] =
{
	// key 1, in use
	"-----BEGIN PUBLIC KEY-----\n"
	"MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAED6VRbR2z8Kt2i3x+2dCepSaVso7M\n"
	"8vtQkZI1AJLaVAImIrh6KGOph0drblifi2PaLGlhwJC39LBs+DBALUP2Zg==\n"
	"-----END PUBLIC KEY-----\n",
	// key 2, the spare
	"-----BEGIN PUBLIC KEY-----\n"
	"MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEppxuYGcJY5LCLfHeuGJ7+nOLv7XU\n"
	"6x3p1e5ay0rHR1vRa6FeZMKIVUbk7J2OqTcWVjOH80UgDpP3grvyVgz7ug==\n"
	"-----END PUBLIC KEY-----\n",
	0
};

#endif
