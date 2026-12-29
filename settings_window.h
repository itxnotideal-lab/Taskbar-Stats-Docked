#pragma once
// Settings window: a plain Win32 window hosting WebView2 which shows settings.html.
#include <windows.h>
#include <dwmapi.h>
#include <wrl.h>
#include <string>
#include <vector>
#include <map>
#include "WebView2.h"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

extern const unsigned char g_settingsHtml[];
extern const unsigned int g_settingsHtmlLen;

static HWND g_setWnd = nullptr;
static ComPtr<ICoreWebView2Controller> g_wvController;
static ComPtr<ICoreWebView2> g_wv;

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_CAPTION_COLOR
#define DWMWA_CAPTION_COLOR 35
#endif
#ifndef DWMWA_TEXT_COLOR
#define DWMWA_TEXT_COLOR 36
#endif

// Writes one key to settings.ini. Booleans are saved as true or false.
static void SaveSettingRaw(const std::wstring& key, const std::wstring& val) {
    WritePrivateProfileStringW(L"settings", key.c_str(), val.c_str(), SettingsPath().c_str());
}

// Reads a string field like "names":"a;b" from the flat JSON, with simple escapes.
static std::wstring JsonString(const std::wstring& js, const wchar_t* key) {
    std::wstring pat = std::wstring(L"\"") + key + L"\"";
    size_t p = js.find(pat);
    if (p == std::wstring::npos) return L"";
    p = js.find(L':', p);
    if (p == std::wstring::npos) return L"";
    p++;
    while (p < js.size() && js[p] == L' ') p++;
    std::wstring out;
    if (p < js.size() && js[p] == L'"') {
        size_t e = p + 1;
        while (e < js.size() && js[e] != L'"') {
            if (js[e] == L'\\' && e + 1 < js.size()) e++;
            out += js[e];
            e++;
        }
    } else {
        size_t e = p;
        while (e < js.size() && js[e] != L',' && js[e] != L'}') out += js[e++];
    }
    return out;
}

// Sends the adapter names to the page as a JavaScript array.
static void SendAdapterList() {
    if (!g_wv) return;
    std::wstring s = L"window.loadAdapters([";
    bool first = true;
    for (auto& kv : GetRealAdapters()) {
        if (!first) s += L",";
        first = false;
        std::wstring e;
        for (wchar_t ch : kv.second) { if (ch == L'"' || ch == L'\\') e += L'\\'; e += ch; }
        s += L"\"" + e + L"\"";
    }
    s += L"]);";
    g_wv->ExecuteScript(s.c_str(), nullptr);
}

// Very small reader for the flat JSON the page sends.
//   {"cmd":"apply","values":{"k":v,...}}
//   {"cmd":"scan"}
//   {"cmd":"adapter","mode":2,"names":"ethernet;wi-fi 2"}
static void ApplyFromJson(const std::wstring& js) {
    std::wstring cmd = JsonString(js, L"cmd");
    if (cmd == L"scan") {
        SendAdapterList();
        return;
    }
    if (cmd == L"adapter") {
        int mode = _wtoi(JsonString(js, L"mode").c_str());
        std::wstring names = JsonString(js, L"names");
        if (mode < 0 || mode > 2) mode = 0;
        if (mode != 2) names.clear();
        // The bar reads these two lines of state.ini. Lower case, as it expects.
        g_adNames.clear();
        for (auto ch : names) g_adNames += (WCHAR)towlower(ch);
        g_adMode = mode;
        Wh_SetIntValue(L"adMode", g_adMode);
        Wh_SetStringValue(L"adNames", g_adNames.c_str());
        return;
    }
    size_t p = js.find(L"\"values\"");
    if (p == std::wstring::npos) return;
    p = js.find(L'{', p);
    if (p == std::wstring::npos) return;
    p++;
    while (p < js.size()) {
        size_t q1 = js.find(L'"', p);
        if (q1 == std::wstring::npos) break;
        size_t q2 = js.find(L'"', q1 + 1);
        if (q2 == std::wstring::npos) break;
        std::wstring key = js.substr(q1 + 1, q2 - q1 - 1);
        size_t c = js.find(L':', q2);
        if (c == std::wstring::npos) break;
        c++;
        while (c < js.size() && js[c] == L' ') c++;
        std::wstring val;
        size_t end;
        if (js[c] == L'"') {
            size_t e = c + 1;
            while (e < js.size() && js[e] != L'"') {
                if (js[e] == L'\\' && e + 1 < js.size()) e++;
                val += js[e];
                e++;
            }
            end = e + 1;
        } else {
            end = c;
            while (end < js.size() && js[end] != L',' && js[end] != L'}') end++;
            val = js.substr(c, end - c);
        }
        SaveSettingRaw(key, val);
        p = end;
        if (p < js.size() && js[p] == L'}') break;
    }
}

// Builds the script that fills the page with the saved values.
static std::wstring BuildLoadScript() {
    static const wchar_t* keys[] = {
        L"side",L"offsetX",L"offsetY",L"height",L"fontName",L"fontWeight",
        L"textRed",L"textGreen",L"textBlue",L"labelRed",L"labelGreen",L"labelBlue",
        L"valueSize",L"labelSize",L"iconScale",L"padding",L"rightPadding",L"itemGap",
        L"iconGap",L"valueOffsetY",L"labelOffsetY",L"showCpu",L"showMemory",L"showSend",
        L"showReceive",L"unit",L"flyout",L"flyoutWidth",L"graphHeight",
        L"limitSendEnabled",L"limitSendValue",L"limitRecvEnabled",L"limitRecvValue",
        L"showToday",L"showMonth",L"placement",L"floatMonitor",L"floatCorner",
        L"floatOpacity",L"floatMargin",L"floatRed",L"floatGreen",L"floatBlue",
        L"floatRadius",L"floatPadLeft",L"floatPadRight",L"floatPadTop",L"floatPadBottom",
        L"floatPadAll",L"tbPadTop",L"tbPadBottom",L"tbPadAll"
    };
    static const wchar_t* textKeys[] = { L"side",L"fontName",L"fontWeight",L"unit",
        L"placement",L"floatMonitor",L"floatCorner" };
    static const wchar_t* boolKeys[] = { L"showCpu",L"showMemory",L"showSend",L"showReceive",
        L"flyout",L"limitSendEnabled",L"limitRecvEnabled",L"showToday",L"showMonth" };
    std::wstring s = L"window.loadSettings({";
    bool first = true;
    for (auto k : keys) {
        std::wstring v = ReadSetting(k);
        bool isText = false, isBool = false;
        for (auto t : textKeys) if (!wcscmp(t, k)) isText = true;
        for (auto b : boolKeys) if (!wcscmp(b, k)) isBool = true;
        if (!first) s += L",";
        first = false;
        s += L"\""; s += k; s += L"\":";
        if (isBool) {
            s += (v == L"true" || v == L"1") ? L"true" : L"false";
        } else if (isText) {
            std::wstring e;
            for (wchar_t ch : v) { if (ch == L'"' || ch == L'\\') e += L'\\'; e += ch; }
            s += L"\"" + e + L"\"";
        } else {
            s += std::to_wstring(_wtoi(v.c_str()));
        }
    }
    // The adapter choice lives in state.ini, not settings.ini.
    {
        s += L",\"adMode\":" + std::to_wstring(Wh_GetIntValue(L"adMode", 0));
        WCHAR nb[1024];
        nb[0] = 0;
        Wh_GetStringValue(L"adNames", nb, 1024);
        std::wstring e;
        for (WCHAR* q = nb; *q; q++) { if (*q == L'"' || *q == L'\\') e += L'\\'; e += *q; }
        s += L",\"adNames\":\"" + e + L"\"";
    }
    s += L"});";
    return s;
}

static std::wstring HtmlPath() { return ExeDir() + L"settings.html"; }

// Writes the embedded settings.html next to the exe each time the window opens.
static void EnsureHtmlFile() {
    std::wstring p = HtmlPath();
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w;
    WriteFile(h, g_settingsHtml, g_settingsHtmlLen, &w, nullptr);
    CloseHandle(h);
}

// Dark title bar, matching the page colors.
static void DarkTitleBar(HWND hwnd) {
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    COLORREF cap = RGB(25, 25, 25);
    COLORREF txt = RGB(235, 235, 235);
    DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &cap, sizeof(cap));
    DwmSetWindowAttribute(hwnd, DWMWA_TEXT_COLOR, &txt, sizeof(txt));
}

// Window size and position are remembered in state.ini.
static void SaveWindowRect(HWND hwnd) {
    WINDOWPLACEMENT wp = {};
    wp.length = sizeof(wp);
    if (!GetWindowPlacement(hwnd, &wp)) return;
    RECT r = wp.rcNormalPosition;
    Wh_SetIntValue(L"setWinX", r.left);
    Wh_SetIntValue(L"setWinY", r.top);
    Wh_SetIntValue(L"setWinW", r.right - r.left);
    Wh_SetIntValue(L"setWinH", r.bottom - r.top);
    Wh_SetIntValue(L"setWinMax", wp.showCmd == SW_SHOWMAXIMIZED ? 1 : 0);
}

static LRESULT CALLBACK SetProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE:
        if (g_wvController) {
            RECT r;
            GetClientRect(hwnd, &r);
            g_wvController->put_Bounds(r);
        }
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = 720;
        mm->ptMinTrackSize.y = 480;
        return 0;
    }
    case WM_CLOSE:
        SaveWindowRect(hwnd);
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (g_wvController) { g_wvController->Close(); g_wvController.Reset(); }
        g_wv.Reset();
        g_setWnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void OpenSettingsWindow(HINSTANCE inst) {
    if (g_setWnd) {
        if (IsIconic(g_setWnd)) ShowWindow(g_setWnd, SW_RESTORE);
        ShowWindow(g_setWnd, SW_SHOW);
        SetForegroundWindow(g_setWnd);
        return;
    }
    EnsureHtmlFile();
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = SetProc;
        wc.hInstance = inst;
        wc.lpszClassName = L"TaskbarStatsSettings";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(RGB(31, 31, 31));
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
        if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
        RegisterClassW(&wc);
        reg = true;
    }
    int w = Wh_GetIntValue(L"setWinW", 960);
    int h = Wh_GetIntValue(L"setWinH", 640);
    int x = Wh_GetIntValue(L"setWinX", -32768);
    int y = Wh_GetIntValue(L"setWinY", -32768);
    if (w < 720) w = 720;
    if (h < 480) h = 480;
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    bool off = (x == -32768) || x < vx - 50 || y < vy - 50 || x > vx + vw - 100 || y > vy + vh - 100;
    if (off) {
        x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
        y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    }
    g_setWnd = CreateWindowExW(0, L"TaskbarStatsSettings", L"Taskbar Stats Settings",
                               WS_OVERLAPPEDWINDOW, x, y, w, h,
                               nullptr, nullptr, inst, nullptr);
    DarkTitleBar(g_setWnd);
    // Stay hidden until the page is ready, so there is no white flash.
    bool wasMaxEarly = Wh_GetIntValue(L"setWinMax", 0) != 0;
    HWND wnd = g_setWnd;
    bool wasMax = Wh_GetIntValue(L"setWinMax", 0) != 0;
    ShowWindow(g_setWnd, wasMaxEarly ? SW_SHOWMAXIMIZED : SW_SHOW);

    std::wstring userData = ExeDir() + L"webview_data";
    CreateCoreWebView2EnvironmentWithOptions(
        nullptr, userData.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [wnd, wasMax](HRESULT, ICoreWebView2Environment* env) -> HRESULT {
                if (!IsWindow(wnd)) return S_OK;
                if (!env) { ShowWindow(wnd, SW_SHOW); return S_OK; }
                env->CreateCoreWebView2Controller(wnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [wnd, wasMax](HRESULT, ICoreWebView2Controller* ctl) -> HRESULT {
                            if (!IsWindow(wnd)) return S_OK;
                            if (!ctl) { ShowWindow(wnd, SW_SHOW); return S_OK; }
                            g_wvController = ctl;
                            g_wvController->get_CoreWebView2(&g_wv);
                            ComPtr<ICoreWebView2Controller2> c2;
                            if (SUCCEEDED(g_wvController.As(&c2)) && c2) {
                                COREWEBVIEW2_COLOR bg = { 255, 31, 31, 31 };
                                c2->put_DefaultBackgroundColor(bg);
                            }
                            RECT r;
                            GetClientRect(wnd, &r);
                            g_wvController->put_Bounds(r);
                            g_wv->add_WebMessageReceived(
                                Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                                    [](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) -> HRESULT {
                                        LPWSTR raw = nullptr;
                                        if (SUCCEEDED(a->TryGetWebMessageAsString(&raw)) && raw) {
                                            ApplyFromJson(raw);
                                            CoTaskMemFree(raw);
                                        }
                                        return S_OK;
                                    }).Get(), nullptr);
                            g_wv->add_NavigationCompleted(
                                Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                    [wnd, wasMax](ICoreWebView2* sender, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                                        sender->ExecuteScript(BuildLoadScript().c_str(), nullptr);
                                        if (IsWindow(wnd) && !IsWindowVisible(wnd)) {
                                            ShowWindow(wnd, wasMax ? SW_SHOWMAXIMIZED : SW_SHOW);
                                            SetForegroundWindow(wnd);
                                        }
                                        return S_OK;
                                    }).Get(), nullptr);
                            g_wv->Navigate((L"file:///" + HtmlPath()).c_str());
                            return S_OK;
                        }).Get());
                return S_OK;
            }).Get());
}
