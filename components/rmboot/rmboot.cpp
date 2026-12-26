// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// rmboot: the boot's keys, the Pi 4 family's auto rule and the HDMI1 notice. See rmboot.h. The keys and the notice
// follow emu_platform's BootKeys and WrongHDMIPort (emu_kernel.cpp), without its "stay" keys.
#include "rmboot.h"
#include "rmbootdraw.h"

#include <circle/bcmframebuffer.h>
#include <circle/bcmpropertytags.h>
#include <circle/logger.h>
#include <circle/machineinfo.h>
#include <circle/sched/scheduler.h>
#include <circle/startup.h>
#include <circle/string.h>
#include <circle/timer.h>
#include <circle/util.h>

#include "rmapps.h"
#include "rmclock.h"
#include "rmfan.h"
#include "rminput.h"
#include "rmvideo.h"

static const char From[] = "rmboot";

unsigned CRMBoot::s_nDisplayW = 0;
unsigned CRMBoot::s_nDisplayH = 0;

static void Sleep (unsigned nMs)	// the link and USB meanwhile, when the scheduler runs
{
	if (CScheduler::IsActive ())
	{
		CScheduler::Get ()->MsSleep (nMs);
	}
	else
	{
		CTimer::SimpleMsDelay (nMs);
	}
}

void CRMBoot::Keys (CRMInput *pInput, CRMApps *pApps)
{
	CRMFan::Start ();			// the Pi 5's fan

	// HDMIPort's frame: the display's size while no framebuffer has set one (HDMI1 gets the firmware's mode for the
	// display, 1080p60 on a capture card)
	if (CRMVideo::GetHDMIPort () == 1)
	{
		CBcmPropertyTags Tags;
		TPropertyTagDisplayDimensions Dimensions;
		if (Tags.GetTag (PROPTAG_GET_DISPLAY_DIMENSIONS, &Dimensions, sizeof Dimensions))
		{
			s_nDisplayW = Dimensions.nWidth;
			s_nDisplayH = Dimensions.nHeight;
		}
	}

	// C, H or A held or pressed, until 1.5 s after the first keyboard is found (2 s without one); the keyboard's first
	// report and the key's time logged (a receiver sends an empty report first, so a key held through the power
	// cycle isn't seen: tap it while the app starts)
	boolean bVideoKey = FALSE;
	TRMVideoOutput VideoKey = RMVideoAuto;
	const u64 nKeysStart = CTimer::GetClockTicks64 ();
	u64 nKeyboardAt = 0, nReportAt = 0, nVideoKeyAt = 0;
	unsigned nFirstUsage = 0;
	u64 nFirstUsageAt = 0;
	for (;;)
	{
		const u64 nNow = CTimer::GetClockTicks64 ();
		if (bVideoKey || nNow > (nKeyboardAt != 0 ? nKeyboardAt + 1500000 : nKeysStart + 2000000))
		{
			break;
		}
		pInput->Update ();
		if (nKeyboardAt == 0 && pInput->GetKeyboards () > 0)
		{
			nKeyboardAt = nNow;
		}
		for (unsigned k = 0; k < RMINPUT_MAX_KEYBOARDS && nReportAt == 0; k++)
		{
			TRMKeyboardState State;
			if (pInput->GetKeyboardState (k, &State) && State.nReports > 0)
			{
				nReportAt = nNow;
			}
		}
		u8 Held[32], Pressed[32];
		pInput->GetKeyUsages (Held, Pressed);
		for (unsigned u = 0x04; u < 0xE0 && nFirstUsage == 0; u++)
		{
			if ((Held[u / 8] | Pressed[u / 8]) & (1 << (u % 8)))
			{
				nFirstUsage = u;
				nFirstUsageAt = nNow;
			}
		}
		static const struct { unsigned nUsage; TRMVideoOutput Output; } VideoKeys[] =	// HID keyboard usages
			{{0x06, RMVideoComposite}, {0x0B, RMVideoHDMI}, {0x04, RMVideoAuto}};		// C, H, A
		for (const auto &K : VideoKeys)
		{
			if (!bVideoKey && ((Held[K.nUsage / 8] | Pressed[K.nUsage / 8]) & (1 << (K.nUsage % 8))))
			{
				bVideoKey = TRUE;
				VideoKey = K.Output;
				nVideoKeyAt = nNow;
			}
		}
		Sleep (10);
	}
	#define KEYS_MS(t)	((t) != 0 ? (int) (((t) - nKeysStart) / 1000) : -1)
	CLogger::Get ()->Write (From, LogNotice, "boot keys (ms from %u, -1 none): keyboard %d, first report %d, first key 0x%02x at %d, %s at %d",
				(unsigned) (nKeysStart / 1000), KEYS_MS (nKeyboardAt), KEYS_MS (nReportAt), nFirstUsage,
				KEYS_MS (nFirstUsageAt), bVideoKey ? CRMVideo::OutputName (VideoKey) : "no video key",
				KEYS_MS (nVideoKeyAt));
	#undef KEYS_MS
	if (bVideoKey)
	{
		while (pInput->GetKey () != RMKeyNone)		// the tap typed nothing into the app
		{
		}
		if (CRMVideo::BootKey (VideoKey))
		{
			CLogger::Get ()->Write (From, LogNotice, "restart (a video key at boot)");
			Restart (pApps);
		}
	}
	// the Pi 4 family on auto: composite when no HDMI display answers, HDMI when one does
	if (!bVideoKey && CRMVideo::AutoSwitch ())
	{
		CLogger::Get ()->Write (From, LogNotice, "restart (auto: the other output)");
		Restart (pApps);
	}
}

void CRMBoot::HDMIPort (CRMInput *pInput, CRMApps *pApps, const char *pTitle)
{
	if (CRMVideo::GetHDMIPort () != 1)
	{
		return;
	}
	CLogger::Get ()->Write (From, LogWarning, "the display is on HDMI1: the notice, not the app");

	// a frame of its own at the display's size (crisp text; the app's frame is left behind, as the restart follows)
	unsigned nWidth = s_nDisplayW, nHeight = s_nDisplayH;
	if (nWidth < 640 || nWidth > 1920 || nHeight < 480 || nHeight > 1080)
	{
		nWidth = 1280;
		nHeight = 720;
	}
	CRMFrameBuffer *pFrameBuffer = new CRMFrameBuffer (nWidth, nHeight, 32, nWidth, 2 * nHeight);
	if (pFrameBuffer == 0 || !pFrameBuffer->Initialize ())
	{
		CLogger::Get ()->Write (From, LogError, "the notice's framebuffer %ux%u failed: the app goes on", nWidth, nHeight);
		return;
	}
	const int nPitch = (int) (pFrameBuffer->GetPitch () / 4);
	uint32_t *pBase = (uint32_t *) (uintptr) pFrameBuffer->GetBuffer ();
	TRMSurface Page[2];
	for (unsigned i = 0; i < 2; i++)
	{
		Page[i] = {pBase + (uintptr) i * nHeight * nPitch, (int) nWidth, (int) nHeight, nPitch};
	}

	const TMachineModel Model = CMachineInfo::Get ()->GetMachineModel ();
	CString Board (CMachineInfo::Get ()->GetMachineName ());
	Board.Replace ("Raspberry ", "");
	CString Right, Build;
	if (strcmp (CRMApps::Slot (), "root") != 0)
	{
		Right.Format ("APPS/%s/  %s", CRMApps::Slot (), (const char *) Board);
	}
	else
	{
		Right = Board;
	}
	Build.Format ("build %s", RM_BUILD);
	TRMBootNotice N;
	N.pTitle = pTitle;
	N.pRight = Right;
	N.pHeading = "CONNECT TO HDMI0";
	N.pLine = "";
	N.pStep =   Model == MachineModel400 ? "HDMI0 is the port next to the card."
		  : Model == MachineModel4B ? "HDMI0 is the port next to the power socket."
		  : "HDMI0 is the other port.";
	N.pDetail = "Any key to restart.";
	N.pBuild = Build;
	const TRMFont &Font = RMBootFont ((int) nHeight);

	// drawn into both pages, and again every second: a display that resets (a capture card did) sends a hot-plug, after which
	// the firmware may show the first page whatever the offset was
	u64 nRedraw = 0;
	for (boolean bPressed = FALSE; !bPressed; )
	{
		if (CTimer::GetClockTicks64 () >= nRedraw)
		{
			RMBootDrawNotice (Page[0], Font, N);
			RMBootDrawNotice (Page[1], Font, N);
			pFrameBuffer->SetVirtualOffset (0, 0);
			nRedraw = CTimer::GetClockTicks64 () + 1000000;
		}
		pInput->Update ();
		bPressed = pInput->GetKey () != RMKeyNone;
		for (unsigned p = 0; p < 4 && !bPressed; p++)
		{
			unsigned b;
			int x, y;
			bPressed = pInput->GetPad (p, &b, &x, &y) && b != 0;
		}
		Sleep (20);
	}
	CLogger::Get ()->Write (From, LogNotice, "restart (the display was on HDMI1)");
	Restart (pApps);
}

void CRMBoot::Restart (CRMApps *pApps)
{
	if (strcmp (CRMApps::Slot (), "root") != 0)
	{
		CString Error;
		pApps->SetNext (CRMApps::Slot (), &Error);	// this app again, even in development mode
	}
	CRMClock::LeaveTime ();
	reboot ();
}
