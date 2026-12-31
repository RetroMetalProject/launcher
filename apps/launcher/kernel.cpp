// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// launcher: reads APPS/ (each folder's info.txt and kernel), draws its pages (page.cpp, controllers.cpp,
// network.cpp, rmui) into a double-buffered 32-bit framebuffer, and starts the selected app through
// app.txt and a reboot (rmapps). Keys come from rminput: USB keyboards, pads, and the link.
// The pages: APPS (three orders), INPUT (once CONTROLLERS: the players, ASSIGN, TEST, the keyboard layout), NETWORK (Ethernet, the
// clock and its zone) and SETTINGS (the video, the keyboard's layout, the zone, a restart), in
// rmlook's look. Settings in the card's settings.txt (rmsettings).
#include "kernel.h"
#include "version.h"

#include <circle/machineinfo.h>
#include <circle/netdevice.h>
#include <circle/util.h>
#include "rmboot.h"
#include "rmclock.h"
#include <circle/startup.h>
#include "fmhost.h"
#include "fmscreen.h"
#include "rmfatfs.h"
#include "rmsettings.h"

#include "fonts/terminusbold24x12.h"
#include "fonts/terminusbold16x8.h"
#include "fonts/vga8x8.h"
#include "ui.h"
#include "rmpiconweb.h"		// the icon for the file server's page, made at build time (art/logo.mk)

#ifndef RM_BUILD
#define RM_BUILD "unknown"
#endif

static const char FromKernel[] = "launcher";

// HDMI's frame; composite's is the CVBS launcher's, chosen at boot (StartScreen)
#define SCREEN_W	1280
#define SCREEN_H	720

// HDMI 720p: MetalNext's text size (Terminus Bold 20 x 10 before); composite's at boot
static const TRMFont *s_pFont = &terminusbold24x12;

static CKernel *s_pKernel = 0;

// A panic (an exception, a failed assertion) halts the kernel: the log's last lines go on the screen,
// for the capture, as there is no serial adapter yet
static void PanicScreen (void)
{
	if (s_pKernel != 0)
	{
		s_pKernel->ShowPanic ();
	}
}

void CKernel::ShowPanic (void)
{
	if (m_Surface[m_nShown].pPixels != 0)	// none before StartScreen
	{
		DrawLog (m_Surface[m_nShown], TRUE);
		if (m_nRowsEach != 0)
		{
			RMPresent (m_Full[m_nShown], m_Frame[m_nShown], m_nRowsEach);
		}
		CRMVideo::ShowAsDrawn ();	// the Pi 5: written back from the cache
	}
}

// The log's last lines in a band of the surface (NETWORK, on Wi-Fi without an address)
void CKernel::DrawLogLines (const TRMSurface &S, int y0, int y1)
{
	static char Log[4096];
	int n = m_Logger.Read (Log, sizeof Log - 1, FALSE);
	Log[n > 0 ? n : 0] = '\0';
	const uint32_t Bg = RMUI_RGB (0x10, 0x10, 0x18);
	RMFill (S, 0, y0, S.nWidth, y1 - y0, Bg);
	const int nRows = (y1 - y0) / (*s_pFont).nHeight;
	const char *Lines[64];
	int nLines = 0;
	for (char *p = Log; *p != '\0' && nLines < 64; )
	{
		Lines[nLines++] = p;
		char *pEnd = strchr (p, '\n');
		if (pEnd == 0)
		{
			break;
		}
		*pEnd = '\0';
		p = pEnd + 1;
	}
	const int nFirst = nLines > nRows ? nLines - nRows : 0;
	for (int i = nFirst; i < nLines; i++)
	{
		RMText (S, 10, y0 + (i - nFirst) * (*s_pFont).nHeight, Lines[i], (*s_pFont), RMUI_RGB (0xA0, 0xA0, 0xA8), Bg,
			S.nWidth - 20);
	}
}

// The log's last lines on a surface: the panic screen, and NETWORK's L (there is no serial adapter)
void CKernel::DrawLog (const TRMSurface &S, boolean bPanic)
{
	static char Log[8192];
	int n = m_Logger.Read (Log, sizeof Log - 1, FALSE);
	Log[n > 0 ? n : 0] = '\0';
	const uint32_t Bg = bPanic ? RMUI_RGB (0x30, 0x00, 0x00) : RMUI_RGB (0x00, 0x00, 0x00);
	RMFill (S, 0, 0, S.nWidth, S.nHeight, Bg);
	RMText (S, 10, 4, bPanic ? "THE LAUNCHER STOPPED (a panic). The log's last lines:"
				 : "THE LOG (L: back to NETWORK). Its last lines:", (*s_pFont), RMUI_RGB (0xFF, 0xE0, 0x66), Bg);

	// the last lines that fit, oldest first
	const int nRows = (S.nHeight - 30) / (*s_pFont).nHeight;
	const char *Lines[64];
	int nLines = 0;
	for (char *p = Log; *p != '\0' && nLines < 64; )
	{
		Lines[nLines++] = p;
		char *pEnd = strchr (p, '\n');
		if (pEnd == 0)
		{
			break;
		}
		*pEnd = '\0';
		p = pEnd + 1;
	}
	const int nFirst = nLines > nRows ? nLines - nRows : 0;
	for (int i = nFirst; i < nLines; i++)
	{
		RMText (S, 10, 30 + (i - nFirst) * (*s_pFont).nHeight, Lines[i], (*s_pFont), RMUI_RGB (0xFF, 0xFF, 0xFF), Bg,
			S.nWidth - 20);
	}
}

static const char *const s_OrderKeys[] = {"az", "kind", "recent"};
static const char *const s_OrderLabels[] = {"A-Z", "BY KIND", "RECENT"};

CKernel::CKernel (void)
:	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_USBHCI (&m_Interrupt, &m_Timer, TRUE),
	m_Files (&m_Interrupt, &m_Timer),
	m_Apps (&m_Files),
	m_Input (&m_USBHCI),
	m_pFrameBuffer (0),
	m_nMarginX (0),
	m_nMarginY (0),
	m_nScreenHeight (SCREEN_H),
	m_bKeep (FALSE),
	m_nKeepSeconds (0),
	m_nKeepTotal (10),
	m_nShown (0),
	m_pLink (0),
	m_nPage (PageApps),
	m_bDirty (TRUE),
	m_bRescan (FALSE),
	m_nFrame (0),
	m_Order (OrderAZ),
	m_nSelectedApp (0),
	m_InHost (&m_Input),
	m_nShownSecond (0),
	m_nFilesSeen (0),
	m_NetHost (&m_Net, &m_Netm, true),	// NETWORK's Pi side, rmnetui_pi (the launcher's code moved there)
	m_bShowLog (FALSE),
	m_nBandRequest (0),
	m_bSaveSettings (FALSE),
	m_SetKind {},
	m_SetAsk {},
	m_nVideoPending (0),
	m_StandardPending (RMVideoPAL),
	m_bInterlacedPending (FALSE),
	m_OutputPending (RMVideoAuto),
	m_nRestartAsk (0),
	m_bSettingsRestart (FALSE),
	m_CPU (CPUSpeedLow),			// the launcher idles low; a catalog job raises it
	m_pHTTPS (0),
	m_pCatalog (0),
	m_bCatalogTried (FALSE),
	m_bCatalogRead (FALSE),
	m_bCatalogUntrusted (FALSE),
	m_nCatAsk (0),
	m_nCatAskRow (-1),
	m_bCatPickNew (FALSE),
	m_bCatAskDelete (FALSE),
	m_bCatalogRestart (FALSE),
	m_nLastVSync (0),
	m_nPeriodUs (16667)
{
	m_Last[0] = '\0';
	m_Clock[0] = '\0';
	memset (m_Frame, 0, sizeof m_Frame);
	memset (m_Full, 0, sizeof m_Full);
	m_pLogical = 0;
	m_nRowsEach = 0;
	memset (m_Surface, 0, sizeof m_Surface);
}

CKernel::~CKernel (void)
{
}

boolean CKernel::Initialize (void)
{
	if (!m_Serial.Initialize (115200))
	{
		return FALSE;
	}
	CDevice *pTarget = m_DeviceNameService.GetDevice (m_Options.GetLogDevice (), FALSE);
	if (!m_Logger.Initialize (pTarget != 0 ? pTarget : &m_Serial))
	{
		return FALSE;
	}
	if (!m_Interrupt.Initialize () || !m_Timer.Initialize ())
	{
		return FALSE;
	}
	static const TFilesApp App = {"RETRO METAL PROJECT", "Retro Metal Project", UiDeco (), 0, 0,
				      rmpiconweb, sizeof rmpiconweb};	// the file server's page
	CFilesServer::SetApp (App);

	return TRUE;
}

// The frame for this boot's output (rmvideo; the card mounted, its settings read): HDMI 1280 x 720 in
// Terminus Bold 20 x 10; composite the CVBS launcher's 424 x 240 in VGA 8 x 8 (PAL: 288 lines, 40
// more rows of page), or interlaced 480 (576) lines in Terminus Bold 8 x 16;
// HDMI 480p or 576p as composite, the TV's frame, at either line count (IsTVFullLines).
// The pages are drawn into the safe area; Redraw carries its edges into the margins
boolean CKernel::StartScreen (void)
{
	unsigned nWidth = SCREEN_W, nHeight = SCREEN_H;
	m_nMarginX = m_nMarginY = 0;
	m_nRowsEach = 0;
	unsigned nLogicalW = 0, nLogicalH = 0;
	CRMVideo::SetChooserModes (RMVIDEO_CHOOSE_SD);	// V offers HDMI 480p60 and 576p50 where the display lists them
	if (CRMVideo::IsTVFrame ())
	{
		// the firmware's composite display, 720 x 480 (576 in PAL) in every mode: the GPU scales
		// nothing; progressive output shows every other row. The pages are drawn at 720 x 240
		// (288; twice interlaced), a pixel a sample across (720 with the same
		// 8-pixel font, narrower text, more columns), and put into it by RMPresent, a row in both rows of
		// its pair (once interlaced). The text 72 samples from each edge, as at 480 (a CRT showed it whole there):
		// 64 of margin and the pages' own cell
		const boolean bPAL = CRMVideo::GetDisplayHz () == 50;	// this boot's timing (the encoder's; 576p)
		UiSetPAL (bPAL);
		const boolean bInterlaced = CRMVideo::IsTVFullLines ();	// composite's scan; HDMI SD
		const unsigned nScale = bInterlaced ? 2 : 1;
		nWidth = 720;
		nHeight = bPAL ? 576 : 480;
		nLogicalW = 720;
		nLogicalH = (bPAL ? 288 : 240) * nScale;
		m_nRowsEach = bInterlaced ? 1 : 2;
		if (CRMVideo::GetOutput () == RMVideoComposite)
		{
			m_nMarginX = 64;
			m_nMarginY = (bPAL ? 20 : 16) * nScale;		// as every app's (rmlook)
		}
		else		// HDMI 480p, 576p, a flat panel's 3.5 % a side: the text 24 samples
		{		// from the sides (16 and the pages' cell), 16 or 20 lines from the edges, the page their height
			m_nMarginX = 16;
			m_nMarginY = (bPAL ? 20 : 16) * nScale / 2;
		}
		s_pFont = bInterlaced ? &terminusbold16x8 : &vga8x8;
	}

	m_pFrameBuffer = new CRMFrameBuffer (nWidth, nHeight, 32, nWidth, 2 * nHeight);
	if (   m_pFrameBuffer == 0
	    || !m_pFrameBuffer->Initialize ()
	    || m_pFrameBuffer->GetWidth () != nWidth
	    || m_pFrameBuffer->GetHeight () != nHeight)
	{
		m_Logger.Write (FromKernel, LogPanic, "framebuffer %ux%ux32 failed", nWidth, nHeight);
		return FALSE;
	}
	m_nScreenHeight = nHeight;
	const unsigned nPitch = m_pFrameBuffer->GetPitch () / 4;
	uint32_t *pBase = (uint32_t *) (uintptr) m_pFrameBuffer->GetBuffer ();
	for (unsigned i = 0; i < 2; i++)
	{
		m_Frame[i] = {pBase + (uintptr) i * nHeight * nPitch, (int) nWidth, (int) nHeight, (int) nPitch};
		RMFill (m_Frame[i], 0, 0, m_Frame[i].nWidth, m_Frame[i].nHeight, UiBlack);
		m_Full[i] = m_Frame[i];
	}
	if (m_nRowsEach != 0)
	{
		// composite: the pages into one logical surface in ordinary memory, presented into each half
		m_pLogical = new uint32_t[nLogicalW * nLogicalH];
		const TRMSurface Logical = {m_pLogical, (int) nLogicalW, (int) nLogicalH, (int) nLogicalW};
		RMFill (Logical, 0, 0, Logical.nWidth, Logical.nHeight, UiBlack);
		m_Full[0] = m_Full[1] = Logical;
	}
	for (unsigned i = 0; i < 2; i++)
	{
		m_Surface[i] = UiSafeArea (m_Full[i], m_nMarginX, m_nMarginY);
	}
	CRMVideo::Describe (&m_Video);		// "HDMI 720p50", "composite NTSC 4.43 240p"
	m_nPeriodUs = CRMVideo::GetFrameUs ();
	m_Logger.Write (FromKernel, LogNotice, "screen %ux%u, %s", nWidth, nHeight, (const char *) m_Video);

	return TRUE;
}

TShutdownMode CKernel::Run (void)
{
	const CMachineInfo *pInfo = CMachineInfo::Get ();
	m_Logger.Write (FromKernel, LogNotice, "boot app=launcher build=%s model=\"%s\"", RM_BUILD,
			pInfo->GetMachineName ());

	s_pKernel = this;
	m_Logger.RegisterPanicHandler (PanicScreen);

	m_Board = pInfo->GetMachineName ();
	m_Board.Replace ("Raspberry ", "");
	m_Build.Format ("launcher %s", LAUNCHER_VERSION);

	m_Model.pApps = m_AppList;
	m_Model.pRows = m_Rows;
	m_Model.pBoard = m_Netm.pBoard = m_Board;
	m_Model.pBuild = m_Netm.pBuild = m_Build;
	m_Model.pKernel = RMAPPS_KERNEL;
	for (unsigned i = 0; i < g_nRMZones && i < sizeof m_ZoneLabels / sizeof m_ZoneLabels[0]; i++)
	{
		m_ZoneLabels[i] = g_RMZones[i].pLabel;
		m_Netm.nZones = (int) i + 1;
	}
	m_Netm.pZones = m_ZoneLabels;

	// the card and its settings first: they choose the frame
	const boolean bFiles = m_Files.Initialize ();	// and the settings (rmfiles loads settings.txt)
	// USB, then rmboot: C, H or A tapped as it starts, and the Pi 4's auto rule, before any
	// frame (a Pi 4 with no display gets none from the firmware, and the screen's failure halts)
	if (!m_USBHCI.Initialize ())
	{
		m_Logger.Write (FromKernel, LogError, "USB did not start");
	}
	CRMBoot::Keys (&m_Input, &m_Apps);
	if (!StartScreen ())
	{
		return ShutdownHalt;
	}
	m_Model.pVideo = m_Netm.pVideo = m_Set.pVideo = m_Video;	// formatted by StartScreen
	CRMVideo::ApplyAtBoot ();			// NTSC 4.43, PAL60
	CRMVideo::CentreAtBoot ();			// the card's cvbs_x, cvbs_y
	ResetChoices ();				// SETTINGS' VIDEO and OUTPUT rows: what is set

	if (bFiles)
	{
		const char *pPage = CRMSettings::Get ()->GetString ("page");
		if (strcmp (pPage, "network") == 0 || strcmp (pPage, "settings") == 0 || strcmp (pPage, "files") == 0)
		{
			// after USE WI-FI or USE CABLE; after SETTINGS' video or restart; after File Commander's video
			m_nPage = pPage[0] == 'n' ? PageNetwork : pPage[0] == 's' ? PageSettings : PageFiles;
			CRMSettings::Get ()->SetString ("page", "");
			CRMSettings::Get ()->Save ();
		}
		const char *pOrder = CRMSettings::Get ()->GetString ("order", "az");
		for (unsigned i = 0; i < OrderCount; i++)
		{
			if (strcmp (pOrder, s_OrderKeys[i]) == 0)
			{
				m_Order = (TOrder) i;
			}
		}
		CRMCatalog::Recover ();		// what a cut install left in APPS/
		Scan ();
		if (m_Model.nApps == 0 && m_nPage == PageApps)	// a card with no apps (a new one): CATALOG first, at boot only
		{
			m_nPage = PageCatalog;
			m_bCatPickNew = TRUE;		// and the first app to install selected, once the catalog is read
		}
		m_NetHost.LoadKnown ();
	}
	else
	{
		SetMessage ("No SD card: no apps");
	}
	StartLink ();
	CRMBoot::HDMIPort (&m_Input, &m_Apps, "Launcher");	// a Pi 4's display on HDMI1: the notice instead (rmboot)

	m_pFrameBuffer->SetVirtualOffset (0, 0);
	CRMVideo::WaitForVerticalSync (m_pFrameBuffer);
	m_nLastVSync = CTimer::GetClockTicks64 ();

	for (;;)
	{
		m_Input.Update ();
		const boolean bExitGesture = m_Input.ExitRequested ();	// leaves INPUT's ASSIGN or TEST; nothing elsewhere
		if (bExitGesture && m_nPage == PageInput && m_InState.View != RMInputMain)
		{
			m_InHost.Close (&m_InState);
			m_bDirty = TRUE;
		}

		if (m_bSaveSettings)
		{
			CRMSettings::Get ()->Save ();
			m_bSaveSettings = FALSE;
		}
		if (m_nBandRequest != 0)
		{
			CRMSettings::Get ()->SetString ("wifi_band", m_nBandRequest == 1 ? "2.4" : "");
			CRMSettings::Get ()->Save ();
			CRMNet::ApplyBand ();
			m_nBandRequest = 0;
		}
		if (m_bRescan || g_Files.bRescan)
		{
			g_Files.bRescan = FALSE;
			Scan ();
			m_bRescan = FALSE;
			m_bDirty = TRUE;
		}
		if (m_nPage == PageNetwork && g_Files.nChanges != m_nFilesSeen)
		{
			m_nFilesSeen = g_Files.nChanges;	// FILES' jobs on the screen
			m_bDirty = TRUE;
		}

		boolean bLaunch = FALSE;
		boolean bVideoReboot = FALSE;
		for (unsigned nKey; !bLaunch && !bVideoReboot && (nKey = m_Input.GetKey ()) != RMKeyNone; )
		{
			const boolean bMainView =    !(m_nPage == PageInput && m_InState.View != RMInputMain)
						  && !(m_nPage == PageNetwork && m_Netm.View != NetworkMain);

			// rmvideo's question after a switch (the KEEP dialog): Enter keeps the mode, any other key goes back; every
			// key is its while it asks. V and I no longer start a change (SETTINGS' rows)
			if (CRMVideo::Key (nKey, FALSE, &bVideoReboot))
			{
				m_bDirty = TRUE;
				continue;
			}

			// Ctrl+Right, Tab (a pad's RB): the next page, from the pages' main views; Ctrl+Left, Shift+Tab, a pad's LB
			// the previous
			if ((nKey == RMKeyTab || nKey == RMKeyBackTab || nKey == RMKeyCtrlLeft || nKey == RMKeyCtrlRight) && bMainView)
			{
				if (m_nPage == PageSettings)
				{
					ResetChoices ();	// a choice not applied goes back as the selection leaves it
					CancelRestart ();
				}
				m_nCatAsk = 0;		// CATALOG's question, for the row left
				m_nPage = (m_nPage + (nKey == RMKeyTab || nKey == RMKeyCtrlRight ? 1 : PageCount - 1)) % PageCount;
				m_bShowLog = FALSE;
				m_Input.ClearPressed ();	// X or Y pressed elsewhere marks no row
				m_bDirty = TRUE;
				continue;
			}
			switch (m_nPage)
			{
			case PageApps:		bLaunch = KeyApps (nKey);		break;
			case PageCatalog:	KeyCatalog (nKey);			break;
			case PageFiles:		KeyFiles (nKey, &bVideoReboot);		break;
			case PageInput:		KeyInput (nKey);			break;
			case PageNetwork:	KeyNetwork (nKey);			break;
			case PageSettings:	KeySettings (nKey, &bVideoReboot);	break;
			default:						break;	// ABOUT
			}
		}

		if (bLaunch)
		{
			const TLauncherApp &A = m_AppList[m_nSelectedApp];
			CString Error;
			AddRecent (A.pFolder);
			if (m_Apps.SetNext (A.pFolder, &Error))
			{
				m_Message.Format ("Starting %s ...", A.pTitle);
				m_Model.pMessage = m_Message;
				Redraw ();
				WaitFrame ();
				WaitFrame ();
				m_Logger.Write (FromKernel, LogNotice, "launch %s", A.pFolder);
				return ShutdownReboot;
			}
			m_Message.Format ("Cannot start %s: %s", A.pTitle, (const char *) Error);
			m_Model.pMessage = m_Message;
			m_bDirty = TRUE;
		}

		// typed characters: for NETWORK's fields, dropped elsewhere
		for (char ch; (ch = m_Input.GetChar ()) != 0; )
		{
			if (m_nPage == PageNetwork && m_NetHost.IsTyping ())
			{
				m_NetHost.Char (ch);
			}
		}
		m_NetHost.Poll ();			// JOIN's scan, its chip started once the message shows
		TakeNetHost ();
		CatalogPoll ();				// the check at start, a job's end
		if (m_nPage == PageInput)		// ASSIGN's answers, a pad's X or Y, the TESTs live
		{
			const char *pSay = 0;
			if (m_InHost.Frame (&m_InModel, &m_InState, &pSay)) m_bDirty = TRUE;
			if (pSay != 0) SetMessage (pSay);
		}
		if (m_nPage == PageNetwork && (m_bShowLog || !m_Net.IsRunning ()) && m_nFrame % 60 == 0)
		{
			m_bDirty = TRUE;		// the log, or the seconds waiting for an address
		}
		UpdateClock ();

		m_nFrame++;
		// rmvideo's question after a switch, its seconds counting down (the KEEP dialog, over any page); a
		// reboot to show or undo a mode
		if (!bVideoReboot)
		{
			CRMVideo::Poll (&bVideoReboot);
		}
		CString KeepMode, KeepOld;
		unsigned nKeepSeconds = 0, nKeepTotal = 10;
		const boolean bKeep = CRMVideo::GetTrial (&KeepMode, &KeepOld, &nKeepSeconds, &nKeepTotal);
		if (bKeep != m_bKeep || (bKeep && nKeepSeconds != m_nKeepSeconds))
		{
			m_bKeep = bKeep;
			m_KeepMode = KeepMode;
			m_KeepOld = KeepOld;
			m_nKeepSeconds = nKeepSeconds;
			m_nKeepTotal = nKeepTotal;
			m_bDirty = TRUE;
		}
		if (m_nRestartAsk != 0 && CTimer::GetClockTicks64 () >= m_nRestartAsk)
		{
			CancelRestart ();		// SETTINGS' RESTART not confirmed within 5 s
		}
		if (bVideoReboot || m_bSettingsRestart || m_bCatalogRestart)
		{
			Redraw ();
			WaitFrame ();
			m_Logger.Write (FromKernel, LogNotice, bVideoReboot ? "restart (video)" : m_bCatalogRestart ? "restart (a new launcher)"
										   : "restart (SETTINGS)");
			if (m_nPage == PageSettings || m_nPage == PageFiles)
			{
				// back on SETTINGS or FILES, once (the question there)
				CRMSettings::Get ()->SetString ("page", m_nPage == PageFiles ? "files" : "settings");
			}
			CRMClock::LeaveTime ();
			CRMSettings::Get ()->Save ();
			return ShutdownReboot;
		}

		if (m_bDirty)
		{
			m_bDirty = FALSE;
			Redraw ();
		}
		WaitFrame ();
		if (m_NetHost.RestartRequested ())
		{
			for (unsigned i = 0; i < 60; i++)	// a second to read the message
			{
				WaitFrame ();
			}
			m_Logger.Write (FromKernel, LogNotice, "restart (network settings)");
			CRMSettings::Get ()->SetString ("page", "network");	// back on NETWORK, once
			CRMClock::LeaveTime ();
			CRMSettings::Get ()->Save ();
			return ShutdownReboot;
		}
	}

	return ShutdownHalt;
}

void CKernel::SetMessage (const char *pText)
{
	m_Message = pText;
	m_Model.pMessage = m_Netm.pMessage = m_Set.pMessage = pText != 0 ? (const char *) m_Message : 0;
	m_bDirty = TRUE;
}

/* ---------------------------------------------------------------- APPS */

boolean CKernel::KeyApps (unsigned nKey)
{
	const int nRows = LauncherListRows (m_Surface[0], (*s_pFont));
	int nSelected = m_Model.nSelected, nStep = 0;
	switch (nKey)
	{
	case RMKeyUp:		nSelected--;		nStep = -1;	break;
	case RMKeyDown:		nSelected++;		nStep = 1;	break;
	case RMKeyLeft:		// Left and Right page, as a pad's
	case RMKeyPageUp:	nSelected -= nRows;	nStep = -1;	break;
	case RMKeyRight:
	case RMKeyPageDown:	nSelected += nRows;	nStep = 1;	break;
	case RMKeyHome:		nSelected = 0;		nStep = 1;	break;
	case RMKeyEnd:		nSelected = m_Model.nRows - 1;	nStep = -1;	break;
	case 'r':		Scan (); m_bDirty = TRUE;	return FALSE;
	case 'o':
		m_Order = (TOrder) ((m_Order + 1) % OrderCount);
		CRMSettings::Get ()->SetString ("order", s_OrderKeys[m_Order]);
		CRMSettings::Get ()->Save ();
		BuildRows ();
		m_bDirty = TRUE;
		return FALSE;
	case RMKeyEnter:
		return m_Model.nApps > 0 && m_AppList[m_nSelectedApp].nKernelBytes != 0;
	default:
		return FALSE;
	}
	if (m_Model.nRows == 0)
	{
		return FALSE;
	}
	if (nSelected >= m_Model.nRows) nSelected = m_Model.nRows - 1;
	if (nSelected < 0) nSelected = 0;
	// never on a heading: on to the next app in the direction of travel, else back
	while (nSelected >= 0 && nSelected < m_Model.nRows && m_Rows[nSelected].nApp < 0)
	{
		nSelected += nStep;
	}
	if (nSelected < 0 || nSelected >= m_Model.nRows)
	{
		nSelected = m_Model.nSelected;
	}
	if (nSelected != m_Model.nSelected || m_Model.pMessage != 0)
	{
		m_Model.nSelected = nSelected;
		m_nSelectedApp = m_Rows[nSelected].nApp;
		SetMessage (0);
	}

	return FALSE;
}

// Copy a value, turning UTF-8 Latin-1 letters (C2/C3 xx) into the font's Latin-1
static void CopyValue (char *pOut, unsigned nSize, const char *pIn, boolean bAppend)
{
	unsigned n = bAppend ? strlen (pOut) : 0;
	if (bAppend && n > 0 && n < nSize - 1)
	{
		pOut[n++] = ' ';
	}
	for (const u8 *p = (const u8 *) pIn; *p != '\0' && n < nSize - 1; p++)
	{
		if ((p[0] == 0xC2 || p[0] == 0xC3) && (p[1] & 0xC0) == 0x80)
		{
			pOut[n++] = (char) (((p[0] & 0x03) << 6) | (p[1] & 0x3F));
			p++;
		}
		else if (*p < 0x80)
		{
			pOut[n++] = (char) *p;
		}
	}
	pOut[n] = '\0';
}

void CKernel::Scan (void)
{
	unsigned nApps = 0;
	FATFS_DIR Directory;
	FILINFO Info;
	if (f_opendir (&Directory, "SD:/" RMAPPS_FOLDER) == FR_OK)
	{
		while (   nApps < LAUNCHER_MAX_APPS
		       && f_readdir (&Directory, &Info) == FR_OK && Info.fname[0] != '\0')
		{
			if (!(Info.fattrib & AM_DIR) || !CRMApps::ValidName (Info.fname))
			{
				continue;
			}
			TEntry &E = m_Entries[nApps];
			memset (&E, 0, sizeof E);
			strcpy (E.Folder, Info.fname);
			CopyValue (E.Title, sizeof E.Title, Info.fname, FALSE);

			// info.txt: "key value" lines, # comments (the ESP32 version's format)
			CString Path;
			Path.Format ("SD:/" RMAPPS_FOLDER "/%s/info.txt", Info.fname);
			FIL File;
			if (f_open (&File, Path, FA_READ) == FR_OK)
			{
				char Buffer[1024];
				UINT nRead = 0;
				f_read (&File, Buffer, sizeof Buffer - 1, &nRead);
				f_close (&File);
				Buffer[nRead] = '\0';
				char *pSave = 0;
				for (char *pLine = strtok_r (Buffer, "\r\n", &pSave); pLine != 0;
				     pLine = strtok_r (0, "\r\n", &pSave))
				{
					char *pValue = strchr (pLine, ' ');
					if (pLine[0] == '#' || pValue == 0)
					{
						continue;
					}
					*pValue++ = '\0';
					if (strcmp (pLine, "title") == 0)	CopyValue (E.Title, sizeof E.Title, pValue, FALSE);
					else if (strcmp (pLine, "kind") == 0)	CopyValue (E.Kind, sizeof E.Kind, pValue, FALSE);
					else if (strcmp (pLine, "version") == 0) CopyValue (E.Version, sizeof E.Version, pValue, FALSE);
					else if (strcmp (pLine, "text") == 0)	CopyValue (E.Text, sizeof E.Text, pValue, TRUE);
				}
			}

			Path.Format ("SD:/" RMAPPS_FOLDER "/%s/" RMAPPS_KERNEL, Info.fname);
			FILINFO KernelInfo;
			TLauncherApp &A = m_AppList[nApps];
			A.nKernelBytes = f_stat (Path, &KernelInfo) == FR_OK ? KernelInfo.fsize : 0;
			nApps++;
		}
		f_closedir (&Directory);
	}

	// A-Z by title, ignoring case
	for (unsigned i = 1; i < nApps; i++)
	{
		for (unsigned j = i; j > 0; j--)
		{
			const char *a = m_Entries[j - 1].Title, *b = m_Entries[j].Title;
			int nCompare = 0;
			for (; *a != '\0' && nCompare == 0; a++, b++)
			{
				const char x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a;
				const char y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
				nCompare = x - y;
			}
			if (nCompare == 0 && *a == '\0' && *b != '\0')
			{
				nCompare = -1;
			}
			if (nCompare <= 0)
			{
				break;
			}
			TEntry Entry = m_Entries[j];
			m_Entries[j] = m_Entries[j - 1];
			m_Entries[j - 1] = Entry;
			const unsigned nBytes = m_AppList[j].nKernelBytes;
			m_AppList[j].nKernelBytes = m_AppList[j - 1].nKernelBytes;
			m_AppList[j - 1].nKernelBytes = nBytes;
		}
	}
	for (unsigned i = 0; i < nApps; i++)
	{
		TLauncherApp &A = m_AppList[i];
		A.pFolder = m_Entries[i].Folder;
		A.pTitle = m_Entries[i].Title;
		A.pKind = m_Entries[i].Kind;
		A.pVersion = m_Entries[i].Version;
		A.pText = m_Entries[i].Text;
	}

	// the last app: os_prefix (after a rescue) or "# last=" (after exit) in app.txt
	m_Last[0] = '\0';
	FIL File;
	if (f_open (&File, "SD:/app.txt", FA_READ) == FR_OK)
	{
		char Buffer[256];
		UINT nRead = 0;
		f_read (&File, Buffer, sizeof Buffer - 1, &nRead);
		f_close (&File);
		Buffer[nRead] = '\0';
		const char *p = strstr (Buffer, "os_prefix=" RMAPPS_FOLDER "/");
		p = p != 0 ? p + strlen ("os_prefix=" RMAPPS_FOLDER "/") : strstr (Buffer, "# last=");
		if (p != 0 && p[0] == '#')
		{
			p += strlen ("# last=");
		}
		unsigned n = 0;
		while (p != 0 && *p != '\0' && *p != '/' && *p != '\n' && *p != '\r' && n < RMAPPS_NAME_MAX)
		{
			m_Last[n++] = *p++;
		}
		m_Last[n] = '\0';
	}

	m_Model.nApps = nApps;
	m_Model.pLast = m_Last[0] != '\0' ? m_Last : 0;
	m_nSelectedApp = 0;
	boolean bLastHere = FALSE;
	for (unsigned i = 0; i < nApps; i++)
	{
		if (strcmp (m_AppList[i].pFolder, m_Last) == 0)
		{
			m_nSelectedApp = i;		// the cursor starts on the last app
			bLastHere = TRUE;
		}
	}
	if (bLastHere)				// not a deleted one (CATALOG's D): app.txt still names it
	{
		AddRecent (m_Last);		// started from the link, or before the recent starts were kept
	}
	m_Model.nTop = 0;
	BuildRows ();
	m_Logger.Write (FromKernel, LogNotice, "%u apps, last %s", nApps, m_Last[0] ? m_Last : "-");
}

void CKernel::AddRecent (const char *pFolder)
{
	CRMSettings *pSettings = CRMSettings::Get ();
	const char *pRecent = pSettings->GetString ("recent");
	const unsigned nLength = strlen (pFolder);
	if (strncmp (pRecent, pFolder, nLength) == 0 && (pRecent[nLength] == ' ' || pRecent[nLength] == '\0'))
	{
		return;				// first already
	}

	// pFolder, then the others without it, up to LAUNCHER_RECENT
	char Recent[RMSETTINGS_VALUE_MAX + 1];
	strcpy (Recent, pFolder);
	unsigned nCount = 1;
	char Copy[RMSETTINGS_VALUE_MAX + 1];
	strcpy (Copy, pRecent);
	char *pSave = 0;
	for (char *p = strtok_r (Copy, " ", &pSave); p != 0 && nCount < LAUNCHER_RECENT; p = strtok_r (0, " ", &pSave))
	{
		if (strcmp (p, pFolder) != 0 && strlen (Recent) + 1 + strlen (p) <= RMSETTINGS_VALUE_MAX)
		{
			strcat (Recent, " ");
			strcat (Recent, p);
			nCount++;
		}
	}
	pSettings->SetString ("recent", Recent);
	pSettings->Save ();
}

void CKernel::RemoveRecent (const char *pFolder)
{
	CRMSettings *pSettings = CRMSettings::Get ();
	char Copy[RMSETTINGS_VALUE_MAX + 1], Recent[RMSETTINGS_VALUE_MAX + 1];
	snprintf (Copy, sizeof Copy, "%s", pSettings->GetString ("recent"));
	Recent[0] = '\0';
	boolean bFound = FALSE;
	char *pSave = 0;
	for (char *p = strtok_r (Copy, " ", &pSave); p != 0; p = strtok_r (0, " ", &pSave))
	{
		if (strcmp (p, pFolder) == 0)
		{
			bFound = TRUE;
			continue;
		}
		if (Recent[0] != '\0')
		{
			strcat (Recent, " ");
		}
		strcat (Recent, p);		// the others, in order: never longer than the copy
	}
	if (bFound)
	{
		pSettings->SetString ("recent", Recent);
		pSettings->Save ();
	}
}

void CKernel::BuildRows (void)
{
	const int nApps = m_Model.nApps;
	int n = 0;
	switch (m_Order)
	{
	case OrderAZ:
		for (int i = 0; i < nApps; i++)
		{
			m_Rows[n++] = {i, 0};
		}
		break;

	case OrderKind:
	{
		static const char *const Kinds[][2] =
		{
			{"game", "GAMES"}, {"system", "SYSTEMS"}, {"tool", "TOOLS"}, {"", "OTHER"},
		};
		for (const auto &K : Kinds)
		{
			boolean bHeading = FALSE;
			for (int i = 0; i < nApps; i++)
			{
				const char *pKind = m_AppList[i].pKind;
				const boolean bOther = strcmp (pKind, "game") != 0 && strcmp (pKind, "system") != 0
						       && strcmp (pKind, "tool") != 0;
				if (K[0][0] != '\0' ? strcmp (pKind, K[0]) != 0 : !bOther)
				{
					continue;
				}
				if (!bHeading)
				{
					m_Rows[n++] = {-1, K[1]};
					bHeading = TRUE;
				}
				m_Rows[n++] = {i, 0};
			}
		}
		break;
	}

	case OrderRecent:
	{
		// the recent starts first, then the rest A-Z
		boolean bTaken[LAUNCHER_MAX_APPS] = {FALSE};
		char Copy[RMSETTINGS_VALUE_MAX + 1];
		strcpy (Copy, CRMSettings::Get ()->GetString ("recent"));
		char *pSave = 0;
		for (char *p = strtok_r (Copy, " ", &pSave); p != 0; p = strtok_r (0, " ", &pSave))
		{
			for (int i = 0; i < nApps; i++)
			{
				if (!bTaken[i] && strcmp (m_AppList[i].pFolder, p) == 0)
				{
					m_Rows[n++] = {i, 0};
					bTaken[i] = TRUE;
				}
			}
		}
		for (int i = 0; i < nApps; i++)
		{
			if (!bTaken[i])
			{
				m_Rows[n++] = {i, 0};
			}
		}
		break;
	}

	default:
		break;
	}

	m_Model.nRows = n;
	m_Model.pOrder = s_OrderLabels[m_Order];
	m_Model.nSelected = 0;
	for (int r = 0; r < n; r++)
	{
		if (m_Rows[r].nApp == m_nSelectedApp)
		{
			m_Model.nSelected = r;
		}
	}
	if (n > 0 && m_Rows[m_Model.nSelected].nApp < 0)
	{
		m_Model.nSelected++;			// past a heading (the list has an app after each)
		m_nSelectedApp = m_Rows[m_Model.nSelected].nApp;
	}
}

/* ---------------------------------------------------------------- INPUT (rminputui's section) */

void CKernel::KeyInput (unsigned nKey)
{
	const TRMInputAction A = RMInputKey (m_InModel, &m_InState, nKey);
	if (A.Kind == RMInputActUnhandled)
	{
		return;				// the main view's Esc: nowhere above the launcher
	}
	if (A.Kind == RMInputActNone && m_InState.View != RMInputMain && m_InState.View != RMInputAssign)
	{
		return;				// a TEST's key: the TEST redraws itself, spaced (m_InHost.Frame)
	}
	const char *pSay = A.Kind == RMInputActNone || A.Kind == RMInputActApp ? 0 : m_InHost.Apply (A, &m_InModel, &m_InState);
	SetMessage (pSay);
	m_bDirty = TRUE;
}

/* ---------------------------------------------------------------- FILES */

// File Commander's host in the launcher (components/filecmd, as emu_files.cpp's in the emulators): F10, the menu's Exit,
// a pad's Home held 2 s and Select + Start held come back to FILES; a video mode that needs a boot restarts on FILES
class CLauncherFilesHost : public CFMHost
{
public:
	CLauncherFilesHost (CRMInput *pInput)	: CFMHost (pInput) {}
	void Leave (void) override		{ fm_leave (); }
	void ExitGesture (void) override	{ fm_leave (); }	// in the launcher: there is no launcher to go to
	void VideoReboot (void) override	{ s_pKernel->FilesVideoReboot (); }
};

void CKernel::KeyFiles (unsigned nKey, boolean *pbReboot)
{
	(void) pbReboot;
	if (nKey != RMKeyEnter)
	{
		return;
	}
	if (m_NetHost.IsFilesOn ())	// the file server and File Commander never write the card at once
	{
		m_NetHost.FilesOff ();
		m_Logger.Write (FromKernel, LogNotice, "the file server off: File Commander opens");
	}
	static CLauncherFilesHost *s_pHost = 0;
	const TRMSurface &F = m_Frame[m_nShown];
	if (s_pHost == 0)
	{
		// this boot's output and File Commander's text size on it (F11, saved), the look's metal
		// palette: as emu_files.cpp (the launcher draws no 1080p)
		TFMScreenSetup Setup = {FMOutput720, false, false, false};
		if (CRMVideo::IsTVFrame ())	// composite, or HDMI 480p or 576p: the TV's frame
		{
			Setup.Output = FMOutputComposite;
			Setup.bPAL = CRMVideo::GetDisplayHz () == 50;
			Setup.bInterlaced = CRMVideo::IsTVFullLines ();
			Setup.bHDMI = CRMVideo::GetOutput () != RMVideoComposite;
		}
		FMScreenSetLook (1);
		FMScreenSetup (Setup, 0);
		FMScreenSetup (Setup, fmp_load_u8 (FMScreenModeKey (), 0));
		int nWidth, nHeight;
		FMScreenFrameSize (&nWidth, &nHeight);
		if (nWidth != F.nWidth || nHeight != F.nHeight)
		{
			m_Logger.Write (FromKernel, LogError, "File Commander wants %dx%d, the frame is %dx%d", nWidth, nHeight,
					F.nWidth, F.nHeight);
			SetMessage ("File Commander can't open on this screen.");
			return;
		}
		s_pHost = new CLauncherFilesHost (&m_Input);
		if (m_pLink != 0)
		{
			s_pHost->Register (m_pLink);		// the link's `fm`
		}
	}
	RMFill (F, 0, 0, F.nWidth, F.nHeight, 0xFF000000U);
	m_pFrameBuffer->SetVirtualOffset (0, m_nShown * m_nScreenHeight);
	s_pHost->SetFrame (F);
	s_pHost->SetCard (m_Files.IsMounted ());
	if (m_pLink != 0)
	{
		m_pLink->SetDeadline (0);			// no frames meanwhile: the link's turns are File Commander's waits
	}
	m_Input.SetPadKeys (FALSE);
	m_Logger.Write (FromKernel, LogNotice, "File Commander: open");
	s_pHost->Run ();
	m_Input.SetPadKeys (TRUE);			// the launcher's again: what is held now makes no key
	m_Logger.Write (FromKernel, LogNotice, "File Commander: closed");
	m_bRescan = TRUE;				// APPS read again (folders copied or deleted in APPS/)
	m_bDirty = TRUE;
	m_nLastVSync = CTimer::GetClockTicks64 ();
}

// File Commander's F12 chose a mode that needs a boot (the card's, as SETTINGS' VIDEO): back on FILES, the question there
void CKernel::FilesVideoReboot (void)
{
	m_Logger.Write (FromKernel, LogNotice, "restart (video, from File Commander)");
	CRMSettings::Get ()->SetString ("page", "files");
	CRMClock::LeaveTime ();
	CRMSettings::Get ()->Save ();
	reboot ();
}

/* ---------------------------------------------------------------- NETWORK */

// NETWORK's keys: L (the log instead of the page) the launcher's, the rest rmnetui_pi's
void CKernel::KeyNetwork (unsigned nKey)
{
	if (nKey == 'l' && m_Netm.View == NetworkMain)
	{
		m_bShowLog = !m_bShowLog;
		m_bDirty = TRUE;
		return;
	}
	m_NetHost.Key (nKey);
	TakeNetHost ();
}

// What rmnetui_pi said, and whether to redraw
void CKernel::TakeNetHost (void)
{
	if (m_NetHost.TakeDirty ())
	{
		m_bDirty = TRUE;
	}
	const char *pMessage;
	if (m_NetHost.TakeMessage (&pMessage))
	{
		SetMessage (pMessage);
	}
}

/* ---------------------------------------------------------------- frames */

/* ---------------------------------------------------------------- SETTINGS */

// As the emulators' SETTINGS: VIDEO and OUTPUT
// chosen in their rows with Left and Right, the mode or output shown in the note, Enter applies it (rmvideo: a reboot,
// but within composite's 60 Hz family; then its question, the KEEP dialog), the choice put back when the selection
// leaves the row; the launcher's modes are the card's, every app's without its own. KEYBOARD and CLOCK ZONE change at
// once (saved); RESTART asks once more.
static const struct { const char *pName; unsigned nLines, nHz; } s_HDMIModes[] =
{
	{"HDMI 720p60", 720, 60}, {"HDMI 720p50", 720, 50}, {"HDMI 480p60", 480, 60}, {"HDMI 576p50", 576, 50}
};
static const int HDMIModes = (int) (sizeof s_HDMIModes / sizeof s_HDMIModes[0]);

// KEYBOARD moved to INPUT; the CRT rows on composite only
enum { SetOutput, SetVideo, SetCRTH, SetCRTV, SetZone, SetRestart, SetRows };
#define RESTART_ASK_US		5000000
#define RESTART_QUESTION	"Enter again: restart. Other key: no"

static const char *OutputLabel (TRMVideoOutput Output)
{
	return Output == RMVideoComposite ? "COMPOSITE" : Output == RMVideoHDMI ? "HDMI" : "AUTO";
}

static unsigned HDMICurrent (void)
{
	for (int i = 0; i < HDMIModes; i++)
	{
		if (s_HDMIModes[i].nLines == CRMVideo::GetHDMILines () && s_HDMIModes[i].nHz == CRMVideo::GetDisplayHz ())
		{
			return (unsigned) i;
		}
	}
	return 0;
}

static unsigned NextHDMIMode (unsigned nFrom, int nDelta)	// among those offered
{
	int i = (int) nFrom;
	for (int n = 0; n < HDMIModes; n++)
	{
		i = (i + (nDelta < 0 ? HDMIModes - 1 : 1)) % HDMIModes;
		if (CRMVideo::IsHDMIModeOffered (s_HDMIModes[i].nLines, s_HDMIModes[i].nHz))
		{
			return (unsigned) i;
		}
	}
	return nFrom;
}

static unsigned ZoneIndex (void)
{
	const char *pKey = CRMSettings::Get ()->GetString ("zone", "madrid");
	for (unsigned i = 0; i < g_nRMZones; i++)
	{
		if (strcmp (g_RMZones[i].pKey, pKey) == 0)
		{
			return i;
		}
	}
	return 0;
}

void CKernel::ResetChoices (void)
{
	m_nVideoPending = HDMICurrent ();
	m_StandardPending = CRMVideo::GetShownStandard ();
	m_bInterlacedPending = CRMVideo::IsShownInterlaced ();
	m_OutputPending = CRMVideo::GetSetting ();
}

boolean CKernel::VideoChosen (void) const
{
	if (CRMVideo::GetOutput () == RMVideoComposite)
	{
		return    m_StandardPending != CRMVideo::GetShownStandard ()
		       || m_bInterlacedPending != CRMVideo::IsShownInterlaced ();
	}
	return m_nVideoPending != HDMICurrent ();
}

void CKernel::CancelRestart (void)
{
	if (m_nRestartAsk != 0)
	{
		m_nRestartAsk = 0;
		m_bDirty = TRUE;
	}
}

void CKernel::FillSettings (void)
{
	const boolean bComposite = CRMVideo::GetOutput () == RMVideoComposite;
	for (int i = 0; i < SetRows; i++)
	{
		m_SetAsk[i] = 0;
	}
	// OUTPUT: AUTO, HDMI or COMPOSITE (not on a Pi 400)
	const TRMVideoOutput Set = CRMVideo::GetSetting ();
	m_SetValue[SetOutput] = OutputLabel (m_OutputPending);
	if (m_OutputPending != Set)
	{
		m_SetNote[SetOutput].Format ("now %s%s", OutputLabel (Set),
					     Set != RMVideoAuto ? "" : bComposite ? ": composite" : ": HDMI");
		m_SetAsk[SetOutput] =   CRMVideo::OutputGiven (m_OutputPending) != CRMVideo::GetOutput ()
				      ? "ENTER: switch and restart" : "ENTER: switch";
	}
	else if (Set == RMVideoAuto)
	{
		m_SetNote[SetOutput] = bComposite ? "composite now" : "HDMI now";
	}
	else
	{
		m_SetNote[SetOutput] = Set == RMVideoComposite ? "always composite" : "always HDMI";
	}
	// VIDEO: this output's modes, the one chosen in the row, what shows in its note while they differ
	CString Now;
	if (bComposite)
	{
		CRMVideo::DescribeStandard (m_StandardPending, m_bInterlacedPending, &m_SetValue[SetVideo]);
		CRMVideo::DescribeStandard (CRMVideo::GetShownStandard (), CRMVideo::IsShownInterlaced (), &Now);
	}
	else
	{
		m_SetValue[SetVideo] = s_HDMIModes[m_nVideoPending].pName;
		Now = s_HDMIModes[HDMICurrent ()].pName;
	}
	if (VideoChosen ())
	{
		m_SetNote[SetVideo].Format ("now %s", (const char *) Now);
		m_SetAsk[SetVideo] =   bComposite && CRMVideo::SwitchesAtOnce (m_StandardPending, m_bInterlacedPending)
				     ? "ENTER: switch" : "ENTER: switch and restart";
	}
	else
	{
		m_SetNote[SetVideo] = "";
	}
	// CLOCK ZONE: the city, its offsets in the note without the zones' names ("Madrid: CET, UTC+1; summer CEST, UTC+2"
	// gives "UTC+1, summer UTC+2")
	const char *pLabel = g_RMZones[ZoneIndex ()].pLabel, *pColon = strchr (pLabel, ':');
	m_SetValue[SetZone] = pLabel;
	m_SetNote[SetZone] = "";
	if (pColon != 0)
	{
		for (const char *p = pColon + 2; *p != '\0'; )
		{
			const char *pEnd = strchr (p, ';');
			const size_t nPart = pEnd != 0 ? (size_t) (pEnd - p) : strlen (p);
			char Part[48];
			const size_t nCopy = nPart < sizeof Part ? nPart : sizeof Part - 1;
			memcpy (Part, p, nCopy);
			Part[nCopy] = '\0';
			const char *pComma = strstr (Part, ", ");
			if (m_SetNote[SetZone].GetLength () > 0) m_SetNote[SetZone].Append (", ");
			if (strncmp (Part, "summer ", 7) == 0) m_SetNote[SetZone].Append ("summer ");
			m_SetNote[SetZone].Append (pComma != 0 ? pComma + 2 : Part);
			p += nPart;
			while (*p == ';' || *p == ' ') p++;
		}
		char City[32];
		const size_t n = (size_t) (pColon - pLabel) < sizeof City ? (size_t) (pColon - pLabel) : sizeof City - 1;
		memcpy (City, pLabel, n);
		City[n] = '\0';
		m_SetValue[SetZone] = City;
	}
	// RESTART: Enter, then Enter again within 5 s (the emulators' row)
	m_SetValue[SetRestart] = m_nRestartAsk != 0 ? "Enter again to restart" : "the Pi";
	m_SetNote[SetRestart] = m_nRestartAsk != 0 ? "" : "Enter (twice)";
	if (m_nRestartAsk != 0)
	{
		m_SetAsk[SetRestart] = RESTART_QUESTION;
	}
	// CRT H OFFSET, CRT V OFFSET: the picture moved at once, for every app
	for (int i = 0; i < 2; i++)
	{
		const int n = CRMVideo::GetCRTOffset (i == 1);
		static const char *const Where[2][2] = {{"left", "right"}, {"up", "down"}};
		m_SetValue[SetCRTH + i].Format ("%s%d", n > 0 ? "+" : "", n);	// CString has no %+d
		m_SetNote[SetCRTH + i] = "";
		if (n != 0) m_SetNote[SetCRTH + i].Format ("%d %s", n < 0 ? -n : n, Where[i][n > 0 ? 1 : 0]);
	}
	// OUTPUT, once VIDEO
	static const char *const Labels[SetRows] = {"VIDEO OUTPUT", "VIDEO MODE", "CRT H OFFSET", "CRT V OFFSET", "CLOCK ZONE", "RESTART"};
	static const bool bChanges[SetRows] = {true, true, true, true, true, false};
	static const bool bGaps[SetRows] = {false, false, true, false, true, true};
	int nRows = 0;
	for (int i = 0; i < SetRows; i++)
	{
		if ((i == SetCRTH || i == SetCRTV) && !CRMVideo::HasCRTOffset ()) continue;
		m_SetKind[nRows] = i;
		m_SetRows[nRows++] = {Labels[i], m_SetValue[i], ((const char *) m_SetNote[i])[0] != '\0' ? (const char *) m_SetNote[i] : 0,
				      bChanges[i], bGaps[i]};
	}
	m_Set.pRows = m_SetRows;
	m_Set.nRows = nRows;
	m_Set.pAsk = m_SetAsk[m_SetKind[m_Set.nSelected]];
	m_Set.pClock = m_Clock[0] != '\0' ? m_Clock : 0;
	m_Set.pBoard = m_Board;
}

void CKernel::KeySettings (unsigned nKey, boolean *pbReboot)
{
	if (m_Set.nRows == 0)
	{
		FillSettings ();		// a key before the page is first drawn
	}
	const int nFrom = m_Set.nSelected;
	if (m_nRestartAsk != 0 && !(nKey == RMKeyEnter && m_SetKind[nFrom] == SetRestart))
	{
		CancelRestart ();		// anything but Enter on RESTART again says no
	}
	switch (nKey)
	{
	case RMKeyUp:		m_Set.nSelected = nFrom > 0 ? nFrom - 1 : 0;			break;
	case RMKeyDown:		m_Set.nSelected = nFrom + 1 < m_Set.nRows ? nFrom + 1 : nFrom;	break;
	case RMKeyHome:		m_Set.nSelected = 0;						break;
	case RMKeyEnd:		m_Set.nSelected = m_Set.nRows - 1;				break;
	case RMKeyLeft:
	case RMKeyPageUp:	ChangeSetting (-1, pbReboot);					break;
	case RMKeyRight:
	case RMKeyPageDown:	ChangeSetting (1, pbReboot);					break;
	case RMKeyEnter:	ChangeSetting (0, pbReboot);					break;
	default:
		return;
	}
	if (m_Set.nSelected != nFrom)
	{
		ResetChoices ();		// a choice not applied goes back as the selection leaves it
	}
	m_bDirty = TRUE;
}

void CKernel::ChangeSetting (int nDelta, boolean *pbReboot)
{
	const boolean bComposite = CRMVideo::GetOutput () == RMVideoComposite;
	switch (m_SetKind[m_Set.nSelected])
	{
	case SetOutput:
		if (nDelta != 0)
		{
			static const TRMVideoOutput Order[] = {RMVideoAuto, RMVideoHDMI, RMVideoComposite};
			const int n = CRMVideo::HasComposite () ? 3 : 2;
			int i = 0;
			while (i < n && Order[i] != m_OutputPending) i++;
			m_OutputPending = Order[i >= n ? 0 : (i + (nDelta < 0 ? n - 1 : 1)) % n];
		}
		else if (m_OutputPending != CRMVideo::GetSetting ())
		{
			// the setting and video.txt; a restart when this boot's output isn't the one it gives, no question after
			// it (C, H and A at boot are the way back)
			boolean bRestart = FALSE;
			if (!CRMVideo::ChooseOutput (m_OutputPending, &bRestart, "OUTPUT"))
			{
				m_OutputPending = CRMVideo::GetSetting ();
			}
			*pbReboot = bRestart;
		}
		break;

	case SetVideo:
		if (nDelta != 0)
		{
			if (bComposite)
			{
				// composite's four standards, progressive (interlaced through the link's `video`, as the emulators')
				m_StandardPending = CRMVideo::StepStandard (m_StandardPending, nDelta < 0 ? -1 : 1);
				m_bInterlacedPending = FALSE;
			}
			else
			{
				m_nVideoPending = NextHDMIMode (m_nVideoPending, nDelta);
			}
		}
		else if (VideoChosen ())
		{
			if (bComposite)
			{
				CRMVideo::Choose (m_StandardPending, m_bInterlacedPending, pbReboot);	// the card's
			}
			else
			{
				CRMVideo::ChooseHDMI (s_HDMIModes[m_nVideoPending].nHz, pbReboot, s_HDMIModes[m_nVideoPending].nLines);
			}
			ResetChoices ();
		}
		break;

	case SetCRTH:
	case SetCRTV:
		if (nDelta != 0) CRMVideo::StepCRTOffset (m_SetKind[m_Set.nSelected] == SetCRTV, nDelta);
		break;

	case SetZone:
		if (nDelta != 0)
		{
			const unsigned i = (ZoneIndex () + (nDelta < 0 ? g_nRMZones - 1 : 1)) % g_nRMZones;
			CRMSettings::Get ()->SetString ("zone", g_RMZones[i].pKey);
			CRMSettings::Get ()->Save ();
			if (CRMClock::Get () != 0)
			{
				CRMClock::Get ()->SetZone (g_RMZones[i].pKey);
			}
			m_nShownSecond = 0;		// the band's time in the new zone
			UpdateClock ();
		}
		break;

	default:				// RESTART
		if (nDelta == 0)
		{
			if (m_nRestartAsk != 0)
			{
				m_bSettingsRestart = TRUE;
			}
			else
			{
				m_nRestartAsk = CTimer::GetClockTicks64 () + RESTART_ASK_US;
			}
		}
		break;
	}
}

void CKernel::UpdateClock (void)
{
	if (!CRMClock::HasTime ())		// by NTP, or handed over by the app left
	{
		return;
	}
	const unsigned nTime = m_Timer.GetLocalTime ();
	if (nTime == m_nShownSecond)
	{
		return;
	}
	m_nShownSecond = nTime;
	CString HM;
	CRMClock::FormatHM (nTime, &HM);
	if (strcmp (HM, m_Clock) != 0 || m_nPage == PageNetwork)
	{
		strcpy (m_Clock, HM);
		m_Model.pClock = m_Clock;
		m_bDirty = TRUE;		// NETWORK shows the seconds
	}
}

void CKernel::Redraw (void)
{
	const unsigned nBack = 1 - m_nShown;
	CRMVideo::Describe (&m_Video);		// a composite standard may have changed at once (SETTINGS' VIDEO)
	m_Model.pVideo = m_Netm.pVideo = m_Set.pVideo = m_Video;
	switch (m_nPage)
	{
	case PageApps:
	{
		const char *pMessage = m_Model.pMessage;
		if (pMessage == 0 && m_CatNews.GetLength () > 0)
		{
			m_Model.pMessage = m_CatNews;	// the catalog's news in the footer
		}
		LauncherDrawApps (m_Surface[nBack], *s_pFont, m_Model, s_pFont);
		m_Model.pMessage = pMessage;
		break;
	}
	case PageCatalog:
		DrawCatalog (m_Surface[nBack], *s_pFont);
		break;
	case PageAbout:
		DrawAbout (m_Surface[nBack], *s_pFont);
		break;
	case PageFiles:
		m_FilesPage.bServerOn = g_Files.bOpen;
		m_FilesPage.pClock = m_Model.pClock;
		m_FilesPage.pBoard = m_Board;
		m_FilesPage.pVideo = m_Video;
		m_FilesPage.pMessage = m_Model.pMessage;
		LauncherDrawFiles (m_Surface[nBack], *s_pFont, m_FilesPage);
		break;
	case PageInput:
	{
		m_InHost.Fill (&m_InModel, m_InState);
		TLauncherInputFrame Fr;
		Fr.pClock = m_Model.pClock;
		Fr.pBoard = m_Board;
		Fr.pVideo = m_Video;
		Fr.pMessage = m_Model.pMessage;
		LauncherDrawInput (m_Surface[nBack], (*s_pFont), (*s_pFont), m_InModel, &m_InState, Fr);
		break;
	}
	case PageNetwork:
		if (m_bShowLog)
		{
			DrawLog (m_Surface[nBack], FALSE);
			break;
		}
		m_NetHost.Fill ();
		m_Netm.pClock = m_Clock[0] != '\0' ? m_Clock : 0;
		LauncherDrawNetwork (m_Surface[nBack], (*s_pFont), (*s_pFont), m_Netm);
		if (m_Net.IsWiFi () && !m_Net.IsRunning () && m_Netm.View == NetworkMain)
		{
			DrawLogLines (m_Surface[nBack], m_Surface[nBack].nHeight * 440 / 720,
				      m_Surface[nBack].nHeight * 630 / 720);	// why there is no address yet
		}
		break;
	default:
		FillSettings ();
		LauncherDrawSettings (m_Surface[nBack], *s_pFont, m_Set);
		break;
	}
	if (m_bKeep)				// rmvideo's question after a switch, over the page
	{
		RMLookKeep (UiLook (m_Surface[nBack], *s_pFont), m_KeepMode, m_KeepOld, (int) m_nKeepSeconds, (int) m_nKeepTotal);
	}
	UiExtendMargins (m_Full[nBack], m_nMarginX, m_nMarginY);	// the bands to the picture's edges
	if (m_nRowsEach != 0)
	{
		RMPresent (m_Full[nBack], m_Frame[nBack], m_nRowsEach);	// composite: into the frame
	}
	m_pFrameBuffer->SetVirtualOffset (0, nBack * m_nScreenHeight);	// takes effect at the vertical sync
	m_nShown = nBack;
}

void CKernel::WaitFrame (void)
{
	if (m_pLink != 0)
	{
		m_pLink->SetDeadline (m_nLastVSync + m_nPeriodUs - 3000);
	}
	while (CTimer::GetClockTicks64 () - m_nLastVSync + 3000 < m_nPeriodUs)
	{
		m_Scheduler.Yield ();
	}
	CRMVideo::WaitForVerticalSync (m_pFrameBuffer);
	m_nLastVSync = CTimer::GetClockTicks64 ();
}

/* ---------------------------------------------------------------- the link */

void CKernel::StartLink (void)
{
	if (!m_Net.Initialize ())		// after the card: Wi-Fi reads its firmware and networks there
	{
		m_Logger.Write (FromKernel, LogError, "the network did not start");
		return;
	}

	m_pLink = new CRMLink (m_Net.GetNet (), "launcher", RM_BUILD);
	m_pLink->Register ("state", CmdState, this, "the page, its view, the apps' order and selection, last, message");
	m_pLink->Register ("rescan", CmdRescan, this, "read APPS/ and app.txt again");
	m_pLink->Register ("wifi", CmdWiFi, this, "Wi-Fi: on or the cable, joining, connected, saved, the last scan");
	m_pLink->Register ("wifictl", CmdWiFiCtl, this, "wifictl <words>: a command to the Wi-Fi driver (debug 1, escan 5...)");
	m_pLink->Register ("wifiband", CmdWiFiBand, this, "wifiband 2.4|any: join on 2.4 GHz only, or any band (saved networks rewritten)");
	m_pLink->Register ("wifiip", CmdWiFiIP, this, "wifiip <address> <gateway> [dns] | dhcp: Wi-Fi's address (at the next start)");
	m_Input.Register (m_pLink);
	if (m_Files.IsMounted ())
	{
		m_Files.Register (m_pLink);
		m_Apps.Register (m_pLink);
		CRMVideo::Register (m_pLink);
	}
	m_pLink->Event ("boot", "app=launcher ver=%s apps=%u", RM_BUILD, m_Model.nApps);
	CatalogStartUp ();			// the catalog, checked once the network is up
}

boolean CKernel::CmdState (int argc, char **argv, CString *pReply, void *pParam)
{
	CKernel *pThis = (CKernel *) pParam;
	static const char *const Pages[] = {"apps", "catalog", "files", "controllers", "network", "settings", "about"};
	static_assert (sizeof Pages / sizeof Pages[0] == PageCount, "a name for every page");
	static const char *const InViews[] = {"main", "assign", "test", "keytest", "mousetest", "remapchoose", "remap",
					      "remaplist"};
	static const char *const NetViews[] = {"main", "zone", "files", "join", "text", "forget"};
	static_assert (sizeof NetViews / sizeof NetViews[0] == NetworkForget + 1, "a name for every view");
	static_assert (sizeof InViews / sizeof InViews[0] == RMInputRemapList + 1, "a name for every view");
	const TLauncherModel &M = pThis->m_Model;
	pReply->Format ("page=%s view=%s apps=%d order=%s selected=%s top=%d last=%s rows=%d assigning=%d",
			Pages[pThis->m_nPage],
			pThis->m_nPage == PageInput ? InViews[pThis->m_InState.View] : pThis->m_nPage == PageNetwork ? NetViews[pThis->m_Netm.View]
			: pThis->m_nPage == PageSettings ? pThis->m_SetRows[pThis->m_Set.nSelected].pLabel
			: pThis->m_nPage == PageFiles || pThis->m_nPage == PageAbout ? "main" : "list",
			M.nApps, s_OrderKeys[pThis->m_Order], M.nApps > 0 ? M.pApps[pThis->m_nSelectedApp].pFolder : "-",
			M.nTop, M.pLast != 0 ? M.pLast : "-", LauncherListRows (pThis->m_Surface[0], (*s_pFont)),
			pThis->m_InModel.nAssigning);
	if (M.pMessage != 0)
	{
		pReply->Append (" message=");
		CString Message (M.pMessage);
		Message.Replace (" ", "_");
		pReply->Append (Message);
	}

	return TRUE;
}

boolean CKernel::CmdWiFi (int argc, char **argv, CString *pReply, void *pParam)
{
	CKernel *pThis = (CKernel *) pParam;
	CRMNet &N = pThis->m_Net;
	unsigned nMessages, nBSS, nShort, nVersion, nHidden;
	N.GetScanStats (&nMessages, &nBSS, &nShort, &nVersion, &nHidden);
	pReply->Format ("board_wifi=%d via=%s joining=%d connected=%d saved=%u chip=%d scanning=%d found=%u "
			"scan_messages=%u scan_bss=%u scan_short=%u scan_bad=%u scan_hidden=%u",
			CRMNet::BoardHasWiFi () ? 1 : 0, N.IsWiFi () ? "wifi" : "cable", N.IsJoining () ? 1 : 0,
			N.IsWiFiConnected () ? 1 : 0, pThis->m_NetHost.GetKnownCount (), N.IsChipStarted () ? 1 : 0,
			pThis->m_NetHost.IsScanning () ? 1 : 0, pThis->m_NetHost.GetScanCount (), nMessages, nBSS, nShort, nVersion, nHidden);

	return TRUE;
}

boolean CKernel::CmdWiFiBand (int argc, char **argv, CString *pReply, void *pParam)
{
	CKernel *pThis = (CKernel *) pParam;
	if (argc < 2 || (strcmp (argv[1], "2.4") != 0 && strcmp (argv[1], "any") != 0))
	{
		*pReply = "usage: wifiband 2.4|any";
		return FALSE;
	}
	pThis->m_nBandRequest = strcmp (argv[1], "2.4") == 0 ? 1 : 2;	// the card's files: the main loop
	while (pThis->m_nBandRequest != 0)
	{
		pThis->m_Scheduler.Yield ();
	}
	pReply->Format ("wifi_band=%s; restart to use it", argv[1]);

	return TRUE;
}

boolean CKernel::CmdWiFiIP (int argc, char **argv, CString *pReply, void *pParam)
{
	CKernel *pThis = (CKernel *) pParam;
	u8 IP[4];
	CRMSettings *pSettings = CRMSettings::Get ();
	if (argc == 2 && strcmp (argv[1], "dhcp") == 0)
	{
		pSettings->SetString ("wifi_ip", "");
		pSettings->SetString ("wifi_gw", "");
		pSettings->SetString ("wifi_dns", "");
	}
	else if (   argc >= 3 && CRMNet::ParseIP (argv[1], IP) && CRMNet::ParseIP (argv[2], IP)
		 && (argc < 4 || CRMNet::ParseIP (argv[3], IP)))
	{
		pSettings->SetString ("wifi_ip", argv[1]);
		pSettings->SetString ("wifi_gw", argv[2]);
		pSettings->SetString ("wifi_dns", argc >= 4 ? argv[3] : "");
	}
	else
	{
		*pReply = "usage: wifiip <address> <gateway> [dns] | dhcp";
		return FALSE;
	}
	pThis->m_bSaveSettings = TRUE;			// the card: the main loop
	while (pThis->m_bSaveSettings)
	{
		pThis->m_Scheduler.Yield ();
	}
	pReply->Format ("wifi_ip=%s; at the next start", pSettings->GetString ("wifi_ip", "dhcp"));

	return TRUE;
}

boolean CKernel::CmdWiFiCtl (int argc, char **argv, CString *pReply, void *pParam)
{
	CKernel *pThis = (CKernel *) pParam;
	CString Command;
	for (int i = 1; i < argc; i++)
	{
		if (i > 1) Command.Append (" ");
		Command.Append (argv[i]);
	}
	const boolean bOK = argc >= 2 && pThis->m_Net.Control (Command);
	pReply->Format ("%s", bOK ? "sent" : "failed");

	return bOK;
}

boolean CKernel::CmdRescan (int argc, char **argv, CString *pReply, void *pParam)
{
	// Scan reads the card, whose every call lets the main loop run (circle-notes.md): the main loop
	// does it, between frames
	CKernel *pThis = (CKernel *) pParam;
	pThis->m_bRescan = TRUE;
	while (pThis->m_bRescan)
	{
		pThis->m_Scheduler.Yield ();
	}
	pReply->Format ("apps=%d", pThis->m_Model.nApps);

	return TRUE;
}
