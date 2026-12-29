#pragma once
// Replaces the Windhawk API with plain ini files.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string>
#include "defaults.h"

static std::wstring ExeDir() {
    WCHAR p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    std::wstring s = p;
    return s.substr(0, s.find_last_of(L'\\') + 1);
}
static std::wstring SettingsPath() { return ExeDir() + L"settings.ini"; }
static std::wstring StatePath() { return ExeDir() + L"state.ini"; }

static bool DefaultFor(PCWSTR name, std::wstring* out) {
    for (auto& d : g_defaults)
        if (!wcscmp(d.key, name)) { *out = d.value; return true; }
    return false;
}

static std::wstring ReadSetting(PCWSTR name) {
    WCHAR buf[512];
    GetPrivateProfileStringW(L"settings", name, L"<unset>", buf, 512,
                             SettingsPath().c_str());
    if (!wcscmp(buf, L"<unset>")) {
        std::wstring d;
        if (DefaultFor(name, &d)) return d;
        return L"";
    }
    return buf;
}

static int Wh_GetIntSetting(PCWSTR name) {
    std::wstring v = ReadSetting(name);
    if (v == L"true") return 1;
    if (v == L"false") return 0;
    return _wtoi(v.c_str());
}
static PCWSTR Wh_GetStringSetting(PCWSTR name) {
    return _wcsdup(ReadSetting(name).c_str());
}
static void Wh_FreeStringSetting(PCWSTR s) { free((void*)s); }

static int Wh_GetIntValue(PCWSTR name, int def) {
    return (int)GetPrivateProfileIntW(L"state", name, (UINT)def, StatePath().c_str());
}
static BOOL Wh_SetIntValue(PCWSTR name, int v) {
    WCHAR b[32];
    swprintf(b, 32, L"%d", v);
    return WritePrivateProfileStringW(L"state", name, b, StatePath().c_str());
}
static size_t Wh_GetStringValue(PCWSTR name, PWSTR buf, size_t n) {
    GetPrivateProfileStringW(L"state", name, L"", buf, (DWORD)n, StatePath().c_str());
    return wcslen(buf);
}
static BOOL Wh_SetStringValue(PCWSTR name, PCWSTR v) {
    return WritePrivateProfileStringW(L"state", name, v, StatePath().c_str());
}
static BOOL Wh_SetBinaryValue(PCWSTR name, const void* data, size_t size) {
    std::wstring h;
    const BYTE* p = (const BYTE*)data;
    WCHAR t[3];
    for (size_t i = 0; i < size; i++) {
        swprintf(t, 3, L"%02x", p[i]);
        h += t;
    }
    return WritePrivateProfileStringW(L"state", name, h.c_str(), StatePath().c_str());
}
static size_t Wh_GetBinaryValue(PCWSTR name, void* data, size_t size) {
    std::wstring h(size * 2 + 2, L'\0');
    GetPrivateProfileStringW(L"state", name, L"", &h[0], (DWORD)h.size(),
                             StatePath().c_str());
    if (wcslen(h.c_str()) != size * 2) return 0;
    BYTE* p = (BYTE*)data;
    for (size_t i = 0; i < size; i++) {
        WCHAR t[3] = { h[i * 2], h[i * 2 + 1], 0 };
        p[i] = (BYTE)wcstoul(t, nullptr, 16);
    }
    return size;
}
static void Wh_Log(PCWSTR fmt, ...) {
    WCHAR b[512];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(b, 511, fmt, ap);
    va_end(ap);
    b[511] = 0;
    OutputDebugStringW(b);
}