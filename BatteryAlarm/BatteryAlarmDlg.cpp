// BatteryAlarmDlg.cpp : implementation file
//

#include "stdafx.h"
#include "BatteryAlarm.h"
#include "BatteryAlarmDlg.h"

#include <psapi.h>
#pragma comment(lib, "psapi.lib")

// Explorer broadcasts this when the taskbar is (re)created, e.g. after
// explorer.exe restarts. Tray icons must be added again then, or the app
// keeps running with no visible icon.
static const UINT WM_TASKBAR_CREATED = RegisterWindowMessage(_T("TaskbarCreated"));

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

/////////////////////////////////////////////////////////////////////////////
// CAboutDlg dialog used for App About

class CAboutDlg : public CDialog
{
public:
	CAboutDlg();

// Dialog Data
	//{{AFX_DATA(CAboutDlg)
	enum { IDD = IDD_ABOUTBOX };
	//}}AFX_DATA

	// ClassWizard generated virtual function overrides
	//{{AFX_VIRTUAL(CAboutDlg)
	protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	//}}AFX_VIRTUAL

// Implementation
protected:
	//{{AFX_MSG(CAboutDlg)
	//}}AFX_MSG
	DECLARE_MESSAGE_MAP()
};

CAboutDlg::CAboutDlg() : CDialog(CAboutDlg::IDD)
{
	//{{AFX_DATA_INIT(CAboutDlg)
	//}}AFX_DATA_INIT
}

void CAboutDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
	//{{AFX_DATA_MAP(CAboutDlg)
	//}}AFX_DATA_MAP
}

BEGIN_MESSAGE_MAP(CAboutDlg, CDialog)
	//{{AFX_MSG_MAP(CAboutDlg)
		// No message handlers
	//}}AFX_MSG_MAP
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// CBatteryAlarmDlg dialog

CBatteryAlarmDlg::CBatteryAlarmDlg(CWnd* pParent /*=NULL*/)
	: CDialog(CBatteryAlarmDlg::IDD, pParent), 
	m_bOnBattery(false), m_nBatteryPower(100),
	m_hPowerSchemeNotify(NULL), m_hPowerSourceNotify(NULL),
	m_hBatteryPowerNotify(NULL),
	m_bInOnTimer(false), m_bExitPending(false), m_bIsWindowAlive(false),
	m_bInTray(false), m_dwLastHeartbeat(0)
{
	ZeroMemory(&m_TrayData, sizeof(m_TrayData));
	ZeroMemory(&m_spsPower, sizeof(m_spsPower));
	m_spsPower.ACLineStatus = 1; // assume AC until OnInitDialog reads the real status
	m_iPowerChange = m_spsPower.ACLineStatus;
	//{{AFX_DATA_INIT(CBatteryAlarmDlg)
		// NOTE: the ClassWizard will add member initialization here
	//}}AFX_DATA_INIT
	// Note that LoadIcon does not require a subsequent DestroyIcon in Win32
	m_hIcon = AfxGetApp()->LoadIcon(IDR_MAINFRAME);
}

void CBatteryAlarmDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
	//{{AFX_DATA_MAP(CBatteryAlarmDlg)
		// NOTE: the ClassWizard will add DDX and DDV calls here
	//}}AFX_DATA_MAP
}

BEGIN_MESSAGE_MAP(CBatteryAlarmDlg, CDialog)
	//{{AFX_MSG_MAP(CBatteryAlarmDlg)
	ON_WM_SYSCOMMAND()
	ON_WM_PAINT()
	ON_WM_QUERYDRAGICON()
	ON_MESSAGE(WM_TRAY_MESSAGE,OnTrayNotify)
	ON_BN_CLICKED(IDC_MINIMIZE, OnMinimize)
	ON_COMMAND(IDM_EXIT, OnExit)
	ON_COMMAND(IDM_MENU1, OnMenu1)
	//}}AFX_MSG_MAP
	ON_WM_POWERBROADCAST()
	ON_WM_TIMER()
	ON_WM_CLOSE()
	ON_WM_DESTROY()
	ON_WM_QUERYENDSESSION()
	ON_WM_ENDSESSION()
	ON_REGISTERED_MESSAGE(WM_TASKBAR_CREATED, OnTaskbarCreated)
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// CBatteryAlarmDlg message handlers

BOOL CBatteryAlarmDlg::OnInitDialog()
{
	CDialog::OnInitDialog();
	
	// Add "About..." menu item to system menu.

	// IDM_ABOUTBOX must be in the system command range.
	ASSERT((IDM_ABOUTBOX & 0xFFF0) == IDM_ABOUTBOX);
	ASSERT(IDM_ABOUTBOX < 0xF000);

	CMenu* pSysMenu = GetSystemMenu(FALSE);
	if (pSysMenu != NULL)
	{
		CString strAboutMenu;
		strAboutMenu.LoadString(IDS_ABOUTBOX);
		if (!strAboutMenu.IsEmpty())
		{
			pSysMenu->AppendMenu(MF_SEPARATOR);
			pSysMenu->AppendMenu(MF_STRING, IDM_ABOUTBOX, strAboutMenu);
		}
	}

	// Set the icon for this dialog.  The framework does this automatically
	//  when the application's main window is not a dialog
	SetIcon(m_hIcon, TRUE);			// Set big icon
	SetIcon(m_hIcon, FALSE);		// Set small icon
	
	// TODO: Add extra initialization here

	/// power management preparation ///
	m_hPowerSchemeNotify = RegisterPowerSettingNotification(m_hWnd, &GUID_POWERSCHEME_PERSONALITY, DEVICE_NOTIFY_WINDOW_HANDLE);
	if (NULL == m_hPowerSchemeNotify)
		ATLTRACE("Failed to register for notification of power scheme changes!\n");

	if (GetSystemPowerStatus(&m_spsPower) == 0)
	{
		MessageBox("Error: Could not get the system power status in initialization!");
	}
	else
	{
		m_iPowerChange = m_spsPower.ACLineStatus;
	}

	/// init timers ///
	m_tPowerCheck = Timer(42, 1000);
	SetTimer(m_tPowerCheck.id, m_tPowerCheck.duration, nullptr);
	m_tWindowRefresh = Timer(1, 15);
	SetTimer(m_tWindowRefresh.id, m_tWindowRefresh.duration, nullptr);

	/// init sounds ///
	m_sPathToWarningMessageSoundFile = "warning-message-2.wav";
	if (!m_sfsbWarningMessageBuffer.loadFromFile(m_sPathToWarningMessageSoundFile))
	{
		MessageBox("Error loading of warning message sound file!");
	}
	m_sfsWarningMessageSound.setBuffer(m_sfsbWarningMessageBuffer);

	/// init messages windows ///
	m_sfwChangePowerMessage.setFramerateLimit(60);
	if (!m_sftChangePowerMessage.loadFromFile("ChagePowerMessage.png"))
	{
		MessageBox("Error loading of warning message image file!");
	}
	m_sfv2WindowChangePowerMessageSize.x = 640;
	m_sfv2WindowChangePowerMessageSize.y = 480;
	m_sfrChangePowerMessage.setSize(m_sfv2WindowChangePowerMessageSize);
	
	m_sfrChangePowerMessage.setPosition(0, 0);
	m_sfrChangePowerMessage.setTexture(&m_sftChangePowerMessage);
	m_bIsWindowAlive = false;

	AppLog("Dialog ready. Power: ACLineStatus=%d, battery %d%%",
		(int)m_spsPower.ACLineStatus, (int)m_spsPower.BatteryLifePercent);
	LogHeartbeat("start");

	return TRUE;  // return TRUE  unless you set the focus to a control
}

void CBatteryAlarmDlg::OnSysCommand(UINT nID, LPARAM lParam)
{
	if ((nID & 0xFFF0) == IDM_ABOUTBOX)
	{
		CAboutDlg dlgAbout;
		dlgAbout.DoModal();
	}
	else
	{
		CDialog::OnSysCommand(nID, lParam);
	}
}

// If you add a minimize button to your dialog, you will need the code below
//  to draw the icon.  For MFC applications using the document/view model,
//  this is automatically done for you by the framework.

void CBatteryAlarmDlg::OnPaint() 
{
	if (IsIconic())
	{
		CPaintDC dc(this); // device context for painting

		SendMessage(WM_ICONERASEBKGND, (WPARAM) dc.GetSafeHdc(), 0);

		// Center icon in client rectangle
		int cxIcon = GetSystemMetrics(SM_CXICON);
		int cyIcon = GetSystemMetrics(SM_CYICON);
		CRect rect;
		GetClientRect(&rect);
		int x = (rect.Width() - cxIcon + 1) / 2;
		int y = (rect.Height() - cyIcon + 1) / 2;

		// Draw the icon
		dc.DrawIcon(x, y, m_hIcon);
	}
	else
	{
		CDialog::OnPaint();
	}
}

// The system calls this to obtain the cursor to display while the user drags
//  the minimized window.
HCURSOR CBatteryAlarmDlg::OnQueryDragIcon()
{
	return (HCURSOR) m_hIcon;
}

afx_msg LRESULT CBatteryAlarmDlg::OnTrayNotify(WPARAM wParam, LPARAM lParam)
	{
		LRESULT valueToReturn = 0;
		UINT uID; 
		UINT uMsg; 
 
		uID = (UINT) wParam;
		uMsg = (UINT) lParam; 
 
	
		if (uID != 1)
			return valueToReturn;
	
		CPoint pt;	
	
	
		switch (uMsg ) 
		{ 

		case WM_LBUTTONDOWN:
			GetCursorPos(&pt);
			ClientToScreen(&pt);
			OnTrayLButtonDown(pt);
			break;
	
		case WM_RBUTTONDOWN:
		case WM_CONTEXTMENU:
			GetCursorPos(&pt);
			OnTrayRButtonDown(pt);
			break;

		} 
		return valueToReturn;
	}

void CBatteryAlarmDlg::OnTrayLButtonDown(CPoint pt)
{
	
	std::string message;

	if (GetSystemPowerStatus(&m_spsPower) == 0)
	{
		message = "Error: Could not get the system power status!";
	}

	switch (m_spsPower.ACLineStatus)
	{
	case 1:
		message = 
			"You are now on AC power. \nThe battery curently is on " + 
			std::to_string(m_spsPower.BatteryLifePercent) + " percents";
		break;
	case 0:
		message = 
			"You are now on battery power. \nThe battery curently is on " + 
			std::to_string(m_spsPower.BatteryLifePercent) + " percents";
		break;
	default:
		message = "Warning! The battery status cannot be read!";
	}
	MessageBox(message.c_str());

}

void CBatteryAlarmDlg::OnTrayRButtonDown(CPoint pt)
{
	//m_menu is the member of CBatteryAlarmDlg as CMenu m_menu;
			m_menu.GetSubMenu(0)->TrackPopupMenu(TPM_BOTTOMALIGN|TPM_LEFTBUTTON|TPM_RIGHTBUTTON,pt.x,pt.y,this);
			

}

void CBatteryAlarmDlg::OnMinimize() 
{

	m_TrayData.cbSize = sizeof(NOTIFYICONDATA);
		//Size of this structure, in bytes. 
		
		
		m_TrayData.hWnd	= this->m_hWnd;
		//Handle to the window that receives notification 
		//messages associated with an icon in the taskbar 
		//status area. The Shell uses hWnd and uID to 
		//identify which icon to operate on when Shell_NotifyIcon is invoked. 
	
		m_TrayData.uID = 1;
		//Application-defined identifier of the taskbar icon.
		//The Shell uses hWnd and uID to identify which icon 
		//to operate on when Shell_NotifyIcon is invoked. You
		// can have multiple icons associated with a single 
		//hWnd by assigning each a different uID. 

		m_TrayData.uCallbackMessage	= WM_TRAY_MESSAGE;
		//Application-defined message identifier. The system 
		//uses this identifier to send notifications to the 
		//window identified in hWnd. These notifications are 
		//sent when a mouse event occurs in the bounding 
		//rectangle of the icon, or when the icon is selected 
		//or activated with the keyboard. The wParam parameter 
		//of the message contains the identifier of the taskbar 
		//icon in which the event occurred. The lParam parameter 
		//holds the mouse or keyboard message associated with the
		// event. For example, when the pointer moves over a 
		//taskbar icon, lParam is set to WM_MOUSEMOVE. 
		


		m_TrayData.hIcon = this->m_hIcon;
		//Handle to the icon to be added, modified, or deleted
		
		strcpy(m_TrayData.szTip,"My Icon");
		//Pointer to a null-terminated string with the text 
		//for a standard ToolTip. It can have a maximum of 64 
		//characters including the terminating NULL. 
		
		
		m_TrayData.uFlags = NIF_ICON|NIF_MESSAGE;
		//Flags that indicate which of the other members contain 
		//valid data.  
	

		BOOL bSuccess = FALSE;
		BOOL BSus = FALSE;

		// The menu is loaded only once: LoadMenu on an already loaded CMenu
		// fails (and asserts in the Debug build).
		BSus = (m_menu.GetSafeHmenu() != NULL) || m_menu.LoadMenu(IDR_MENU1);
		if(!(BSus))
			MessageBox("Unable to Load menu");

		bSuccess = m_bInTray ? Shell_NotifyIcon(NIM_MODIFY, &m_TrayData)
		                     : Shell_NotifyIcon(NIM_ADD, &m_TrayData);

		if(!(bSuccess))
		{
			AppLog("Minimize to tray: Shell_NotifyIcon failed, error %lu", GetLastError());
			MessageBox("Unable to Set Tary Icon");
		}
		else
		{
			m_bInTray = true;
			AppLog("Minimized to tray");
			this->ShowWindow(SW_MINIMIZE);
			this->ShowWindow(SW_HIDE);

		}

}

void CBatteryAlarmDlg::OnExit()
{
	// The menu command can be dispatched from the message pump inside
	// pollEvent() (see OnTimer). Closing the SFML window there would crash,
	// so OnTimer re-posts the command when it has returned.
	if (m_bInOnTimer)
	{
		AppLog("Exit chosen from the tray menu while OnTimer runs; deferred");
		m_bExitPending = true;
		return;
	}

	AppLog("Exit chosen from the tray menu");
	KillTimer(m_tPowerCheck.id);
	if(m_sfwChangePowerMessage.isOpen())
	{ 
		m_sfwChangePowerMessage.close(); 
	}
	KillTimer(m_tWindowRefresh.id);
	Shell_NotifyIcon(NIM_DELETE, &m_TrayData);
	m_bInTray = false;
	// EndDialog (not DestroyWindow) is the right way to leave DoModal; it
	// ends the modal loop, and MFC then destroys the window.
	EndDialog(IDOK);
}

void CBatteryAlarmDlg::OnOK()
{
	// Enter pressed while the dialog has focus. Used to quit the app.
	AppLog("Enter (IDOK) on the main dialog ignored");
}

void CBatteryAlarmDlg::OnCancel()
{
	// Esc, Alt+F4 or the X button. Used to quit the app; now it hides the
	// dialog in the tray, where the menu's Exit quits.
	AppLog("Esc / close (IDCANCEL) on the main dialog: minimizing to tray instead of quitting");
	OnMinimize();
}

void CBatteryAlarmDlg::OnClose()
{
	AppLog("WM_CLOSE received by the main dialog");
	CDialog::OnClose(); // ends up in OnCancel
}

void CBatteryAlarmDlg::OnDestroy()
{
	AppLog("Main dialog window destroyed");
	if (m_bInTray)
	{
		Shell_NotifyIcon(NIM_DELETE, &m_TrayData);
		m_bInTray = false;
	}
	CDialog::OnDestroy();
}

BOOL CBatteryAlarmDlg::OnQueryEndSession()
{
	const MSG* msg = GetCurrentMessage();
	LPARAM reason = (msg != NULL) ? msg->lParam : 0;
	AppLog("Windows asks to end the session, lParam=0x%IX (%s)", (size_t)reason,
		(reason & ENDSESSION_CLOSEAPP) ? "an installer / Restart Manager wants this app closed" :
		(reason & ENDSESSION_LOGOFF) ? "sign-out" : "restart or shutdown");
	return CDialog::OnQueryEndSession();
}

void CBatteryAlarmDlg::OnEndSession(BOOL bEnding)
{
	AppLog("Session ending: %s", bEnding ? "yes, the app will be closed by Windows" : "no, cancelled");
	CDialog::OnEndSession(bEnding);
}

LRESULT CBatteryAlarmDlg::OnTaskbarCreated(WPARAM, LPARAM)
{
	AppLog("Taskbar was re-created (explorer.exe restarted)");
	if (m_bInTray)
	{
		BOOL ok = Shell_NotifyIcon(NIM_ADD, &m_TrayData);
		AppLog("Tray icon added again: %s", ok ? "ok" : "failed");
	}
	return 0;
}

void CBatteryAlarmDlg::LogHeartbeat(const char* reason)
{
	m_dwLastHeartbeat = GetTickCount();

	PROCESS_MEMORY_COUNTERS_EX pmc;
	ZeroMemory(&pmc, sizeof(pmc));
	pmc.cb = sizeof(pmc);
	GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pmc, sizeof(pmc));
	DWORD handles = 0;
	GetProcessHandleCount(GetCurrentProcess(), &handles);

	AppLog("Heartbeat (%s): private %lu KB, working set %lu KB, handles %lu, GDI %lu, USER %lu, AC=%d, battery %d%%, warning window %s",
		reason,
		(unsigned long)(pmc.PrivateUsage / 1024), (unsigned long)(pmc.WorkingSetSize / 1024),
		handles,
		GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS),
		GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS),
		(int)m_spsPower.ACLineStatus, (int)m_spsPower.BatteryLifePercent,
		m_sfwChangePowerMessage.isOpen() ? "open" : "closed");
}

void CBatteryAlarmDlg::OnMenu1() 
{

	MessageBox("You have Clicked Menu1");

}



UINT CBatteryAlarmDlg::OnPowerBroadcast(UINT nPowerEvent, LPARAM nEventData)
{

	std::string message = "";

	if (GetSystemPowerStatus(&m_spsPower) == 0)
	{
		message = "Error: Could not get the system power status!";
	}

	AppLog("WM_POWERBROADCAST event 0x%X (4 = suspend, 7/0x12 = resume, 0x8013 = setting change), AC=%d",
		nPowerEvent, (int)m_spsPower.ACLineStatus);

	
	if (PBT_POWERSETTINGCHANGE != nPowerEvent)
	{
		return 0;
	}

	if (m_spsPower.ACLineStatus == 0 & m_iPowerChange == 1)
	{
		message = "Warning! You just went on battery power.";
		m_iPowerChange = 0;
		AppLog("Went on battery (seen by WM_POWERBROADCAST); showing a message box");
	}

	if (m_spsPower.ACLineStatus == 1 & m_iPowerChange == 0)
	{
		m_iPowerChange = 1;
	}

	if (message != "")
	{
		MessageBox(message.c_str());
	}
	
	//POWERBROADCAST_SETTING* pps = (POWERBROADCAST_SETTING*)nEventData;

	//if (sizeof(GUID) == pps->DataLength &&
	//	pps->PowerSetting == GUID_POWERSCHEME_PERSONALITY)
	//{

	//	// This is a power scheme change notification
	//	GUID newScheme = *(GUID*)(DWORD_PTR)pps->Data;
	//	
	//	if (sizeof(int) == pps->DataLength &&
	//		pps->PowerSetting == GUID_ACDC_POWER_SOURCE)
	//	{
	//		MessageBox("next if 1");
	//		// This is a power source change notification
	//		int nPowerSrc = *(int*)(DWORD_PTR)pps->Data;

	//		m_bOnBattery = (0 != nPowerSrc);

	//		m_cPowerSource.SetWindowText(m_bOnBattery ? _T("Battery") : _T("AC power"));

	//		if (m_bOnBattery)
	//		{
	//			MessageBox("Warning: You just went on battery power!");

	//		}

	//	}
	//	else if (sizeof(int) == pps->DataLength &&
	//		pps->PowerSetting == GUID_BATTERY_PERCENTAGE_REMAINING)
	//	{
	//		MessageBox("next if 2");
	//		// This is a battery power notification
	//		int nPercentLeft = *(int*)(DWORD_PTR)pps->Data;
	//		CString sPercentLeft;

	//		sPercentLeft.Format(_T("%d"), nPercentLeft);
	//		m_cBatteryPower.SetWindowText(sPercentLeft);
	//		m_nBatteryPower = nPercentLeft;
	//	}
	//}


	return CDialog::OnPowerBroadcast(nPowerEvent, nEventData);
}


void CBatteryAlarmDlg::OnTimer(UINT_PTR nIDEvent)
{
	// Re-entrance guard (this was the cause of the crash after some time):
	// sf::Window::pollEvent() internally runs PeekMessage(NULL, ...) +
	// DispatchMessage for every message of the thread, so a WM_TIMER for this
	// dialog can be dispatched *inside* pollEvent(). The nested OnTimer() then
	// called m_sfwChangePowerMessage.close(), which deletes SFML's window
	// implementation while the outer pollEvent() is still using it -> access
	// violation in sfml-window(-d)-2.dll. The same nesting happens inside the
	// modal loop of a MessageBox shown from here. Skip nested calls; the timer
	// fires again shortly anyway.
	if (m_bInOnTimer)
	{
		return;
	}
	m_bInOnTimer = true;

	if (nIDEvent == m_tPowerCheck.id)
	{

		if (GetSystemPowerStatus(&m_spsPower) == 0)
		{
			// message = "Error: Could not get the system power status!";
			MessageBox("Error: Could not get the system power status!");
		}

		// debug
		/*message = 
			"m_spsPower = " + std::to_string(m_spsPower.ACLineStatus) + 
			"; powerChange = " + std::to_string(m_iPowerChange);*/
		
		if (m_spsPower.ACLineStatus == 0 & m_iPowerChange == 1)
		{
			// message = "Warning! You just went on battery power.";
			AppLog("Went on battery (battery %d%%): opening the warning window",
				(int)m_spsPower.BatteryLifePercent);
			if (!m_sfwChangePowerMessage.isOpen())
			{
				m_sfwChangePowerMessage.create
					(
						sf::VideoMode
							(
								m_sfv2WindowChangePowerMessageSize.x, 
								m_sfv2WindowChangePowerMessageSize.y
							),
						"Battery allarm : System Power Changed!"
					);
			}
			m_sfwChangePowerMessage.clear();
			m_sfwChangePowerMessage.draw(m_sfrChangePowerMessage);
			m_sfwChangePowerMessage.display();
			m_iPowerChange = 0;
			m_sfsWarningMessageSound.play();
			m_bIsWindowAlive = true;
			AppLog("Warning window %s, sound playing",
				m_sfwChangePowerMessage.isOpen() ? "open" : "FAILED to open");
			//MessageBox(message.c_str());
		}

		if (m_spsPower.ACLineStatus == 1 & m_iPowerChange == 0)
		{
			m_iPowerChange = 1;
			AppLog("Back on AC power (battery %d%%)", (int)m_spsPower.BatteryLifePercent);
		}

		// One line every 30 minutes, so the log shows the app was alive and
		// whether memory or handles grow over days.
		if (GetTickCount() - m_dwLastHeartbeat >= 30 * 60 * 1000)
		{
			LogHeartbeat("every 30 min");
		}

	}


	// Runs on every timer tick (both timers), as it did before: polls the
	// warning window and closes it when needed. Note: this used to be written
	// as "if (nIDEvent = m_tWindowRefresh.id)" (assignment, always true), which
	// also passed the wrong id to CDialog::OnTimer below.
	{
		if (m_bIsWindowAlive)
		{
			while (m_sfwChangePowerMessage.pollEvent(m_sfeEvent))
			{
				if
					(
						m_sfeEvent.type == sf::Event::Closed ||
						(m_sfeEvent.type == sf::Event::KeyPressed && m_sfeEvent.key.code == sf::Keyboard::Escape)
					)
				{
					AppLog("Warning window closed by the user (%s)",
						m_sfeEvent.type == sf::Event::Closed ? "X button" : "Esc");
					m_bIsWindowAlive = false;
				}
			}
			
			/*m_sfwChangePowerMessage.clear();
			m_sfwChangePowerMessage.draw(m_sfrChangePowerMessage);

			m_sfwChangePowerMessage.display();*/
		}

		if (m_sfwChangePowerMessage.isOpen())
		{
			if (!m_bIsWindowAlive || m_spsPower.ACLineStatus == 1)
			{
				AppLog("Closing the warning window (%s)",
					m_spsPower.ACLineStatus == 1 ? "AC power is back" : "closed by the user");
				m_sfwChangePowerMessage.close();
				m_bIsWindowAlive = false;
			}
		}
	}

	m_bInOnTimer = false;
	if (m_bExitPending)
	{
		m_bExitPending = false;
		PostMessage(WM_COMMAND, IDM_EXIT);
	}
	CDialog::OnTimer(nIDEvent);
}
