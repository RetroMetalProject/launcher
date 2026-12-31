// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// launcher: the SD-card launcher: APPS, FILES, INPUT, NETWORK and SETTINGS.
//
#ifndef RM_LAUNCHER_KERNEL_H
#define RM_LAUNCHER_KERNEL_H

#include <circle/actled.h>
#include <circle/bcmframebuffer.h>
#include <circle/devicenameservice.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/koptions.h>
#include <circle/logger.h>
#include <circle/net/netsubsystem.h>
#include <circle/sched/scheduler.h>
#include <circle/serial.h>
#include <circle/string.h>
#include <circle/timer.h>
#include <circle/types.h>
#include <circle/usb/usbhcidevice.h>

#include "rmnetui_pi.h"
#include "fmpage.h"
#include "page.h"
#include "rmapps.h"
#include "rmvideo.h"
#include "rmfiles.h"
#include "rminput.h"
#include "rminputui_pi.h"
#include "rmlink.h"
#include "rmnet.h"
#include "rmui.h"
#include "settings.h"

#define LAUNCHER_MAX_APPS	64
#define LAUNCHER_RECENT		16

#include <circle/cputhrottle.h>
#include <string>
#include <vector>

#include "aboutpage.h"
#include "catalogpage.h"
#include "rmcatalog.h"
#include "rmhttps.h"

enum TShutdownMode
{
	ShutdownNone,
	ShutdownHalt,
	ShutdownReboot
};

enum TOrder { OrderAZ, OrderKind, OrderRecent, OrderCount };

// The pages, in the header's order (FILES, File Commander: CATALOG, ABOUT)
enum { PageApps, PageCatalog, PageFiles, PageInput, PageNetwork, PageSettings, PageAbout, PageCount };

// CATALOG's job: a check or installs, in a task of its own (catalog.cpp); its state the kernel's, since
// Circle's scheduler deletes a task once its Run returns
enum { CatalogCheck, CatalogInstall };
struct TCatalogJob
{
	volatile boolean	bRunning = FALSE;
	volatile boolean	bDone = FALSE;		// finished, not yet taken by the main loop
	int			nKind = CatalogCheck;
	std::vector<std::string> Ids;			// to install, in order
	volatile unsigned	nIndex = 0;		// the one being installed
	boolean			bOK = FALSE;
	std::string		Report;
};

class CKernel
{
public:
	CKernel (void);
	~CKernel (void);

	boolean Initialize (void);
	boolean StartScreen (void);		// the frame for this boot's output

	TShutdownMode Run (void);

private:
	void StartLink (void);
	void Scan (void);			// APPS/ and app.txt into the list
	void BuildRows (void);			// the list in its order, the selection kept
	void AddRecent (const char *pFolder);	// first in the settings' recent starts
	void RemoveRecent (const char *pFolder);	// out of them (a deleted app)
	void Redraw (void);			// into the hidden half, then pan to it
	void WaitFrame (void);			// spare time to the tasks, then the vertical sync
	void UpdateClock (void);		// the title band's HH:MM

	boolean KeyApps (unsigned nKey);	// TRUE: launch the selected app
	void KeyInput (unsigned nKey);		// rminputui's keys, its actions through m_InHost
	void KeyNetwork (unsigned nKey);
	void TakeNetHost (void);
	void KeyFiles (unsigned nKey, boolean *pbReboot);	// Enter opens File Commander
public:
	void FilesVideoReboot (void);		// File Commander chose a mode that needs a restart: back on FILES
private:
	void KeySettings (unsigned nKey, boolean *pbReboot);	// *pbReboot: the video's restart (a mode, the output)

	// CATALOG and ABOUT (catalog.cpp)
	void CatalogStartUp (void);		// after the network: rmhttps, rmcatalog, the keys, the address
	void CatalogPoll (void);		// each frame: the check at start, a job's end, the question's time
	void CatalogStart (int nKind, const std::vector<std::string> &rIds);
	void CatalogFinish (void);
	void CatalogSnapshot (void);		// the page's rows from the last check and the card
	void KeyCatalog (unsigned nKey);
	boolean CatalogDelete (const char *pId);	// APPS/<id> deleted (D twice, the link); APPS and the rows read again
	void DrawCatalog (const TRMSurface &S, const TRMFont &F);
	void DrawAbout (const TRMSurface &S, const TRMFont &F);
	static boolean CmdCatalog (int argc, char **argv, CString *pReply, void *pParam);
	void ChangeSetting (int nDelta, boolean *pbReboot);	// Left, Right (nDelta), Enter (0) on SETTINGS' row
	void FillSettings (void);
	void ResetChoices (void);		// VIDEO and OUTPUT back to what is set (the selection left them)
	boolean VideoChosen (void) const;	// VIDEO's row differs from what shows
	void CancelRestart (void);
	void SetMessage (const char *pText);
public:
	void ShowPanic (void);			// the log's last lines on the screen (a panic halts)
private:
	void DrawLog (const TRMSurface &S, boolean bPanic);

	static boolean CmdState (int argc, char **argv, CString *pReply, void *pParam);
	static boolean CmdRescan (int argc, char **argv, CString *pReply, void *pParam);
	static boolean CmdWiFi (int argc, char **argv, CString *pReply, void *pParam);
	static boolean CmdWiFiCtl (int argc, char **argv, CString *pReply, void *pParam);
	static boolean CmdWiFiBand (int argc, char **argv, CString *pReply, void *pParam);
	static boolean CmdWiFiIP (int argc, char **argv, CString *pReply, void *pParam);
	void DrawLogLines (const TRMSurface &S, int y0, int y1);

private:
	CActLED			m_ActLED;
	CKernelOptions		m_Options;
	CDeviceNameService	m_DeviceNameService;
	CSerialDevice		m_Serial;
	CExceptionHandler	m_ExceptionHandler;
	CInterruptSystem	m_Interrupt;
	CTimer			m_Timer;
	CLogger			m_Logger;
	CScheduler		m_Scheduler;
	CUSBHCIDevice		m_USBHCI;	// plug and play: the 8BitDo dongle re-enumerates
	CRMNet			m_Net;		// Ethernet or Wi-Fi
	CRMFiles		m_Files;
	CRMApps			m_Apps;
	CRMInput		m_Input;

	CRMFrameBuffer		*m_pFrameBuffer;
	TRMSurface		m_Frame[2];	// the two halves of the virtual framebuffer
	TRMSurface		m_Full[2];	// where the pages are drawn: the halves, or composite's logical surface
	TRMSurface		m_Surface[2];	// their safe areas (all of it on HDMI)
	uint32_t		*m_pLogical;	// composite: 480 x 240 (288; twice interlaced), presented
	int			m_nRowsEach;	// composite: frame rows a logical row (2, 1 interlaced); 0 HDMI
	int			m_nMarginX, m_nMarginY;
	unsigned		m_nScreenHeight;
	// rmvideo's question after a switch (the KEEP dialog, over any page)
	boolean			m_bKeep;
	CString			m_KeepMode, m_KeepOld;
	unsigned		m_nKeepSeconds, m_nKeepTotal;
	unsigned		m_nShown;	// the half on screen
	CRMLink			*m_pLink;

	int			m_nPage;	// PageApps ... PageSettings
	TLauncherFilesModel	m_FilesPage;	// FILES
	CString			m_Board;
	CString			m_Video;
	CString			m_Build;
	CString			m_Message;
	char			m_Clock[8];	// "23:05", or "" until the clock is known
	boolean			m_bDirty;	// redraw at the next frame
	volatile boolean	m_bRescan;	// the link's rescan, for the main loop
	unsigned		m_nFrame;

	// APPS
	struct TEntry
	{
		char	Folder[RMAPPS_NAME_MAX + 1];
		char	Title[64];
		char	Kind[12];
		char	Version[24];
		char	Text[240];
	};
	TEntry			m_Entries[LAUNCHER_MAX_APPS];
	TLauncherApp		m_AppList[LAUNCHER_MAX_APPS];
	TLauncherRow		m_Rows[LAUNCHER_MAX_APPS + 4];
	char			m_Last[RMAPPS_NAME_MAX + 1];
	TOrder			m_Order;
	int			m_nSelectedApp;
	TLauncherModel		m_Model;

	// INPUT: rminputui's section, run by its Pi host (after m_Input, which it takes)
	TRMInputModel		m_InModel;
	TRMInputState		m_InState;
	CRMInputHost		m_InHost;

	// NETWORK
	TLauncherNetworkModel	m_Netm;
	const char		*m_ZoneLabels[16];
	unsigned		m_nShownSecond;
	unsigned		m_nFilesSeen;	// g_Files.nChanges drawn
	CRMNetHost		m_NetHost;	// NETWORK's Pi side
	boolean			m_bShowLog;	// NETWORK's L: the log instead of the page
	volatile int		m_nBandRequest;	// the link's wifiband, for the main loop: 1 2.4, 2 any
	volatile boolean	m_bSaveSettings;	// the link changed a setting: the main loop saves

	// SETTINGS: its rows; VIDEO's and OUTPUT's choice until Enter applies it; RESTART asked
	TLauncherSettingsModel	m_Set;
	TRMLookSetting		m_SetRows[7];
	CString			m_SetValue[7], m_SetNote[7];		// by kind (kernel.cpp's SetOutput...)
	int			m_SetKind[7];	// each row's
	const char		*m_SetAsk[7];
	unsigned		m_nVideoPending;	// HDMI: the launcher's modes (kernel.cpp's s_HDMIModes)
	TRMVideoStandard	m_StandardPending;	// composite: a standard, progressive
	boolean			m_bInterlacedPending;
	TRMVideoOutput		m_OutputPending;
	u64			m_nRestartAsk;		// RESTART's Enter again until then; 0 not asked
	boolean			m_bSettingsRestart;

	// CATALOG
	struct TCatalogRow
	{
		std::string	Id, Name, Kind, Text, Licence, Installed, Offered;
		unsigned	nBytes;
	};
	CCPUThrottle		m_CPU;		// low; the full clock while a catalog job runs
	CRMHTTPS		*m_pHTTPS;
	CRMCatalog		*m_pCatalog;
	CString			m_CatalogURL;	// settings.txt's catalog, or empty
	CString			m_AboutCatalog;	// the one address ABOUT shows
	boolean			m_bCatalogTried;	// the check at start, once a boot
	boolean			m_bCatalogRead;		// a catalog checked and read
	boolean			m_bCatalogUntrusted;	// the last check failed its signature: the notice
	TCatalogJob		m_Job;
	std::vector<TCatalogRow> m_CatRows;
	std::vector<TLauncherCatalogApp> m_CatApps;
	TLauncherCatalogModel	m_Cat;
	CString			m_CatWhere, m_CatAsk, m_CatNews, m_CatFailed;
	u64			m_nCatAsk;		// the question's Enter again until then; 0 not asked
	int			m_nCatAskRow;		// its row, or -2 for UPDATE ALL
	boolean			m_bCatPickNew;		// CATALOG opened at boot: select the first NEW row when the rows come
	boolean			m_bCatAskDelete;	// the question is D's (delete), not Enter's
	TLauncherAboutModel	m_About;
	CString			m_AboutSlot;
	boolean			m_bCatalogRestart;	// a launcher installed: restart into its slot

	u64			m_nLastVSync;
	unsigned		m_nPeriodUs;
};

#endif
