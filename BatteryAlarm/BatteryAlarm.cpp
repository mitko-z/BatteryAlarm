// BatteryAlarm.cpp : Defines the class behaviors for the application.
//

#include "stdafx.h"
#include "BatteryAlarm.h"
#include "BatteryAlarmDlg.h"

#include <cstdarg>
#include <cstdio>
#include <csignal>
#include <exception>

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

/////////////////////////////////////////////////////////////////////////////
// Log file

static CRITICAL_SECTION g_logLock;
static bool g_logLockReady = false;

static void GetLogPath(char* path, size_t size, const char* fileName)
{
	DWORD len = GetModuleFileNameA(NULL, path, (DWORD)size);
	if (len == 0 || len >= size)
	{
		strcpy_s(path, size, fileName);
		return;
	}
	char* slash = strrchr(path, '\\');
	if (slash != NULL)
		*(slash + 1) = '\0';
	strcat_s(path, size, fileName);
}

void AppLog(const char* format, ...)
{
	char message[1024];
	va_list args;
	va_start(args, format);
	_vsnprintf_s(message, sizeof(message), _TRUNCATE, format, args);
	va_end(args);

	SYSTEMTIME st;
	GetLocalTime(&st);
	char line[1200];
	int n = _snprintf_s(line, sizeof(line), _TRUNCATE,
		"%04d-%02d-%02d %02d:%02d:%02d.%03d [%lu] %s\r\n",
		st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
		st.wMilliseconds, GetCurrentProcessId(), message);
	if (n < 0)
		n = (int)strlen(line);

	if (g_logLockReady)
		EnterCriticalSection(&g_logLock);

	char path[MAX_PATH];
	GetLogPath(path, sizeof(path), "BatteryAlarm.log");

	// Keep the log small: past 1 MB the old part moves to BatteryAlarm.log.old
	WIN32_FILE_ATTRIBUTE_DATA fad;
	if (GetFileAttributesExA(path, GetFileExInfoStandard, &fad) &&
		(fad.nFileSizeHigh != 0 || fad.nFileSizeLow > 1024 * 1024))
	{
		char oldPath[MAX_PATH];
		GetLogPath(oldPath, sizeof(oldPath), "BatteryAlarm.log.old");
		MoveFileExA(path, oldPath, MOVEFILE_REPLACE_EXISTING);
	}

	HANDLE h = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
		NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h != INVALID_HANDLE_VALUE)
	{
		DWORD written = 0;
		WriteFile(h, line, (DWORD)n, &written, NULL);
		CloseHandle(h);
	}

	if (g_logLockReady)
		LeaveCriticalSection(&g_logLock);
}

/////////////////////////////////////////////////////////////////////////////
// Last-words handlers: each one writes why the process is going away.
// They do not stop the crash: Windows Error Reporting still runs and still
// writes the dump configured under LocalDumps.

static LONG WINAPI LogUnhandledException(EXCEPTION_POINTERS* info)
{
	if (info != NULL && info->ExceptionRecord != NULL)
	{
		HMODULE module = NULL;
		char moduleName[MAX_PATH] = "?";
		void* address = info->ExceptionRecord->ExceptionAddress;
		if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
			GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)address, &module))
		{
			GetModuleFileNameA(module, moduleName, sizeof(moduleName));
		}
		AppLog("CRASH: unhandled exception 0x%08lX at %p (%s + 0x%IX)",
			info->ExceptionRecord->ExceptionCode, address, moduleName,
			(size_t)((char*)address - (char*)module));
	}
	else
	{
		AppLog("CRASH: unhandled exception (no details)");
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

static void LogTerminate()
{
	AppLog("CRASH: std::terminate called (uncaught C++ exception?)");
	abort();
}

static void LogAbortSignal(int)
{
	AppLog("CRASH: abort() called (SIGABRT)");
}

static void LogPureCall()
{
	AppLog("CRASH: pure virtual function call");
	abort();
}

static void LogInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t)
{
	AppLog("CRASH: invalid parameter passed to a CRT function");
	abort();
}

static void LogAtExit()
{
	AppLog("Process is exiting through exit() (normal shutdown path)");
}

static void InstallLastWordsHandlers()
{
	InitializeCriticalSection(&g_logLock);
	g_logLockReady = true;

	SetUnhandledExceptionFilter(LogUnhandledException);
	std::set_terminate(LogTerminate);
	signal(SIGABRT, LogAbortSignal);
	_set_purecall_handler(LogPureCall);
	_set_invalid_parameter_handler(LogInvalidParameter);
	atexit(LogAtExit);
}

/////////////////////////////////////////////////////////////////////////////
// CBatteryAlarmApp

BEGIN_MESSAGE_MAP(CBatteryAlarmApp, CWinApp)
	//{{AFX_MSG_MAP(CBatteryAlarmApp)
		// NOTE - the ClassWizard will add and remove mapping macros here.
		//    DO NOT EDIT what you see in these blocks of generated code!
	//}}AFX_MSG
	ON_COMMAND(ID_HELP, CWinApp::OnHelp)
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// CBatteryAlarmApp construction

CBatteryAlarmApp::CBatteryAlarmApp()
{
	// TODO: add construction code here,
	// Place all significant initialization in InitInstance
}

/////////////////////////////////////////////////////////////////////////////
// The one and only CBatteryAlarmApp object

CBatteryAlarmApp theApp;

/////////////////////////////////////////////////////////////////////////////
// CBatteryAlarmApp initialization

BOOL CBatteryAlarmApp::InitInstance()
{
	InstallLastWordsHandlers();
	{
		char exePath[MAX_PATH] = "?";
		GetModuleFileNameA(NULL, exePath, sizeof(exePath));
#ifdef _DEBUG
		const char* config = "Debug";
#else
		const char* config = "Release";
#endif
		AppLog("==== Started: %s (%s build of %s %s)", exePath, config, __DATE__, __TIME__);
	}

	// If an installer (Restart Manager) or a Windows Update restart closes the
	// app, Windows starts it again afterwards. Needs 60 s of uptime to apply.
	HRESULT hrRestart = RegisterApplicationRestart(L"", 0);
	AppLog("RegisterApplicationRestart: %s", SUCCEEDED(hrRestart) ? "ok" : "failed");

	AfxEnableControlContainer();

	// Standard initialization
	// If you are not using these features and wish to reduce the size
	//  of your final executable, you should remove from the following
	//  the specific initialization routines you do not need.

#ifdef _AFXDLL
	Enable3dControls();			// Call this when using MFC in a shared DLL
#else
	Enable3dControlsStatic();	// Call this when linking to MFC statically
#endif

	CBatteryAlarmDlg dlg;
	m_pMainWnd = &dlg;
	INT_PTR nResponse = dlg.DoModal();
	AppLog("Main dialog closed, DoModal returned %d (1 = IDOK, 2 = IDCANCEL, -1 = failed)", (int)nResponse);
	if (nResponse == IDOK)
	{
		// TODO: Place code here to handle when the dialog is
		//  dismissed with OK
	}
	else if (nResponse == IDCANCEL)
	{
		// TODO: Place code here to handle when the dialog is
		//  dismissed with Cancel
	}

	// Since the dialog has been closed, return FALSE so that we exit the
	//  application, rather than start the application's message pump.
	return FALSE;
}

int CBatteryAlarmApp::ExitInstance()
{
	int code = CWinApp::ExitInstance();
	AppLog("ExitInstance, exit code %d", code);
	return code;
}
