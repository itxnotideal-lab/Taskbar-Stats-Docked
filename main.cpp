#define INITGUID
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include "shim.h"
#include "mod.wh.cpp"
#include "settings_window.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "tdh.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "dwmapi.lib")

static const UINT WM_TRAY = WM_APP + 1;
static UINT g_taskbarCreated = 0;
static NOTIFYICONDATAW g_nid = {};
static FILETIME g_lastWrite = {};
static HINSTANCE g_inst = nullptr;

// Two scheduled tasks: the normal app, and the helper that runs ETW as admin.
static const wchar_t* TASK_NAME = L"TaskbarStatsDocked";
static const wchar_t* HELPER_TASK = L"TaskbarStatsDockedHelper";

static void EnsureSettingsFile() {
    std::wstring path = SettingsPath();
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    for (auto& d : g_defaults)
        WritePrivateProfileStringW(L"settings", d.key, d.value, path.c_str());
}

static bool SettingsChanged() {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(SettingsPath().c_str(), GetFileExInfoStandard, &a))
        return false;
    if (CompareFileTime(&a.ftLastWriteTime, &g_lastWrite) == 0) return false;
    g_lastWrite = a.ftLastWriteTime;
    return true;
}

// Runs schtasks.exe hidden and returns its exit code.
static DWORD RunSchtasks(const std::wstring& args) {
    std::wstring cmd = L"schtasks.exe " + args;
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return 9999;
    WaitForSingleObject(pi.hProcess, 15000);
    DWORD code = 9999;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return code;
}

static bool IsElevated() {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    TOKEN_ELEVATION e = {};
    DWORD n = 0;
    bool r = GetTokenInformation(tok, TokenElevation, &e, sizeof(e), &n) && e.TokenIsElevated;
    CloseHandle(tok);
    return r;
}

static bool AutostartEnabled() {
    return RunSchtasks(std::wstring(L"/Query /TN ") + TASK_NAME) == 0;
}

// The normal app task runs with the normal user rights, so the cube keeps working.
// The helper task runs with the highest rights, only for ETW.
// Creating the highest-rights task needs admin once. If the app is not elevated,
// the helper task is simply skipped, and the bar still works without per app speed.
static void SetAutostart(bool on) {
    if (on) {
        WCHAR p[MAX_PATH];
        GetModuleFileNameW(nullptr, p, MAX_PATH);
        std::wstring a = std::wstring(L"/Create /F /RL LIMITED /SC ONLOGON /TN ") +
                         TASK_NAME + L" /TR \"\\\"" + p + L"\\\"\"";
        RunSchtasks(a);
        std::wstring h = std::wstring(L"/Create /F /RL HIGHEST /SC ONLOGON /TN ") +
                         HELPER_TASK + L" /TR \"\\\"" + p + L"\\\" --etw-helper\"";
        RunSchtasks(h);
    } else {
        RunSchtasks(std::wstring(L"/Delete /F /TN ") + TASK_NAME);
        RunSchtasks(std::wstring(L"/Delete /F /TN ") + HELPER_TASK);
    }
}

// If the tasks exist but point to an old exe location, rewrite them for this location.
static void RefreshAutostartPath() {
    if (AutostartEnabled()) SetAutostart(true);
}

// Asks the helper task to start. This works without admin because the task already exists.
// The helper has its own mutex, so a second start does nothing.
static void StartHelperTask() {
    RunSchtasks(std::wstring(L"/Run /TN ") + HELPER_TASK);
}

static void AddTrayIcon(HWND hwnd) {
    g_nid = {};
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    if (!g_nid.hIcon) g_nid.hIcon = LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
    wcscpy(g_nid.szTip, L"Taskbar Stats");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}

static LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == g_taskbarCreated) {
        // Explorer restarted: put the tray icon back and make the bar reconnect.
        AddTrayIcon(hwnd);
        SetTimer(hwnd, 2, 1500, nullptr);
        return 0;
    }
    switch (msg) {
    case WM_TIMER:
        if (wp == 2) {
            // One shot, 1.5 s after Explorer came back: restart the bar cleanly.
            KillTimer(hwnd, 2);
            Wh_ModUninit();
            Wh_ModInit();
            return 0;
        }
        if (SettingsChanged()) Wh_ModSettingsChanged();
        return 0;
    case WM_TRAY:
        if (lp == WM_RBUTTONUP) {
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, 1, L"Open settings");
            bool wasOn = AutostartEnabled();
            AppendMenuW(m, MF_STRING | (wasOn ? MF_CHECKED : 0), 3, L"Start with Windows");
            AppendMenuW(m, MF_STRING, 4, L"Open settings file");
            AppendMenuW(m, MF_STRING, 2, L"Exit");
            POINT pt;
            GetCursorPos(&pt);
            SetForegroundWindow(hwnd);
            int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_BOTTOMALIGN,
                                     pt.x, pt.y, 0, hwnd, nullptr);
            PostMessageW(hwnd, WM_NULL, 0, 0);
            DestroyMenu(m);
            if (cmd == 1) OpenSettingsWindow(g_inst);
            if (cmd == 3) SetAutostart(!wasOn);
            if (cmd == 4)
                ShellExecuteW(nullptr, L"open", SettingsPath().c_str(),
                              nullptr, nullptr, SW_SHOWNORMAL);
            if (cmd == 2) DestroyWindow(hwnd);
        } else if (lp == WM_LBUTTONDBLCLK) {
            OpenSettingsWindow(g_inst);
        }
        return 0;
    case WM_DESTROY:
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// Helper mode: admin process that only collects per app network data and sends it by pipe.
static int RunHelperMain() {
    HANDLE mx = CreateMutexW(nullptr, TRUE, L"TaskbarStatsDockedEtwHelper");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    g_etwLocal = true;
    RunEtwHelper();
    CloseHandle(mx);
    return 0;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    g_inst = inst;
    SetProcessDPIAware();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // Same exe, started with --etw-helper by the helper task.
    if (wcsstr(GetCommandLineW(), L"--etw-helper")) return RunHelperMain();

    HANDLE mx = CreateMutexW(nullptr, TRUE, L"TaskbarStatsDockedStandalone");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    // The bar itself never needs admin. If someone starts it elevated, it still
    // works, but then the cube may not get its mouse input, so run it normally.
    // ETW data comes from the helper by pipe.
    g_etwLocal = false;

    EnsureSettingsFile();
    SettingsChanged();
    RefreshAutostartPath();
    StartHelperTask();
    if (!Wh_ModInit()) return 1;

    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc = {};
    wc.lpfnWndProc = MainProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"TaskbarStatsMain";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0,
                                nullptr, nullptr, inst, nullptr);
    AddTrayIcon(hwnd);
    SetTimer(hwnd, 1, 2000, nullptr);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    g_pipeStop = true;
    Wh_ModUninit();
    CloseHandle(mx);
    return 0;
}
