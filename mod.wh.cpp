// ==WindhawkMod==
// @id              taskbar-stats-docked
// @name            Taskbar Stats Docked
// @description     CPU, memory and network stats docked inside the Windows 11 taskbar, with per app speed limit icon
// @version         1.2.0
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
    swprintf(g_sessionName, 64, L"TaskbarStatsDockedNet_%lu", GetCurrentProcessId());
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
        Wh_Log(L"ETW StartTrace failed: %lu, pid %lu", rc, GetCurrentProcessId());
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
    Wh_Log(L"ETW started, session %s", g_sessionName);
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

static void UpdatePerApp(double secs) {
    std::map<DWORD, ProcBytes> snap;
    {
        std::lock_guard<std::mutex> lk(g_etwLock);
        snap.swap(g_etwBytes);
    }
    TopApp bestUp, bestDown;
    for (auto& kv : snap) {
        double up = kv.second.up / secs;
        double down = kv.second.down / secs;
        if (g.limSendOn && up > g.limSendBps && up > bestUp.bps) {
            bestUp.pid = kv.first; bestUp.bps = up;
        }
        if (g.limRecvOn && down > g.limRecvBps && down > bestDown.bps) {
            bestDown.pid = kv.first; bestDown.bps = down;
        }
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
    SetWindowPos(g_bar, HWND_TOPMOST, 0, 0, 0, 0,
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
