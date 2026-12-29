#pragma once
// Settings window: a plain Win32 window hosting WebView2 which shows settings.html.
#include <windows.h>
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

// Writes one key to settings.ini. Booleans are saved as true or false.
static void SaveSettingRaw(const std::wstring& key, const std::wstring& val) {
    WritePrivateProfileStringW(L"settings", key.c_str(), val.c_str(), SettingsPath().c_str());
}

// Very small reader for the flat JSON the page sends: {"cmd":"apply","values":{"k":v,...}}
static void ApplyFromJson(const std::wstring& js) {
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
    s += L"});";
    return s;
}

static std::wstring HtmlPath() { return ExeDir() + L"settings.html"; }

// Writes the embedded settings.html next to the exe on first run.
static void EnsureHtmlFile() {
    std::wstring p = HtmlPath();
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w;
    WriteFile(h, g_settingsHtml, g_settingsHtmlLen, &w, nullptr);
    CloseHandle(h);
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
    case WM_CLOSE:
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
        wc.hbrBackground = CreateSolidBrush(RGB(31, 31, 31));
        wc.hIcon = LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
        RegisterClassW(&wc);
        reg = true;
    }
    int w = 960, h = 640;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    g_setWnd = CreateWindowExW(0, L"TaskbarStatsSettings", L"Taskbar Stats Settings",
                               WS_OVERLAPPEDWINDOW, x, y, w, h,
                               nullptr, nullptr, inst, nullptr);
    ShowWindow(g_setWnd, SW_SHOW);
    UpdateWindow(g_setWnd);

    std::wstring userData = ExeDir() + L"webview_data";
    HWND wnd = g_setWnd;
    CreateCoreWebView2EnvironmentWithOptions(
        nullptr, userData.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [wnd](HRESULT, ICoreWebView2Environment* env) -> HRESULT {
                if (!env || !IsWindow(wnd)) return S_OK;
                env->CreateCoreWebView2Controller(wnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [wnd](HRESULT, ICoreWebView2Controller* ctl) -> HRESULT {
                            if (!ctl || !IsWindow(wnd)) return S_OK;
                            g_wvController = ctl;
                            g_wvController->get_CoreWebView2(&g_wv);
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
                                    [](ICoreWebView2* sender, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                                        sender->ExecuteScript(BuildLoadScript().c_str(), nullptr);
                                        return S_OK;
                                    }).Get(), nullptr);
                            g_wv->Navigate((L"file:///" + HtmlPath()).c_str());
                            return S_OK;
                        }).Get());
                return S_OK;
            }).Get());
}
