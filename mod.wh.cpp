// ==WindhawkMod==
// @id              taskbar-stats-docked
// @name            Taskbar Stats Docked
// @description     CPU, memory and network stats docked inside the Windows 11 taskbar, with per app speed limit icon
// @version         1.3.0
// @author          you
// @include         windhawk.exe
// @compilerOptions -lgdi32 -luser32 -liphlpapi -lpdh -ladvapi32 -ltdh -lole32 -lshell32 -lpsapi -lcomctl32
// ==/WindhawkMod==

// ==WindhawkModSettings==
/*
- side: left
  $name: Where to sit in the taskbar
  $options:
  - left: Left, next to the Start button side
  - right: Right, left of the notification area
- offsetX: 8
  $name: Distance from that edge (px)
- offsetY: 0
  $name: Vertical nudge (px, negative = up)
- height: 0
  $name: Height (px), 0 = same as the taskbar
- fontName: Segoe UI
  $name: Font
- fontWeight: semibold
  $name: Value text weight
  $options:
  - normal: Normal
  - medium: Medium
  - semibold: Semi-bold
  - bold: Bold
- textRed: 245
  $name: Value text red (0-255)
- textGreen: 245
  $name: Value text green (0-255)
- textBlue: 245
  $name: Value text blue (0-255)
- labelRed: 200
  $name: Label text red (0-255)
- labelGreen: 195
  $name: Label text green (0-255)
- labelBlue: 190
  $name: Label text blue (0-255)
- valueSize: 13
  $name: Value text size (px)
- labelSize: 10
  $name: Label text size (px)
- iconScale: 80
  $name: Icon size (percent)
- padding: 8
  $name: Taskbar mode padding, left (px)
- rightPadding: 8
  $name: Taskbar mode padding, right (px)
- itemGap: 18
  $name: Gap between items (px)
- iconGap: 6
  $name: Gap between icon and text (px)
- valueOffsetY: 0
  $name: Value text vertical offset (px)
- labelOffsetY: 0
  $name: Label text vertical offset (px)
- showCpu: true
  $name: Show CPU
- showMemory: true
  $name: Show memory
- showSend: true
  $name: Show upload speed
- showReceive: true
  $name: Show download speed
- unit: bytes
  $name: Speed unit
  $options:
  - bytes: Bytes (KB/s, MB/s)
  - bits: Bits (Kbps, Mbps)
- flyout: true
  $name: Click an item to open the detail flyout
- flyoutWidth: 340
  $name: Flyout width (px)
- graphHeight: 110
  $name: Flyout graph height (px)
- limitSendEnabled: false
  $name: Upload limit, show app icon (default off)
- limitSendValue: 1500
  $name: Upload limit value (KB/s)
- limitRecvEnabled: false
  $name: Download limit, show app icon (default off)
- limitRecvValue: 1500
  $name: Download limit value (KB/s)
- showToday: true
  $name: Show today's traffic item
- showMonth: true
  $name: Show this month's traffic item
- placement: taskbar
  $name: Where to show the bar
  $options:
  - taskbar: Inside the taskbar (default)
  - floating: Floating on screen with a background
- floatMonitor: primary
  $name: Floating mode, which monitor (numbered left to right)
  $options:
  - primary: Primary monitor
  - m1: Monitor 1 (leftmost)
  - m2: Monitor 2
  - m3: Monitor 3
  - m4: Monitor 4
- floatCorner: topright
  $name: Floating mode, which corner
  $options:
  - topleft: Top left
  - topright: Top right
  - bottomleft: Bottom left
  - bottomright: Bottom right
- floatOpacity: 235
  $name: Floating background opacity (40-255)
- floatMargin: 8
  $name: Floating distance from the screen edge (px)
- floatRed: 28
  $name: Floating background red (0-255)
- floatGreen: 28
  $name: Floating background green (0-255)
- floatBlue: 28
  $name: Floating background blue (0-255)
- floatRadius: 10
  $name: Floating corner roundness (px, 0 = square)
- floatPadLeft: 10
  $name: Floating padding, left (px)
- floatPadRight: 10
  $name: Floating padding, right (px)
- floatPadTop: 6
  $name: Floating padding, top (px)
- floatPadBottom: 6
  $name: Floating padding, bottom (px)
- floatPadAll: -1
  $name: Floating padding, all four sides at once (-1 = off)
- tbPadTop: 0
  $name: Taskbar mode padding, top (px)
- tbPadBottom: 0
  $name: Taskbar mode padding, bottom (px)
- tbPadAll: -1
  $name: Taskbar mode padding, all four sides at once (-1 = off)
*/
// ==/WindhawkModSettings==

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <pdh.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initguid.h>
#include <evntrace.h>
#include <evntcons.h>
#include <shellapi.h>
#include <psapi.h>
#include <commctrl.h>
#include <wctype.h>
#include <map>
#include <vector>
#include <algorithm>
#include <string>
#include <mutex>

static struct {
    int side, offX, offY, h;
    int valueSize, labelSize, iconScale, padL, padR, itemGap, iconGap;
    int valueDy, labelDy, fontWeight;
    int txtR, txtG, txtB, lblR, lblG, lblB;
    int flyW, graphH;
    bool showCpu, showMem, showSend, showRecv, flyout, bytesUnit;
    bool limSendOn, limRecvOn;
    double limSendBps, limRecvBps;
    WCHAR font[64];
} g;

static double g_cpu = 0, g_mem = 0, g_up = 0, g_down = 0;
static PDH_HQUERY g_q;
static PDH_HCOUNTER g_cpuCounter;
static ULONGLONG g_lastIn, g_lastOut, g_lastTick;
static MEMORYSTATUSEX g_ms;

static HWND g_ctl, g_bar, g_tray;
static HANDLE g_thread, g_ready;
static volatile bool g_dirty = true;
static volatile bool g_forceHidden = false;

// ---------------- Per app network speed through ETW ----------------

DEFINE_GUID(KernelNetworkGuid, 0x7dd42a49, 0x5329, 0x4832,
            0x8d, 0xfd, 0x43, 0xd9, 0x79, 0x15, 0x3a, 0x88);

struct ProcBytes { ULONGLONG up = 0, down = 0; };

static std::mutex g_etwLock;
static std::map<DWORD, ProcBytes> g_etwBytes;
static TRACEHANDLE g_etwSession = 0, g_etwTrace = INVALID_PROCESSTRACE_HANDLE;
static HANDLE g_etwThread = nullptr;
static WCHAR g_sessionName[64];
static EVENT_TRACE_PROPERTIES* g_etwProps = nullptr;
static ULONGLONG g_lastPerApp = 0;

struct TopApp {
    DWORD pid = 0;
    double bps = 0;
    HICON icon = nullptr;
    WCHAR exe[MAX_PATH] = {};
};
static TopApp g_topUp, g_topDown;
static std::map<std::wstring, HICON> g_iconCache;

static void WINAPI EtwCallback(PEVENT_RECORD ev) {
    if (!IsEqualGUID(ev->EventHeader.ProviderId, KernelNetworkGuid)) return;
    USHORT id = ev->EventHeader.EventDescriptor.Id;
    bool send = (id == 10 || id == 26 || id == 42 || id == 58);
    bool recv = (id == 11 || id == 27 || id == 43 || id == 59);
    if (!send && !recv) return;
    if (ev->UserDataLength < 8) return;
    const BYTE* d = (const BYTE*)ev->UserData;
    DWORD pid = *(const DWORD*)d;
    DWORD size = *(const DWORD*)(d + 4);
    std::lock_guard<std::mutex> lk(g_etwLock);
    ProcBytes& pb = g_etwBytes[pid];
    if (send) pb.up += size; else pb.down += size;
}

static DWORD WINAPI EtwThread(LPVOID) {
    EVENT_TRACE_LOGFILEW lf = {};
    lf.LoggerName = g_sessionName;
    lf.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
    lf.EventRecordCallback = EtwCallback;
    g_etwTrace = OpenTraceW(&lf);
    if (g_etwTrace == INVALID_PROCESSTRACE_HANDLE) {
        Wh_Log(L"OpenTrace failed: %lu", GetLastError());
        return 1;
    }
    ProcessTrace(&g_etwTrace, 1, nullptr, nullptr);
    return 0;
}

static void StopEtwByName(const WCHAR* name) {
    size_t sz = sizeof(EVENT_TRACE_PROPERTIES) + 1024;
    EVENT_TRACE_PROPERTIES* p = (EVENT_TRACE_PROPERTIES*)calloc(1, sz);
    if (!p) return;
    p->Wnode.BufferSize = (ULONG)sz;
    p->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
    ControlTraceW(0, name, p, EVENT_TRACE_CONTROL_STOP);
    free(p);
}

static void StopEtw() {
    if (g_etwSession) StopEtwByName(g_sessionName);
    if (g_etwTrace != INVALID_PROCESSTRACE_HANDLE) CloseTrace(g_etwTrace);
    if (g_etwThread) {
        WaitForSingleObject(g_etwThread, 3000);
        CloseHandle(g_etwThread);
        g_etwThread = nullptr;
    }
    if (g_etwProps) { free(g_etwProps); g_etwProps = nullptr; }
    g_etwSession = 0;
    g_etwTrace = INVALID_PROCESSTRACE_HANDLE;
    for (auto& kv : g_iconCache) if (kv.second) DestroyIcon(kv.second);
    g_iconCache.clear();
}

static void StartEtw() {
    // One fixed name, so a leftover session is always stopped first.
    wcscpy(g_sessionName, L"TaskbarStatsDockedNet");
    StopEtwByName(g_sessionName);

    size_t sz = sizeof(EVENT_TRACE_PROPERTIES) + 1024;
    g_etwProps = (EVENT_TRACE_PROPERTIES*)calloc(1, sz);
    if (!g_etwProps) return;
    g_etwProps->Wnode.BufferSize = (ULONG)sz;
    g_etwProps->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    g_etwProps->Wnode.ClientContext = 1;
    g_etwProps->LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
    g_etwProps->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);

    ULONG rc = StartTraceW(&g_etwSession, g_sessionName, g_etwProps);
    if (rc != ERROR_SUCCESS) {
        Wh_Log(L"ETW StartTrace failed: %lu", rc);
        free(g_etwProps);
        g_etwProps = nullptr;
        g_etwSession = 0;
        return;
    }
    ULONG rc2 = EnableTraceEx2(g_etwSession, &KernelNetworkGuid,
                   EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                   TRACE_LEVEL_INFORMATION, 0, 0, 0, nullptr);
    if (rc2 != ERROR_SUCCESS) Wh_Log(L"ETW EnableTraceEx2 failed: %lu", rc2);
    g_etwThread = CreateThread(nullptr, 0, EtwThread, nullptr, 0, nullptr);
}

static bool g_etwLocal = true;
static volatile bool g_pipeStop = false;
static HANDLE g_pipeThread = nullptr;
static const wchar_t* ETW_PIPE = L"\\\\.\\pipe\\TaskbarStatsDockedEtw";

struct PipeRec { DWORD pid; ULONGLONG up; ULONGLONG down; };

static DWORD WINAPI PipeClientThread(LPVOID) {
    while (!g_pipeStop) {
        HANDLE h = CreateFileW(ETW_PIPE, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) { Sleep(1000); continue; }
        DWORD cnt = 0, got = 0;
        while (!g_pipeStop && ReadFile(h, &cnt, sizeof(cnt), &got, nullptr) && got == sizeof(cnt)) {
            if (cnt > 4096) break;
            std::vector<PipeRec> recs(cnt);
            DWORD need = cnt * sizeof(PipeRec);
            if (need && (!ReadFile(h, recs.data(), need, &got, nullptr) || got != need)) break;
            std::lock_guard<std::mutex> lk(g_etwLock);
            for (auto& r : recs) { g_etwBytes[r.pid].up += r.up; g_etwBytes[r.pid].down += r.down; }
        }
        CloseHandle(h);
    }
    return 0;
}

static void StartEtwPipeClient() {
    g_pipeStop = false;
    g_pipeThread = CreateThread(nullptr, 0, PipeClientThread, nullptr, 0, nullptr);
}

static void RunEtwHelper() {
    StartEtw();
    for (;;) {
        HANDLE p = CreateNamedPipeW(ETW_PIPE, PIPE_ACCESS_OUTBOUND,
                                    PIPE_TYPE_BYTE | PIPE_WAIT, 1, 65536, 65536, 0, nullptr);
        if (p == INVALID_HANDLE_VALUE) { Sleep(1000); continue; }
        if (ConnectNamedPipe(p, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED) {
            for (;;) {
                Sleep(1000);
                std::map<DWORD, ProcBytes> snap;
                { std::lock_guard<std::mutex> lk(g_etwLock); snap.swap(g_etwBytes); }
                std::vector<PipeRec> recs;
                for (auto& kv : snap) recs.push_back({kv.first, kv.second.up, kv.second.down});
                DWORD cnt = (DWORD)recs.size(), w = 0;
                if (!WriteFile(p, &cnt, sizeof(cnt), &w, nullptr)) break;
                if (cnt && !WriteFile(p, recs.data(), cnt * sizeof(PipeRec), &w, nullptr)) break;
            }
        }
        DisconnectNamedPipe(p);
        CloseHandle(p);
    }
}

static bool GetExePath(DWORD pid, WCHAR* out, DWORD n) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    DWORD len = n;
    bool ok = QueryFullProcessImageNameW(h, 0, out, &len) != 0;
    CloseHandle(h);
    return ok;
}

static HICON IconForExe(const WCHAR* exe) {
    auto it = g_iconCache.find(exe);
    if (it != g_iconCache.end()) return it->second;
    HICON small = nullptr;
    ExtractIconExW(exe, 0, nullptr, &small, 1);
    g_iconCache[exe] = small;
    return small;
}

// Picks the fastest app above the limit whose exe path can be read.
static void UpdatePerApp(double secs) {
    std::map<DWORD, ProcBytes> snap;
    {
        std::lock_guard<std::mutex> lk(g_etwLock);
        snap.swap(g_etwBytes);
    }
    TopApp bestUp, bestDown;
    for (auto& kv : snap) {
        DWORD pid = kv.first;
        if (pid == 0 || pid == 4) continue;
        double up = kv.second.up / secs;
        double down = kv.second.down / secs;
        bool wantUp = g.limSendOn && up > g.limSendBps && up > bestUp.bps;
        bool wantDown = g.limRecvOn && down > g.limRecvBps && down > bestDown.bps;
        if (!wantUp && !wantDown) continue;
        WCHAR path[MAX_PATH];
        if (!GetExePath(pid, path, MAX_PATH)) continue;
        if (wantUp) { bestUp.pid = pid; bestUp.bps = up; }
        if (wantDown) { bestDown.pid = pid; bestDown.bps = down; }
    }
    auto Fill = [](TopApp& t) {
        t.icon = nullptr;
        if (!t.pid) return;
        if (GetExePath(t.pid, t.exe, MAX_PATH)) t.icon = IconForExe(t.exe);
    };
    Fill(bestUp);
    Fill(bestDown);
    g_topUp = bestUp;
    g_topDown = bestDown;
}
static int g_adMode = 0;
static std::wstring g_adNames;
static bool g_showToday = true, g_showMonth = true;
static bool g_floating = false;
static volatile bool g_menuOpen = false;
static int g_floatMon = 0, g_floatCorner = 1, g_floatOpacity = 235, g_floatMargin = 8;
static int g_floatR = 28, g_floatG = 28, g_floatB = 28, g_floatRadius = 10;
static int g_floatPadL = 10, g_floatPadR = 10, g_floatPadT = 6, g_floatPadB = 6;
static int g_tbPadT = 0, g_tbPadB = 0;
static bool g_rgnSet = false;
static HWND g_tip = nullptr;
static int g_itemKind[6] = {};
static int g_itemL[6] = {}, g_itemR[6] = {};
static WCHAR g_tipText[320];

struct Totals { int day; int month; ULONGLONG today; ULONGLONG monthSum; };
static Totals g_tot = {};
static ULONGLONG g_session = 0, g_lastSave = 0;

static void LoadTotals() { Wh_GetBinaryValue(L"totals", &g_tot, sizeof(g_tot)); }
static void SaveTotals() { Wh_SetBinaryValue(L"totals", &g_tot, sizeof(g_tot)); }

static void AddTraffic(double din, double dout) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    int day = st.wYear * 10000 + st.wMonth * 100 + st.wDay;
    int month = st.wYear * 100 + st.wMonth;
    if (g_tot.month != month) { g_tot.month = month; g_tot.monthSum = 0; }
    if (g_tot.day != day) { g_tot.day = day; g_tot.today = 0; }
    ULONGLONG add = (ULONGLONG)(din + dout);
    g_tot.today += add;
    g_tot.monthSum += add;
    g_session += add;
    ULONGLONG now = GetTickCount64();
    if (now - g_lastSave > 30000) { SaveTotals(); g_lastSave = now; }
}

static void FormatBytes(ULONGLONG b, WCHAR* out, size_t n) {
    double d = (double)b;
    if (d >= 1e12) swprintf(out, n, L"%.2f TB", d / 1e12);
    else if (d >= 1e9) swprintf(out, n, L"%.2f GB", d / 1e9);
    else if (d >= 1e6) swprintf(out, n, L"%.1f MB", d / 1e6);
    else swprintf(out, n, L"%.1f KB", d / 1e3);
}

static void BuildTip(int kind) {
    g_tipText[0] = 0;
    if (kind < 2) return;
    const TopApp* t = kind == 2 ? &g_topUp : (kind == 3 ? &g_topDown : nullptr);
    if (t && t->icon) {
        const WCHAR* nm = wcsrchr(t->exe, L'\\');
        swprintf(g_tipText, 320, L"%s\n", nm ? nm + 1 : t->exe);
    }
    WCHAR a[32], b[32], c[32];
    FormatBytes(g_tot.today, a, 32);
    FormatBytes(g_tot.monthSum, b, 32);
    FormatBytes(g_session, c, 32);
    size_t len = wcslen(g_tipText);
    swprintf(g_tipText + len, 320 - len,
             L"Today: %s\nThis month: %s\nSince start: %s", a, b, c);
}

static int Clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void LoadSettings() {
    PCWSTR s = Wh_GetStringSetting(L"side");
    g.side = wcscmp(s, L"right") == 0 ? 1 : 0;
    Wh_FreeStringSetting(s);
    g.offX = Wh_GetIntSetting(L"offsetX");
    g.offY = Wh_GetIntSetting(L"offsetY");
    g.h = Clamp(Wh_GetIntSetting(L"height"), 0, 200);
    g.valueSize = Clamp(Wh_GetIntSetting(L"valueSize"), 8, 40);
    g.labelSize = Clamp(Wh_GetIntSetting(L"labelSize"), 6, 30);
    g.iconScale = Clamp(Wh_GetIntSetting(L"iconScale"), 40, 200);
    g.padL = Clamp(Wh_GetIntSetting(L"padding"), 0, 200);
    g.padR = Clamp(Wh_GetIntSetting(L"rightPadding"), 0, 200);
    g.itemGap = Clamp(Wh_GetIntSetting(L"itemGap"), 0, 100);
    g.iconGap = Clamp(Wh_GetIntSetting(L"iconGap"), 0, 50);
    g.valueDy = Wh_GetIntSetting(L"valueOffsetY");
    g.labelDy = Wh_GetIntSetting(L"labelOffsetY");
    g.showCpu = Wh_GetIntSetting(L"showCpu") != 0;
    g.showMem = Wh_GetIntSetting(L"showMemory") != 0;
    g.showSend = Wh_GetIntSetting(L"showSend") != 0;
    g.showRecv = Wh_GetIntSetting(L"showReceive") != 0;
    g.flyout = Wh_GetIntSetting(L"flyout") != 0;
    PCWSTR un = Wh_GetStringSetting(L"unit");
    g.bytesUnit = wcscmp(un, L"bits") != 0;
    Wh_FreeStringSetting(un);
    g.flyW = Clamp(Wh_GetIntSetting(L"flyoutWidth"), 260, 700);
    g.graphH = Clamp(Wh_GetIntSetting(L"graphHeight"), 60, 300);
    g.txtR = Clamp(Wh_GetIntSetting(L"textRed"), 0, 255);
    g.txtG = Clamp(Wh_GetIntSetting(L"textGreen"), 0, 255);
    g.txtB = Clamp(Wh_GetIntSetting(L"textBlue"), 0, 255);
    g.lblR = Clamp(Wh_GetIntSetting(L"labelRed"), 0, 255);
    g.lblG = Clamp(Wh_GetIntSetting(L"labelGreen"), 0, 255);
    g.lblB = Clamp(Wh_GetIntSetting(L"labelBlue"), 0, 255);
    PCWSTR fw = Wh_GetStringSetting(L"fontWeight");
    g.fontWeight = FW_SEMIBOLD;
    if (!wcscmp(fw, L"normal")) g.fontWeight = FW_NORMAL;
    else if (!wcscmp(fw, L"medium")) g.fontWeight = FW_MEDIUM;
    else if (!wcscmp(fw, L"bold")) g.fontWeight = FW_BOLD;
    Wh_FreeStringSetting(fw);
    PCWSTR f = Wh_GetStringSetting(L"fontName");
    wcsncpy(g.font, f, 63);
    g.font[63] = 0;
    Wh_FreeStringSetting(f);
    g.limSendOn = Wh_GetIntSetting(L"limitSendEnabled") != 0;
    g.limRecvOn = Wh_GetIntSetting(L"limitRecvEnabled") != 0;
    g.limSendBps = Clamp(Wh_GetIntSetting(L"limitSendValue"), 1, 10000000) * 1000.0;
    g.limRecvBps = Clamp(Wh_GetIntSetting(L"limitRecvValue"), 1, 10000000) * 1000.0;
    g_showToday = Wh_GetIntSetting(L"showToday") != 0;
    g_showMonth = Wh_GetIntSetting(L"showMonth") != 0;
    PCWSTR pl = Wh_GetStringSetting(L"placement");
    g_floating = !wcscmp(pl, L"floating");
    Wh_FreeStringSetting(pl);
    PCWSTR fm = Wh_GetStringSetting(L"floatMonitor");
    g_floatMon = (fm[0] == L'm' && fm[1] >= L'1' && fm[1] <= L'4') ? fm[1] - L'0' : 0;
    Wh_FreeStringSetting(fm);
    PCWSTR fc = Wh_GetStringSetting(L"floatCorner");
    g_floatCorner = !wcscmp(fc, L"topleft") ? 0 :
                    (!wcscmp(fc, L"bottomleft") ? 2 : (!wcscmp(fc, L"bottomright") ? 3 : 1));
    Wh_FreeStringSetting(fc);
    g_floatOpacity = Clamp(Wh_GetIntSetting(L"floatOpacity"), 40, 255);
    g_floatMargin = Clamp(Wh_GetIntSetting(L"floatMargin"), 0, 300);
    g_floatR = Clamp(Wh_GetIntSetting(L"floatRed"), 0, 255);
    g_floatG = Clamp(Wh_GetIntSetting(L"floatGreen"), 0, 255);
    g_floatB = Clamp(Wh_GetIntSetting(L"floatBlue"), 0, 255);
    g_floatRadius = Clamp(Wh_GetIntSetting(L"floatRadius"), 0, 60);
    g_floatPadL = Clamp(Wh_GetIntSetting(L"floatPadLeft"), 0, 200);
    g_floatPadR = Clamp(Wh_GetIntSetting(L"floatPadRight"), 0, 200);
    g_floatPadT = Clamp(Wh_GetIntSetting(L"floatPadTop"), 0, 100);
    g_floatPadB = Clamp(Wh_GetIntSetting(L"floatPadBottom"), 0, 100);
    int fa = Wh_GetIntSetting(L"floatPadAll");
    if (fa >= 0) g_floatPadL = g_floatPadR = g_floatPadT = g_floatPadB = Clamp(fa, 0, 200);
    g_tbPadT = Clamp(Wh_GetIntSetting(L"tbPadTop"), 0, 100);
    g_tbPadB = Clamp(Wh_GetIntSetting(L"tbPadBottom"), 0, 100);
    int ta = Wh_GetIntSetting(L"tbPadAll");
    if (ta >= 0) g.padL = g.padR = g_tbPadT = g_tbPadB = Clamp(ta, 0, 200);
}

static std::map<DWORD, std::pair<DWORD, DWORD>> g_ifLast;

static std::wstring Lower(std::wstring s) {
    for (auto& ch : s) ch = (WCHAR)towlower(ch);
    return s;
}

static std::map<DWORD, std::wstring> GetRealAdapters() {
    std::map<DWORD, std::wstring> out;
    ULONG sz = 15000;
    std::vector<BYTE> buf(sz);
    ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG rc = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
                                    (IP_ADAPTER_ADDRESSES*)buf.data(), &sz);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buf.resize(sz);
        rc = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
                                  (IP_ADAPTER_ADDRESSES*)buf.data(), &sz);
    }
    if (rc == NO_ERROR) {
        for (IP_ADAPTER_ADDRESSES* a = (IP_ADAPTER_ADDRESSES*)buf.data(); a; a = a->Next) {
            if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            DWORD idx = a->IfIndex ? a->IfIndex : a->Ipv6IfIndex;
            out[idx] = a->FriendlyName;
        }
    }
    return out;
}

static std::vector<std::wstring> SplitNames() {
    std::vector<std::wstring> v;
    size_t p = 0;
    while (p <= g_adNames.size()) {
        size_t q = g_adNames.find(L';', p);
        if (q == std::wstring::npos) q = g_adNames.size();
        std::wstring tok = g_adNames.substr(p, q - p);
        if (!tok.empty()) v.push_back(Lower(tok));
        p = q + 1;
    }
    return v;
}

static bool IsSelected(const std::wstring& friendly) {
    std::wstring d = Lower(friendly);
    for (auto& t : SplitNames()) if (t == d) return true;
    return false;
}

static void LoadAdapterSel() {
    g_adMode = Wh_GetIntValue(L"adMode", 0);
    WCHAR buf[1024];
    buf[0] = 0;
    Wh_GetStringValue(L"adNames", buf, 1024);
    g_adNames = buf;
}

static HWND FindTray() {
    return FindWindowW(L"Shell_TrayWnd", nullptr);
}

static void GrabForeground(HWND w) {
    HWND fg = GetForegroundWindow();
    DWORD ft = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD me = GetCurrentThreadId();
    bool att = ft && ft != me && AttachThreadInput(me, ft, TRUE);
    SetForegroundWindow(w);
    if (att) AttachThreadInput(me, ft, FALSE);
}

static void ShowAdapterMenu(HWND hwnd) {
    std::vector<std::wstring> names;
    for (auto& kv : GetRealAdapters()) names.push_back(kv.second);
    std::vector<std::wstring> sel = SplitNames();
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (g_adMode == 0 ? MF_CHECKED : 0), 1, L"Auto (busiest adapter)");
    AppendMenuW(m, MF_STRING | (g_adMode == 1 ? MF_CHECKED : 0), 2, L"All adapters added together");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    for (size_t i = 0; i < names.size(); i++) {
        bool on = g_adMode == 2 && IsSelected(names[i]);
        AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : 0), 100 + i, names[i].c_str());
    }
    POINT cp;
    GetCursorPos(&cp);
    RECT br = {};
    GetWindowRect(g_bar, &br);
    bool atBottom = br.top > GetSystemMetrics(SM_CYSCREEN) / 2;
    int my = atBottom ? br.top - 2 : br.bottom + 2;
    HWND owner = g_ctl ? g_ctl : hwnd;
    GrabForeground(owner);
    g_menuOpen = true;
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_NOANIMATION |
                             (atBottom ? TPM_BOTTOMALIGN : TPM_TOPALIGN),
                             cp.x, my, 0, owner, nullptr);
    g_menuOpen = false;
    DestroyMenu(m);
    PostMessageW(owner, WM_NULL, 0, 0);
    SetWindowPos(g_bar, g_floating ? HWND_TOPMOST : HWND_TOP, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_bar, nullptr, FALSE);
    if (cmd == 1) {
        g_adMode = 0;
    } else if (cmd == 2) {
        g_adMode = 1;
    } else if (cmd >= 100 && (size_t)(cmd - 100) < names.size()) {
        std::wstring low = Lower(names[cmd - 100]);
        if (g_adMode != 2) sel.clear();
        bool removed = false;
        for (size_t i = 0; i < sel.size(); i++)
            if (sel[i] == low) { sel.erase(sel.begin() + i); removed = true; break; }
        if (!removed) sel.push_back(low);
        g_adNames.clear();
        for (auto& s : sel) { if (!g_adNames.empty()) g_adNames += L";"; g_adNames += s; }
        g_adMode = sel.empty() ? 0 : 2;
    } else {
        return;
    }
    Wh_SetIntValue(L"adMode", g_adMode);
    Wh_SetStringValue(L"adNames", g_adNames.c_str());
}

static void ReadNetwork(double* dIn, double* dOut) {
    *dIn = 0; *dOut = 0;
    std::map<DWORD, std::wstring> real = GetRealAdapters();
    ULONG size = 0;
    GetIfTable(nullptr, &size, FALSE);
    MIB_IFTABLE* tab = (MIB_IFTABLE*)malloc(size);
    if (tab && GetIfTable(tab, &size, FALSE) == NO_ERROR) {
        double bestSum = -1, bestIn = 0, bestOut = 0;
        for (DWORD i = 0; i < tab->dwNumEntries; i++) {
            MIB_IFROW& r = tab->table[i];
            if (r.dwType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            if (r.dwOperStatus != IF_OPER_STATUS_OPERATIONAL &&
                r.dwOperStatus != IF_OPER_STATUS_CONNECTED) continue;
            auto ra = real.find(r.dwIndex);
            if (ra == real.end()) continue;
            double di = 0, dout = 0;
            auto it = g_ifLast.find(r.dwIndex);
            if (it != g_ifLast.end()) {
                di = (double)(DWORD)(r.dwInOctets - it->second.first);
                dout = (double)(DWORD)(r.dwOutOctets - it->second.second);
            }
            g_ifLast[r.dwIndex] = std::make_pair(r.dwInOctets, r.dwOutOctets);
            if (g_adMode == 1 || (g_adMode == 2 && IsSelected(ra->second))) {
                *dIn += di; *dOut += dout;
            } else if (g_adMode == 0 && di + dout > bestSum) {
                bestSum = di + dout; bestIn = di; bestOut = dout;
            }
        }
        if (g_adMode == 0 && bestSum >= 0) { *dIn = bestIn; *dOut = bestOut; }
    }
    free(tab);
}

static void Sample() {
    ULONGLONG now = GetTickCount64();
    if (g_lastTick && now - g_lastTick < 500) return;
    if (g_q) {
        PdhCollectQueryData(g_q);
        PDH_FMT_COUNTERVALUE v;
        if (PdhGetFormattedCounterValue(g_cpuCounter, PDH_FMT_DOUBLE, nullptr, &v) == ERROR_SUCCESS)
            g_cpu = v.doubleValue;
    }
    g_ms.dwLength = sizeof(g_ms);
    if (GlobalMemoryStatusEx(&g_ms)) g_mem = (double)g_ms.dwMemoryLoad;
    double din = 0, dout = 0;
    ReadNetwork(&din, &dout);
    if (g_lastTick) {
        double secs = (now - g_lastTick) / 1000.0;
        g_down = din * 8.0 / secs;
        g_up = dout * 8.0 / secs;
        AddTraffic(din, dout);
    }
    g_lastTick = now;
    if (g_lastPerApp) UpdatePerApp((now - g_lastPerApp) / 1000.0);
    g_lastPerApp = now;
}
static void FormatSpeed(double bps, WCHAR* out, size_t n) {
    if (g.bytesUnit) {
        double b = bps / 8.0;
        if (b >= 1e9) swprintf(out, n, L"%.1f GB/s", b / 1e9);
        else if (b >= 1e6) swprintf(out, n, L"%.1f MB/s", b / 1e6);
        else swprintf(out, n, L"%.1f KB/s", b / 1e3);
    } else {
        if (bps >= 1e9) swprintf(out, n, L"%.1f Gbps", bps / 1e9);
        else if (bps >= 1e6) swprintf(out, n, L"%.1f Mbps", bps / 1e6);
        else swprintf(out, n, L"%.1f Kbps", bps / 1e3);
    }
}

static HFONT MakeFont(int px, int weight) {
    return CreateFontW(-px, 0, 0, 0, weight == FW_SEMIBOLD ? g.fontWeight : weight,
        FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS, CLEARTYPE_NATURAL_QUALITY, DEFAULT_PITCH, g.font);
}

static int TextWidth(HDC dc, HFONT f, PCWSTR s) {
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz;
    GetTextExtentPoint32W(dc, s, lstrlenW(s), &sz);
    SelectObject(dc, old);
    return sz.cx;
}

static void DrawStr(HDC dc, HFONT f, COLORREF c, int x, int y, PCWSTR s) {
    SelectObject(dc, f);
    SetTextColor(dc, c);
    TextOutW(dc, x, y, s, lstrlenW(s));
}

static void DrawIcon(HDC dc, int cx, int cy, int kind) {
    HICON appIcon = nullptr;
    if (kind == 2) appIcon = g_topUp.icon;
    if (kind == 3) appIcon = g_topDown.icon;
    if (appIcon) {
        int sz = 16 * g.iconScale / 100 + 2;
        DrawIconEx(dc, cx - sz / 2, cy - sz / 2, appIcon, sz, sz, 0, nullptr, DI_NORMAL);
        return;
    }
    static const WCHAR glyph[5][2] = {{0xE950, 0}, {0xEEA0, 0}, {0xE898, 0}, {0xE896, 0}, {0xE8AB, 0}};
    int px = 18 * g.iconScale / 100 + 2;
    HFONT f = CreateFontW(-px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_NATURAL_QUALITY, DEFAULT_PITCH, L"Segoe Fluent Icons");
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz;
    GetTextExtentPoint32W(dc, glyph[kind], 1, &sz);
    SetTextColor(dc, RGB(g.txtR ? g.txtR : 1, g.txtG, g.txtB));
    TextOutW(dc, cx - sz.cx / 2, cy - sz.cy / 2, glyph[kind], 1);
    SelectObject(dc, old);
    DeleteObject(f);
}

struct Item { int kind; WCHAR value[40]; PCWSTR label; };

static int BuildItems(Item* items) {
    int n = 0;
    if (g.showCpu) {
        items[n].kind = 0;
        swprintf(items[n].value, 40, L"%d%%", (int)(g_cpu + 0.5));
        items[n++].label = L"CPU";
    }
    if (g.showMem) {
        items[n].kind = 1;
        swprintf(items[n].value, 40, L"%d%%", (int)(g_mem + 0.5));
        items[n++].label = L"Memory";
    }
    if (g.showSend) {
        items[n].kind = 2;
        FormatSpeed(g_up, items[n].value, 40);
        items[n++].label = L"Send";
    }
    if (g.showRecv) {
        items[n].kind = 3;
        FormatSpeed(g_down, items[n].value, 40);
        items[n++].label = L"Receive";
    }
    if (g_showToday) {
        items[n].kind = 4;
        FormatBytes(g_tot.today, items[n].value, 40);
        items[n++].label = L"Today";
    }
    if (g_showMonth) {
        items[n].kind = 5;
        FormatBytes(g_tot.monthSum, items[n].value, 40);
        items[n++].label = L"Month";
    }
    return n;
}

struct Layout { int n; int itemX[6], itemW[6]; int total; };

static Layout Measure(HDC dc, HFONT big, HFONT small, Item* items, int n) {
    Layout L = {};
    L.n = n;
    int iconW = 18 * g.iconScale / 100;
    int x = g_floating ? g_floatPadL : g.padL;
    for (int i = 0; i < n; i++) {
        PCWSTR v = items[i].kind < 2 ? L"100%" : items[i].value;
        int a = TextWidth(dc, big, v);
        int b = TextWidth(dc, small, items[i].label);
        L.itemX[i] = x;
        L.itemW[i] = iconW + g.iconGap + (a > b ? a : b);
        x += L.itemW[i] + g.itemGap;
    }
    if (n > 0) x -= g.itemGap;
    L.total = x + (g_floating ? g_floatPadR : g.padR);
    return L;
}

static void PaintBar(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    HDC dc = CreateCompatibleDC(wdc);
    HBITMAP bmp = CreateCompatibleBitmap(wdc, rc.right, rc.bottom);
    HGDIOBJ obmp = SelectObject(dc, bmp);

    HBRUSH bg = CreateSolidBrush(g_floating
        ? RGB(g_floatR, g_floatG, (g_floatR || g_floatG || g_floatB) ? g_floatB : 1)
        : RGB(0, 0, 0));
    FillRect(dc, &rc, bg);
    DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT);

    HFONT big = MakeFont(g.valueSize, FW_SEMIBOLD);
    HFONT small = MakeFont(g.labelSize, FW_NORMAL);
    auto Txt = [](int r, int gr, int b) {
        if (r == 0 && gr == 0 && b == 0) b = 1;
        return RGB(r, gr, b);
    };
    COLORREF white = Txt(g.txtR, g.txtG, g.txtB), grey = Txt(g.lblR, g.lblG, g.lblB);

    Item items[6];
    int n = BuildItems(items);
    Layout L = Measure(dc, big, small, items, n);
    if (g_tip) {
        for (int i = 0; i < 6; i++) {
            TOOLINFOW ti = {};
            ti.cbSize = TTTOOLINFOW_V2_SIZE;
            ti.hwnd = hwnd;
            ti.uId = i;
            if (i < n) {
                g_itemKind[i] = items[i].kind;
                g_itemL[i] = L.itemX[i];
                g_itemR[i] = L.itemX[i] + L.itemW[i];
                ti.rect.left = L.itemX[i];
                ti.rect.right = L.itemX[i] + L.itemW[i];
                ti.rect.top = 0;
                ti.rect.bottom = rc.bottom;
            } else {
                g_itemL[i] = 0;
                g_itemR[i] = 0;
            }
            SendMessageW(g_tip, TTM_NEWTOOLRECTW, 0, (LPARAM)&ti);
        }
    }
    int blockH = g.valueSize + g.labelSize;
    int top = (rc.bottom - blockH) / 2;
    if (g_floating) top = g_floatPadT + (rc.bottom - g_floatPadT - g_floatPadB - blockH) / 2;
    int midY = g_floating ? top + blockH / 2 : rc.bottom / 2;
    int iconW = 18 * g.iconScale / 100;
    for (int i = 0; i < n; i++) {
        DrawIcon(dc, L.itemX[i] + iconW / 2, midY, items[i].kind);
        int tx = L.itemX[i] + iconW + g.iconGap;
        DrawStr(dc, big, white, tx, top + g.valueDy, items[i].value);
        DrawStr(dc, small, grey, tx, top + g.valueSize + g.labelDy, items[i].label);
    }
    SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
    DeleteObject(big);
    DeleteObject(small);
    BitBlt(wdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, obmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(hwnd, &ps);
}

static int BarWidth(HWND hwnd) {
    HDC dc = GetDC(hwnd);
    HFONT big = MakeFont(g.valueSize, FW_SEMIBOLD);
    HFONT small = MakeFont(g.labelSize, FW_NORMAL);
    Item items[6];
    int n = BuildItems(items);
    Layout L = Measure(dc, big, small, items, n);
    DeleteObject(big);
    DeleteObject(small);
    ReleaseDC(hwnd, dc);
    return L.total < 60 ? 60 : L.total;
}
static void ApplyLook();

// Docked: the bar becomes a child of the taskbar, like TrafficMonitor.
static void MakeBarChild(HWND tray) {
    LONG_PTR ex = GetWindowLongPtrW(g_bar, GWL_EXSTYLE);
    ex &= ~(WS_EX_TOPMOST | WS_EX_TOOLWINDOW);
    ex |= WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;
    SetWindowLongPtrW(g_bar, GWL_EXSTYLE, ex);
    LONG_PTR st = GetWindowLongPtrW(g_bar, GWL_STYLE);
    st &= ~WS_POPUP;
    st |= WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS;
    SetWindowLongPtrW(g_bar, GWL_STYLE, st);
    SetParent(g_bar, tray);
    g_tray = tray;
    ApplyLook();
    SetWindowPos(g_bar, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

// Floating: a normal click-through popup on top of everything.
static void MakeBarPopup() {
    g_tray = nullptr;
    LONG_PTR st = GetWindowLongPtrW(g_bar, GWL_STYLE);
    st &= ~WS_CHILD;
    st |= WS_POPUP | WS_VISIBLE;
    SetWindowLongPtrW(g_bar, GWL_STYLE, st);
    SetParent(g_bar, nullptr);
    LONG_PTR ex = GetWindowLongPtrW(g_bar, GWL_EXSTYLE);
    ex |= WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST;
    SetWindowLongPtrW(g_bar, GWL_EXSTYLE, ex);
    ApplyLook();
    SetWindowPos(g_bar, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

static void DockBar() {
    HWND tray = FindTray();
    if (!tray || !g_bar || !IsWindow(g_bar)) return;
    if (GetParent(g_bar) != tray) MakeBarChild(tray);
    g_tray = tray;
    RECT tr;
    GetWindowRect(tray, &tr);
    int trayW = tr.right - tr.left, trayH = tr.bottom - tr.top;
    int h = g.h > 0 ? g.h : trayH - g_tbPadT - g_tbPadB;
    if (h < 10) h = 10;
    int w = BarWidth(g_bar);
    int x;
    if (g.side == 0) {
        x = g.offX;
    } else {
        HWND notify = FindWindowExW(tray, nullptr, L"TrayNotifyWnd", nullptr);
        int edge = trayW;
        if (notify) {
            RECT nr;
            GetWindowRect(notify, &nr);
            edge = nr.left - tr.left;
        }
        x = edge - w - g.offX;
    }
    int y = (g.h > 0 ? (trayH - h) / 2 : g_tbPadT) + g.offY;
    RECT cur;
    GetWindowRect(g_bar, &cur);
    if (cur.left != tr.left + x || cur.top != tr.top + y ||
        cur.right - cur.left != w || cur.bottom - cur.top != h ||
        !IsWindowVisible(g_bar)) {
        // Child windows use coordinates relative to the taskbar.
        SetWindowPos(g_bar, HWND_TOP, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else if (GetWindow(tray, GW_CHILD) != g_bar) {
        SetWindowPos(g_bar, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

struct MonInfo { RECT full; RECT work; bool primary; };

static BOOL CALLBACK MonEnum(HMONITOR hm, HDC, LPRECT, LPARAM lp) {
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hm, &mi)) {
        MonInfo m;
        m.full = mi.rcMonitor;
        m.work = mi.rcWork;
        m.primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
        ((std::vector<MonInfo>*)lp)->push_back(m);
    }
    return TRUE;
}

static bool PickMonitor(RECT* work) {
    std::vector<MonInfo> v;
    EnumDisplayMonitors(nullptr, nullptr, MonEnum, (LPARAM)&v);
    if (v.empty()) return false;
    if (g_floatMon == 0) {
        for (auto& m : v) if (m.primary) { *work = m.work; return true; }
        *work = v[0].work;
        return true;
    }
    std::sort(v.begin(), v.end(), [](const MonInfo& a, const MonInfo& b) {
        return a.full.left != b.full.left ? a.full.left < b.full.left : a.full.top < b.full.top;
    });
    size_t idx = (size_t)(g_floatMon - 1);
    if (idx >= v.size()) idx = v.size() - 1;
    *work = v[idx].work;
    return true;
}

static void FloatBar() {
    if (!g_bar || !IsWindow(g_bar) || g_menuOpen) return;
    if (GetParent(g_bar)) MakeBarPopup();
    RECT wa;
    if (!PickMonitor(&wa)) return;
    int w = BarWidth(g_bar);
    int h = g.h > 0 ? g.h : (g.valueSize + g.labelSize + g_floatPadT + g_floatPadB);
    int m = g_floatMargin;
    int x = (g_floatCorner & 1) ? wa.right - w - m : wa.left + m;
    int y = (g_floatCorner & 2) ? wa.bottom - h - m : wa.top + m;
    SetWindowPos(g_bar, HWND_TOPMOST, x, y, w, h,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED);
    static int lw = 0, lh = 0, lr = -1;
    if (!g_rgnSet || w != lw || h != lh || g_floatRadius != lr) {
        lw = w; lh = h; lr = g_floatRadius;
        HRGN rg = g_floatRadius > 0
            ? CreateRoundRectRgn(0, 0, w + 1, h + 1, g_floatRadius * 2, g_floatRadius * 2)
            : nullptr;
        SetWindowRgn(g_bar, rg, TRUE);
        g_rgnSet = true;
    }
}

static void ApplyLook() {
    if (g_floating)
        SetLayeredWindowAttributes(g_bar, RGB(0, 0, 0), (BYTE)g_floatOpacity,
                                   LWA_COLORKEY | LWA_ALPHA);
    else
        SetLayeredWindowAttributes(g_bar, RGB(0, 0, 0), 255, LWA_COLORKEY);
}

static void Refresh() {
    if (g_dirty) LoadSettings();
    Sample();
    if (!g_bar) return;
    if (g_dirty) {
        ApplyLook();
        g_dirty = false;
    }
    if (!g_forceHidden) {
        if (g_floating) {
            FloatBar();
        } else {
            if (g_rgnSet) { SetWindowRgn(g_bar, nullptr, TRUE); g_rgnSet = false; }
            DockBar();
        }
    }
    InvalidateRect(g_bar, nullptr, FALSE);
}

static HHOOK g_mh = nullptr;
static HANDLE g_hookThread = nullptr;
static DWORD g_hookTid = 0;
static bool g_swallowRUp = false;
static bool g_wasInside = false;
static POINT g_mousePt = {};
static int g_tipShownIdx = -1;

static void ShowTrackTip(int idx, POINT pt) {
    if (!g_tip) return;
    TOOLINFOW ti = {};
    ti.cbSize = TTTOOLINFOW_V2_SIZE;
    ti.hwnd = g_bar;
    ti.uId = 100;
    if (idx < 0 || g_itemKind[idx] < 2) {
        if (g_tipShownIdx != -1) SendMessageW(g_tip, TTM_TRACKACTIVATE, FALSE, (LPARAM)&ti);
        g_tipShownIdx = -1;
        return;
    }
    if (g_tipShownIdx == idx) return;
    RECT br;
    GetWindowRect(g_bar, &br);
    BuildTip(g_itemKind[idx]);
    ti.lpszText = g_tipText;
    SendMessageW(g_tip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
    DWORD bs = (DWORD)SendMessageW(g_tip, TTM_GETBUBBLESIZE, 0, (LPARAM)&ti);
    int th = HIWORD(bs);
    int y = br.top > GetSystemMetrics(SM_CYSCREEN) / 2 ? br.top - th - 6 : br.bottom + 6;
    SendMessageW(g_tip, TTM_TRACKPOSITION, 0, MAKELPARAM(pt.x + 12, y));
    SendMessageW(g_tip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);
    g_tipShownIdx = idx;
}

// The mouse hook closes the menu on an outside click. It only swallows the
// right click in floating mode, where the popup is click-through. In docked
// mode the bar is a real child window and gets the right click itself.
static LRESULT CALLBACK BarMouseHook(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode == HC_ACTION && g_bar) {
        MSLLHOOKSTRUCT* ms = (MSLLHOOKSTRUCT*)lp;
        if (g_menuOpen && (wp == WM_LBUTTONDOWN || wp == WM_RBUTTONDOWN || wp == WM_MBUTTONDOWN)) {
            bool onMenu = false;
            HWND mw = nullptr;
            while ((mw = FindWindowExW(nullptr, mw, L"#32768", nullptr)) != nullptr) {
                RECT mr;
                if (IsWindowVisible(mw) && GetWindowRect(mw, &mr) && PtInRect(&mr, ms->pt)) {
                    onMenu = true;
                    break;
                }
            }
            if (!onMenu && g_ctl) PostMessageW(g_ctl, WM_APP + 3, 0, 0);
        }
        if (g_floating && IsWindowVisible(g_bar)) {
            RECT r;
            GetWindowRect(g_bar, &r);
            bool inside = PtInRect(&r, ms->pt) != 0;
            if (wp == WM_RBUTTONDOWN && inside) {
                g_swallowRUp = true;
                return 1;
            }
            if (wp == WM_RBUTTONUP && g_swallowRUp) {
                g_swallowRUp = false;
                if (inside) PostMessageW(g_bar, WM_APP + 1, 0, 0);
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wp, lp);
}

static DWORD WINAPI HookThread(LPVOID) {
    MSG m;
    PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE);
    g_mh = SetWindowsHookExW(WH_MOUSE_LL, BarMouseHook, GetModuleHandleW(nullptr), 0);
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (g_mh) { UnhookWindowsHookEx(g_mh); g_mh = nullptr; }
    return 0;
}

static LRESULT CALLBACK BarProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: PaintBar(hwnd); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_NCHITTEST:
        return HTTRANSPARENT;
        // Docked mode only: when the left button is down, let the click fall
        // through to the window below. Right click still comes to the bar.
        if (!g_floating && (GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000))
            return HTTRANSPARENT;
        return HTCLIENT;
    case WM_APP + 1:
        ShowTrackTip(-1, g_mousePt);
        ShowAdapterMenu(hwnd);
        return 0;
    case WM_APP + 2: {
        POINT p = g_mousePt;
        ScreenToClient(hwnd, &p);
        int idx = -1;
        if (wp) {
            for (int i = 0; i < 6; i++) {
                if (g_itemR[i] > g_itemL[i] && p.x >= g_itemL[i] && p.x < g_itemR[i]) { idx = i; break; }
            }
        }
        ShowTrackTip(idx, g_mousePt);
        return 0;
    }
    case WM_NOTIFY: {
        NMHDR* h = (NMHDR*)lp;
        if (h->code == TTN_GETDISPINFOW) {
            NMTTDISPINFOW* di = (NMTTDISPINFOW*)lp;
            int idx = (int)h->idFrom;
            g_tipText[0] = 0;
            if (idx >= 0 && idx < 6) BuildTip(g_itemKind[idx]);
            di->lpszText = g_tipText;
            di->hinst = nullptr;
        }
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// Fullscreen games and videos hide the floating bar. A docked bar is a child
// of the taskbar, so it follows the taskbar and needs no check.
static bool ShouldHideBar() {
    if (!g_floating) return false;
    QUERY_USER_NOTIFICATION_STATE s;
    if (SUCCEEDED(SHQueryUserNotificationState(&s)))
        return s == QUNS_BUSY || s == QUNS_RUNNING_D3D_FULL_SCREEN ||
               s == QUNS_PRESENTATION_MODE;
    return false;
}

static LRESULT CALLBACK CtlProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_TIMER:
        if (wp == 1) Refresh();
        if (wp == 2 && g_bar && IsWindow(g_bar) && !g_menuOpen) {
            bool hide = ShouldHideBar();
            g_forceHidden = hide;
            if (hide) {
                if (IsWindowVisible(g_bar)) ShowWindow(g_bar, SW_HIDE);
            } else if (g_floating) {
                if (!IsWindowVisible(g_bar)) ShowWindow(g_bar, SW_SHOWNOACTIVATE);
                HWND tray = FindTray();
                bool covered = false;
                for (HWND w = GetWindow(g_bar, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV))
                    if (w == tray) { covered = true; break; }
                if (covered)
                    SetWindowPos(g_bar, HWND_TOPMOST, 0, 0, 0, 0,
                                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            } else {
                HWND tray = FindTray();
                if (tray && IsWindowVisible(tray)) {
                    if (GetParent(g_bar) != tray || !IsWindowVisible(g_bar))
                        DockBar();
                    else if (GetWindow(tray, GW_CHILD) != g_bar)
                        SetWindowPos(g_bar, HWND_TOP, 0, 0, 0, 0,
                                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                }
            }
        }
        return 0;
    case WM_APP + 3:
        EndMenu();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static DWORD WINAPI UiThread(LPVOID) {
    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSW bc = {};
    bc.lpfnWndProc = BarProc;
    bc.hInstance = inst;
    bc.lpszClassName = L"TaskbarStatsDockedBar";
    bc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&bc);

    WNDCLASSW cc = {};
    cc.lpfnWndProc = CtlProc;
    cc.hInstance = inst;
    cc.lpszClassName = L"TaskbarStatsDockedCtl";
    RegisterClassW(&cc);
    g_ctl = CreateWindowExW(0, cc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0,
                            nullptr, nullptr, inst, nullptr);

    g_bar = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                            bc.lpszClassName, L"", WS_POPUP, 0, 0, 200, 40,
                            nullptr, nullptr, inst, nullptr);

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_WIN95_CLASSES };
    InitCommonControlsEx(&icc);
    g_tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                            WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                            g_bar, nullptr, inst, nullptr);
    SendMessageW(g_tip, TTM_SETMAXTIPWIDTH, 0, 320);
    for (int i = 0; i < 6; i++) {
        TOOLINFOW ti = {};
        ti.cbSize = TTTOOLINFOW_V2_SIZE;
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = g_bar;
        ti.uId = i;
        ti.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(g_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
    {
        TOOLINFOW tt = {};
        tt.cbSize = TTTOOLINFOW_V2_SIZE;
        tt.uFlags = TTF_TRACK | TTF_ABSOLUTE;
        tt.hwnd = g_bar;
        tt.uId = 100;
        tt.lpszText = g_tipText;
        SendMessageW(g_tip, TTM_ADDTOOLW, 0, (LPARAM)&tt);
    }
    g_hookThread = CreateThread(nullptr, 0, HookThread, nullptr, 0, &g_hookTid);
    LoadTotals();
    LoadAdapterSel();

    if (g_etwLocal) StartEtw();
    else StartEtwPipeClient();
    if (PdhOpenQueryW(nullptr, 0, &g_q) == ERROR_SUCCESS) {
        PdhAddEnglishCounterW(g_q, L"\\Processor(_Total)\\% Processor Time",
                              0, &g_cpuCounter);
        PdhCollectQueryData(g_q);
    }
    Refresh();
    SetTimer(g_ctl, 1, 1000, nullptr);
    SetTimer(g_ctl, 2, 250, nullptr);
    SetEvent(g_ready);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (g_hookThread) {
        PostThreadMessageW(g_hookTid, WM_QUIT, 0, 0);
        WaitForSingleObject(g_hookThread, 2000);
        CloseHandle(g_hookThread);
        g_hookThread = nullptr;
    }
    if (g_bar && IsWindow(g_bar)) DestroyWindow(g_bar);
    g_bar = nullptr;
    g_pipeStop = true;
    if (g_pipeThread) {
        CancelSynchronousIo(g_pipeThread);
        WaitForSingleObject(g_pipeThread, 1000);
        CloseHandle(g_pipeThread);
        g_pipeThread = nullptr;
    }
    StopEtw();
    if (g_q) PdhCloseQuery(g_q);
    g_q = nullptr;
    UnregisterClassW(bc.lpszClassName, inst);
    UnregisterClassW(cc.lpszClassName, inst);
    return 0;
}

BOOL Wh_ModInit() {
    LoadSettings();
    g_ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_thread = CreateThread(nullptr, 0, UiThread, nullptr, 0, nullptr);
    WaitForSingleObject(g_ready, 3000);
    return TRUE;
}

void Wh_ModSettingsChanged() {
    g_dirty = true;
    if (g_ctl) PostMessageW(g_ctl, WM_TIMER, 1, 0);
}

void Wh_ModUninit() {
    SaveTotals();
    if (g_ctl) PostMessageW(g_ctl, WM_CLOSE, 0, 0);
    if (g_thread) {
        WaitForSingleObject(g_thread, 3000);
        CloseHandle(g_thread);
    }
    if (g_ready) CloseHandle(g_ready);
    g_ctl = nullptr;
}
