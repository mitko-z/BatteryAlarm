# BatteryAlarm – project notes

Quick orientation so future work does not need to re-read everything.
(The Python script `E:\programirane\BatteryAlarm.py` is a separate project; ignore it here.)

## What it does
Windows tray app (MFC dialog + SFML). Every second it checks
`GetSystemPowerStatus()`. When the laptop goes from AC to battery it opens an
SFML window showing `ChagePowerMessage.png` and plays `warning-message-2.wav`.
The window closes on Esc / its X button, or by itself when AC comes back.

## Layout
- `BatteryAlarm/` – the Visual Studio project (all real code is here)
  - `BatteryAlarm.sln`, `BatteryAlarm.vcxproj` – VS2015 (toolset **v140**), Win32 only,
    MFC as shared DLL, MultiByte charset. `.dsp/.dsw/.clw` are leftover VC6 files.
  - `BatteryAlarm.cpp/.h` – `CWinApp`; just runs the dialog modally (`DoModal`).
  - `BatteryAlarmDlg.cpp/.h` – **all logic** (`CBatteryAlarmDlg`):
    - `OnInitDialog` – registers power-scheme notification, starts timers, loads sound + texture.
    - `OnTimer` – timer 42 (1000 ms): power check, opens warning window + plays sound;
      every tick (also timer 1, 15 ms): polls the SFML window and closes it when needed.
    - `OnPowerBroadcast` – `WM_POWERBROADCAST`; shows a MessageBox on AC->battery
      (registered only for `GUID_POWERSCHEME_PERSONALITY`).
    - `OnMinimize` (button `IDC_MINIMIZE`) – adds tray icon, loads `IDR_MENU1`, hides dialog.
    - `OnTrayNotify` – left click = MessageBox with power status, right click = tray menu.
    - `OnExit` (`IDM_EXIT`) – kills timers, closes SFML window, removes tray icon, `DestroyWindow`.
    - `OnMenu1` – placeholder.
  - `Timer.h` – tiny `{id, duration}` struct.
  - `BatteryAlarm.rc`, `resource.h`, `res/` – dialog, menu, icons.
  - Runtime files loaded by **relative path** (must be in the working directory):
    `warning-message-2.wav`, `ChagePowerMessage.png`, SFML DLLs (`sfml-*-2.dll`,
    `sfml-*-d-2.dll` for Debug), `openal32.dll`.
- `images/`, `errors/` (screenshots of SFML/VS config), `nppBackup/`, `TODO.txt` – non-code.

## Build
- SFML **2.3.2** vc14 32-bit, hard-coded in the vcxproj:
  `E:\Programs\SFML-2.3.2-windows-vc14-32-bit\SFML-2.3.2\{include,lib}`
  (`E:` is a `subst` of `C:\E Drive`). SFML 2.3.2 sources: `E:\Programs\SFML-2.3.2-sources`.
- Debug links `sfml-*-d.lib`, Release links `sfml-*.lib`.
- Output goes to `BatteryAlarm\Debug\` / `BatteryAlarm\Release\`. A post-build step copies the
  SFML DLLs (`-d` ones for Debug), `openal32.dll`, `warning-message-2.wav` and
  `ChagePowerMessage.png` there, so the exe runs from its own folder.
- Startup (since 2026-12-27): per-user shortcut
  `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\BatteryAlarm.exe - Shortcut.lnk`
  -> `E:\programirane\BatteryAlarm\BatteryAlarm\Debug\BatteryAlarm.exe` (Start in: same folder).
  The older all-users shortcut `C:\ProgramData\Microsoft\Windows\Start Menu\Programs\StartUp\BatteryAlarm.exe - Shortcut.lnk`
  pointed to the 2019 build `E:\programirane\BatteryAlarm\Debug\BatteryAlarm.exe` (Start in:
  `E:\programirane\BatteryAlarm\Debug`); that exe was renamed to `BatteryAlarm-2019-old.exe`.
  Editing/deleting the all-users shortcut needs admin.
- The Dec 22-25 2026 crashes were all the old 2019 exe (same `sfml-window-d-2.dll` +0x9ed5 crash),
  not the fixed build. Check the faulting path/timestamp in the event log before assuming a new bug.
- The machine has VS 2022 Community (v143) **without the MFC component**, so the project cannot
  be built until "C++ MFC for latest build tools (x86 & x64)" is installed (and v140 installed or
  the project retargeted to v143; SFML vc14 binaries are ABI-compatible with v141–v143).

## Known pitfalls / history
- **Crash after running for some time (fixed Dec 2026).** Windows log (Dec 19 2026) showed
  `0xc0000005` in `sfml-window-d-2.dll` +0x9ed5 (debug STL `_Adopt` on a freed `std::deque`),
  ~12 s after unplugging AC, while the warning window was open. Cause:
  `sf::Window::pollEvent()` -> `WindowImplWin32::processEvents()` runs
  `PeekMessageW(NULL, ...)` + `DispatchMessageW` for **all** thread messages, so the dialog's
  `WM_TIMER` was dispatched inside `pollEvent()`. The nested `OnTimer` called
  `m_sfwChangePowerMessage.close()` (deletes the `WindowImpl`), and the outer `popEvent()` then
  used the freed object. Fix: `m_bInOnTimer` re-entrance guard in `OnTimer`; `OnExit` is deferred
  (`m_bExitPending`) if chosen while `OnTimer` runs. Rule: never call SFML window functions
  from handlers that can be reached from inside another SFML call without such a guard.
- Was `if (nIDEvent = m_tWindowRefresh.id)` (assignment). Behaviour kept (block runs every tick),
  now written explicitly.
- Release config linked `sfml-window-d.lib` (debug) with release libs -> mixed debug/release
  SFML + CRT in one process. Fixed to `sfml-window.lib`.
- MessageBox calls inside `OnTimer`/`OnPowerBroadcast` start nested modal loops; timers keep
  firing inside them (now harmless for `OnTimer` thanks to the guard).
- **App gone with no crash record (Dec 27-28 2026).** The new build stopped overnight with
  no WER report, no dump in `C:\CrashDumps` (LocalDumps was on), no reboot, sign-out or
  Defender action in the logs. So the process most likely ended normally. The silent normal
  exits were: Enter (IDOK) or Esc / X / Alt+F4 / WM_CLOSE (IDCANCEL) on the main dialog, which
  end `DoModal` and quit the app. Now `OnOK` does nothing and `OnCancel` minimizes to tray;
  only the tray menu's Exit quits. Not proven which key did it; the log below will show.
- **Log file:** `BatteryAlarm.log` next to the exe (rolls to `.log.old` past 1 MB). It records
  start (exe path, build time), power changes, warning window open/close and why, suspend/
  resume, every exit path, session end, explorer restarts, a heartbeat every 30 min with memory
  and handle counts, and last words for unhandled exceptions, `terminate`, `abort`, pure call
  and invalid CRT parameters. If the app vanishes and the last line is a normal heartbeat with
  nothing after it, it was killed from outside (e.g. Task Manager) or died without any handler
  running.
- **Found (Dec 31 2026): the app was closed by the Claude desktop app's auto-update.** The log
  ended on Dec 30 03:05:09 with WM_QUERYENDSESSION and nothing after it, during a Restart
  Manager session while the Claude app (MSIX) updated itself (03:00-03:05). The Dec 27-28 stop
  matches a Claude update too (Dec 28 05:43-05:54). Both runs were started from a shell inside
  the Claude app, so they lived in its process tree and were closed with it. Start the app
  yourself (Startup shortcut / double-click), or from a script via
  `explorer.exe "<shortcut>"`, never as a child of another app. The app now also calls
  `RegisterApplicationRestart`, so Windows restarts it after an installer or update closes it,
  and logs the WM_QUERYENDSESSION reason.
- `OnMinimize` loads the menu once and re-adds the tray icon if explorer.exe restarts
  (`TaskbarCreated`). There is still no "restore from tray" path.
- Tray tooltip is "My Icon" and `IDM_MENU1` is a placeholder (from the TrayMin sample it was based on).

## Testing the crash fix
Build Debug, run from a folder with the DLLs/wav/png, minimise to tray, unplug AC: the
window must appear and play the sound. Close it with Esc or X, and also by re-plugging AC;
repeat several times (and after sleep/resume). Before the fix, closing it could crash.
