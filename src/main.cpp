#include "app.h"
#include "frames.h"
#include <windowsx.h>
#include <commctrl.h>
#include <shlobj.h>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cctype>

// windows.h defines these as macros, which breaks std::min/std::max.
#undef min
#undef max

#pragma comment(lib, "comctl32.lib")

static AppState g_st;
static HWND g_hwnd = nullptr;
static HWND g_combo = nullptr;
static HWND g_procCombo = nullptr;
static HWND g_btn = nullptr;
static HFONT g_font = nullptr;
static HFONT g_fontSmall = nullptr;

// A selectable target process. Game windows are what we care about, so the list
// is built from top-level windows rather than every system process.
struct ProcEntry {
    int pid;
    std::wstring name;
    std::wstring title;
};
static std::vector<ProcEntry> g_procs;

static BOOL CALLBACK EnumProcWnd(HWND h, LPARAM) {
    if (!IsWindowVisible(h)) return TRUE;
    if (GetWindowTextLengthW(h) <= 0) return TRUE;

    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == 0 || pid == GetCurrentProcessId()) return TRUE;

    // Skip tool windows (no taskbar presence) so the list stays to real apps.
    if (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;

    wchar_t title[256];
    GetWindowTextW(h, title, 256);

    wchar_t path[MAX_PATH];
    DWORD sz = MAX_PATH;
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hp) return TRUE;
    std::wstring name = L"?";
    if (QueryFullProcessImageNameW(hp, 0, path, &sz)) {
        std::wstring full = path;
        size_t slash = full.find_last_of(L'\\');
        name = (slash == std::wstring::npos) ? full : full.substr(slash + 1);
        size_t dot = name.find_last_of(L'.');
        if (dot != std::wstring::npos && dot > 0) name = name.substr(0, dot);
    }
    CloseHandle(hp);

    for (auto& e : g_procs)
        if (e.pid == (int)pid) return TRUE;   // one row per process

    g_procs.push_back({ (int)pid, name, title });
    return TRUE;
}

static void RefreshProcessList() {
    g_procs.clear();
    EnumWindows(EnumProcWnd, 0);
    std::sort(g_procs.begin(), g_procs.end(),
              [](const ProcEntry& a, const ProcEntry& b) {
                  return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
              });
}

static void StopCollection();

// uProf snaps -I to a multiple of its slowest PMU sampling period (272 ms on
// this platform), so a requested 500 ms actually runs at 544 ms. We expose the
// values that land exactly on that grid and report the effective one in the UI.
struct IntervalOpt { int requested; int effective; };
static const IntervalOpt kIntervals[] = {
    {272, 272}, {544, 544}, {816, 816}, {1088, 1088}, {2176, 2176},
};
static const int kIntervalCount = (int)(sizeof(kIntervals) / sizeof(kIntervals[0]));

// ---------------- frame time ingestion ----------------

// Frame times come straight from the DXGI ETW provider, so no external capture
// tool is required and the process does not need elevation.
void FeedFrames(AppState& st) {
    if (!st.frames.Active()) {
        if (st.frameLoaded) { st.frame.v.clear(); st.frameLoaded = false; }
        st.frameAvg = st.frameP99 = st.frameMax = 0;
        return;
    }
    std::vector<double> vals;
    st.frames.Snapshot(vals);
    if (vals.empty()) return;

    st.frame.v = vals;
    double sum = 0.0, mx = 0.0;
    for (double v : vals) { sum += v; mx = std::max(mx, v); }
    std::vector<double> sorted = vals;
    std::sort(sorted.begin(), sorted.end());
    size_t n = sorted.size();
    st.frameAvg = sum / (double)n;
    st.frameP99 = sorted[(size_t)std::min<double>((double)n - 1, n * 0.99)];
    st.frameMax = mx;
    st.frameLoaded = true;
}
// ---------------- drawing ----------------

// Explains why the frame panel is empty, so failures are actionable rather than
// a bare "no capture".
static const wchar_t* FrameStatusText(AppState& st) {
    if (!st.running) return L"press Start to capture";
    if (st.targetPid <= 0) return L"select a target process";
    if (!st.frames.Active()) return st.frames.LastError();
    return L"waiting for frames...";
}

static void DrawPanel(HDC hdc, RECT r, const wchar_t* title, const wchar_t* value,
                      const Series& s, COLORREF color, double fixedMax,
                      const wchar_t* unit) {
    HBRUSH bg = CreateSolidBrush(RGB(24, 26, 32));
    FillRect(hdc, &r, bg);
    DeleteObject(bg);

    HPEN border = CreatePen(PS_SOLID, 1, RGB(52, 56, 66));
    HGDIOBJ ob = SelectObject(hdc, border);
    HGDIOBJ opn = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, r.left, r.top, r.right, r.bottom);
    SelectObject(hdc, opn);
    SelectObject(hdc, ob);
    DeleteObject(border);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(160, 168, 184));
    SelectObject(hdc, g_font);
    TextOutW(hdc, r.left + 8, r.top + 6, title, (int)wcslen(title));

    SetTextColor(hdc, color);
    SelectObject(hdc, g_fontSmall);
    std::wstring v = value;
    if (unit && *unit) { v += L" "; v += unit; }
    TextOutW(hdc, r.left + 8, r.top + 28, v.c_str(), (int)v.size());

    RECT plot{ r.left + 8, r.top + 50, r.right - 8, r.bottom - 8 };
    if (plot.right <= plot.left + 4 || plot.bottom <= plot.top + 4) return;
    if (s.v.size() < 2) return;

    double mx = fixedMax;
    if (mx <= 0) {
        mx = 0.001;
        for (double y : s.v) mx = std::max(mx, y);
        mx *= 1.15;
    }

    HPEN pen = CreatePen(PS_SOLID, 2, color);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    int n = (int)s.v.size();
    int w = plot.right - plot.left;
    int h = plot.bottom - plot.top;
    POINT prev{};
    for (int i = 0; i < n; ++i) {
        int x = plot.left + (n == 1 ? 0 : (int)((double)i / (n - 1) * w));
        double norm = std::clamp(s.v[i] / mx, 0.0, 1.0);
        int y = plot.bottom - (int)(norm * h);
        if (i == 0) prev = POINT{ x, y };
        else { MoveToEx(hdc, prev.x, prev.y, nullptr); LineTo(hdc, x, y); prev = POINT{ x, y }; }
    }
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}

void DrawAll(HDC hdc, const RECT& rc, AppState& st) {
    HBRUSH bg = CreateSolidBrush(RGB(16, 18, 22));
    FillRect(hdc, &rc, bg);
    DeleteObject(bg);

    int margin = 10;
    int headerH = 46;
    int W = rc.right - rc.left;
    int H = rc.bottom - rc.top;

    SetBkMode(hdc, TRANSPARENT);
    SelectObject(hdc, g_font);
    SetTextColor(hdc, RGB(224, 230, 240));
    const wchar_t* t = L"CPU Performance Monitor";
    TextOutW(hdc, margin, margin + 4, t, (int)wcslen(t));

    SelectObject(hdc, g_fontSmall);
    SetTextColor(hdc, st.running ? RGB(96, 200, 120) : RGB(160, 168, 184));
    TextOutW(hdc, margin + 210, margin + 8, st.status.c_str(), (int)st.status.size());

    SetTextColor(hdc, RGB(120, 128, 144));
    TextOutW(hdc, margin + 210, margin + 26, st.statusDetail.c_str(), (int)st.statusDetail.size());

    RECT body{ rc.left + margin, rc.top + headerH + margin,
               rc.right - margin, rc.bottom - margin };
    int cellW = (body.right - body.left) / 2;
    int cellH = (body.bottom - body.top) / 2;

    double lastIpc = st.ipc.v.empty() ? 0 : st.ipc.v.back();
    double lastL3 = st.l3Pct.v.empty() ? 0 : st.l3Pct.v.back();
    double lastLat = st.l3Lat.v.empty() ? 0 : st.l3Lat.v.back();
    double lastFt = st.frame.v.empty() ? 0 : st.frame.v.back();

    wchar_t buf[128];

    RECT r1{ body.left, body.top, body.left + cellW - 4, body.top + cellH - 4 };
    swprintf_s(buf, L"%.3f", lastIpc);
    DrawPanel(hdc, r1, L"IPC  (Instructions Per Cycle)", buf, st.ipc,
              RGB(96, 180, 255), 0, nullptr);

    RECT r2{ body.left + cellW + 4, body.top, body.right, body.top + cellH - 4 };
    swprintf_s(buf, L"%.2f   (avg latency %.1f cyc)", lastL3, lastLat);
    DrawPanel(hdc, r2, L"L3 Miss Rate", buf, st.l3Pct,
              RGB(255, 160, 80), 100, L"%");

    // Per-core utilization: cores are drawn stacked on one axes so the shape
    // of contention over time is visible, not just a single aggregate.
    RECT r3{ body.left, body.top + cellH + 4, body.left + cellW - 4, body.bottom };
    {
        HBRUSH pbg = CreateSolidBrush(RGB(24, 26, 32));
        FillRect(hdc, &r3, pbg);
        DeleteObject(pbg);
        HPEN b = CreatePen(PS_SOLID, 1, RGB(52, 56, 66));
        HGDIOBJ ob = SelectObject(hdc, b);
        HGDIOBJ obr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, r3.left, r3.top, r3.right, r3.bottom);
        SelectObject(hdc, obr); SelectObject(hdc, ob); DeleteObject(b);

        SetTextColor(hdc, RGB(160, 168, 184));
        SelectObject(hdc, g_font);
        const wchar_t* tt = L"Per-Core Utilization";
        TextOutW(hdc, r3.left + 8, r3.top + 6, tt, (int)wcslen(tt));

        RECT plot{ r3.left + 8, r3.top + 34, r3.right - 8, r3.bottom - 8 };
        if (!st.util.empty() && plot.right > plot.left && plot.bottom > plot.top) {
            static const COLORREF palette[] = {
                RGB(96,180,255), RGB(120,220,140), RGB(255,160,80),
                RGB(210,140,255), RGB(255,220,100), RGB(120,220,220),
                RGB(255,120,150), RGB(180,200,120)
            };
            int w = plot.right - plot.left, h = plot.bottom - plot.top;
            for (size_t ci = 0; ci < st.util.size(); ++ci) {
                const Series& s = st.util[ci];
                if (s.v.size() < 2) continue;
                HPEN pen = CreatePen(PS_SOLID, 2, palette[ci % 8]);
                HGDIOBJ op = SelectObject(hdc, pen);
                POINT prev{};
                for (size_t i = 0; i < s.v.size(); ++i) {
                    int x = plot.left + (int)((double)i / (s.v.size() - 1) * w);
                    double nrm = std::clamp(s.v[i] / 100.0, 0.0, 1.0);
                    int y = plot.bottom - (int)(nrm * h);
                    if (i == 0) prev = POINT{ x, y };
                    else { MoveToEx(hdc, prev.x, prev.y, nullptr); LineTo(hdc, x, y); prev = POINT{ x, y }; }
                }
                SelectObject(hdc, op);
                DeleteObject(pen);
            }
            // Legend
            SelectObject(hdc, g_fontSmall);
            int lx = plot.left, ly = r3.top + 30;
            for (size_t ci = 0; ci < st.util.size(); ++ci) {
                wchar_t lb[16];
                swprintf_s(lb, L"C%zu", ci);
                SetTextColor(hdc, palette[ci % 8]);
                TextOutW(hdc, lx, ly, lb, (int)wcslen(lb));
                lx += 30;
            }
        }
    }

    RECT r4{ body.left + cellW + 4, body.top + cellH + 4, body.right, body.bottom };
    if (st.frameLoaded && !st.frame.v.empty()) {
        swprintf_s(buf, L"avg %.2f | p99 %.2f | max %.2f", st.frameAvg, st.frameP99, st.frameMax);
        // Scale to p99 so a few spikes cannot flatten the whole curve.
        double top = std::max(st.frameP99 * 1.3, st.frameAvg * 2.0);
        if (top < 1.0) top = 1.0;
        DrawPanel(hdc, r4, L"Frame Time  (DXGI ETW)", buf, st.frame,
                  RGB(140, 220, 160), top, L"ms");
    } else {
        DrawPanel(hdc, r4, L"Frame Time  (DXGI ETW)", FrameStatusText(st), st.frame,
                  RGB(140, 220, 160), 0, nullptr);
    }
}

// ---------------- window ----------------

static void RefreshPoll() {
    std::vector<Sample> rows;
    if (g_st.collector.Poll(rows)) {
        g_st.emptyRounds = 0;
        for (auto& s : rows) {
            g_st.ipc.Push(s.ipc, g_st.capacity);
            g_st.l3Pct.Push(s.l3MissPct, g_st.capacity);
            g_st.l3Lat.Push(s.l3Latency, g_st.capacity);
            if (g_st.util.size() < s.util.size()) g_st.util.resize(s.util.size());
            for (size_t i = 0; i < s.util.size(); ++i)
                g_st.util[i].Push(s.util[i], g_st.capacity);
        }
        g_st.coresKnown = (int)g_st.util.size();
        wchar_t b[200];
        swprintf_s(b, L"samples %zu | cores %d | %ds per round",
                   g_st.ipc.v.size(), g_st.coresKnown, g_st.roundSec);
        g_st.statusDetail = b;
        g_st.status = L"Collecting";
    } else if (g_st.running && ++g_st.emptyRounds >= 3 && g_st.ipc.v.empty() &&
               GetTickCount() - g_st.startTick >= (DWORD)(g_st.roundSec * 2000)) {
        // A round takes roundSec seconds, so complaining earlier than that
        // would report a failure before data could possibly have arrived.
        g_st.status = L"NO DATA";
        const std::wstring& why = g_st.collector.LastError();
        g_st.statusDetail = why.empty()
            ? L"uProf produced no report. Another collector may hold the PMU driver."
            : why;
    }

    // The monitored process ending is a normal stop condition, not an error.
    if (g_st.running && g_st.collector.TargetExited()) {
        StopCollection();
        g_st.status = L"Stopped (process exited)";
        wchar_t b[200];
        swprintf_s(b, L"target %s exited; collection stopped",
                   g_st.targetLabel.c_str());
        g_st.statusDetail = b;
    }

    // Frame capture is independent of uProf, so it runs on its own timer.
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

static void StartCollection() {
    int idx = (int)SendMessageW(g_combo, CB_GETCURSEL, 0, 0);
    if (idx < 0 || idx >= kIntervalCount) idx = 1;

    g_st.collector.Stop();
    g_st.ipc.Clear(); g_st.l3Pct.Clear(); g_st.l3Lat.Clear();
    for (auto& s : g_st.util) s.Clear();
    g_st.frame.Clear();

    // Row 0 is "whole system"; every later row maps to a live process.
    int psel = (int)SendMessageW(g_procCombo, CB_GETCURSEL, 0, 0);
    if (psel < 0) {
        // Never leave the picker in an unselected state: fall back to system-wide.
        psel = 0;
        SendMessageW(g_procCombo, CB_SETCURSEL, 0, 0);
    }
    int pid = 0;
    if (psel == 0) {
        g_st.targetLabel = L"whole system";
    } else {
        int pos = (int)SendMessageW(g_procCombo, CB_GETITEMDATA, psel, 0);
        if (pos >= 0 && pos < (int)g_procs.size()) {
            // A stale list would point at a recycled PID, so confirm it is live.
            HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                                    (DWORD)g_procs[pos].pid);
            if (hp) {
                pid = g_procs[pos].pid;
                CloseHandle(hp);
            } else {
                g_st.running = false;
                g_st.status = L"ERROR";
                g_st.statusDetail = L"Selected process is no longer running. Refresh the list.";
                SetWindowTextW(g_btn, L"Start");
                return;
            }
        }
    }

    // Each round must be long enough to yield several samples at this interval.
    int roundSec = std::max(3, (kIntervals[idx].effective * 4) / 1000);

    if (!g_st.collector.Start(kIntervals[idx].requested, roundSec, pid)) {
        g_st.running = false;
        g_st.status = L"ERROR";
        g_st.statusDetail = g_st.collector.LastError();
        SetWindowTextW(g_btn, L"Start");
        return;
    }
    g_st.targetPid = pid;
    if (pid) {
        for (auto& e : g_procs)
            if (e.pid == pid) g_st.targetLabel = e.name + L" (" + std::to_wstring(pid) + L")";
    }
    g_st.intervalMs = kIntervals[idx].effective;
    g_st.roundSec = roundSec;
    g_st.running = true;

    // Frame timing needs a concrete process: mixing every process would produce
    // meaningless intervals.
    if (pid) g_st.frames.Start(pid);
    g_st.startTick = GetTickCount();
    g_st.status = L"Collecting";
    wchar_t b[320];
    swprintf_s(b, L"interval %d ms | %ds per round | target: %s | counts are system-wide",
               kIntervals[idx].effective, roundSec, g_st.targetLabel.c_str());
    g_st.statusDetail = b;
    SetWindowTextW(g_btn, L"Stop");
    // Poll faster than the interval so a finished round is picked up promptly.
    SetTimer(g_hwnd, 1, 400, nullptr);
}

static void StopCollection() {
    g_st.collector.Stop();
    g_st.frames.Stop();
    KillTimer(g_hwnd, 1);
    g_st.running = false;
    g_st.status = L"Stopped";
    SetWindowTextW(g_btn, L"Start");
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_font = CreateFontW(-16, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                             OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_fontSmall = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                  OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

        g_btn = CreateWindowW(L"BUTTON", L"Start",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            10, 8, 90, 30, hwnd, (HMENU)1001, nullptr, nullptr);
        SendMessageW(g_btn, WM_SETFONT, (WPARAM)g_font, TRUE);

        // Interval chooser: only values that land exactly on uProf's sampling grid.
        g_combo = CreateWindowW(L"COMBOBOX", nullptr,
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
            110, 12, 220, 200, hwnd, (HMENU)1002, nullptr, nullptr);
        SendMessageW(g_combo, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
        for (int i = 0; i < kIntervalCount; ++i) {
            wchar_t b[96];
            swprintf_s(b, L"%d ms  (log interval)", kIntervals[i].effective);
            SendMessageW(g_combo, CB_ADDSTRING, 0, (LPARAM)b);
        }
        SendMessageW(g_combo, CB_SETCURSEL, 1, 0);

        // Target process chooser. Populated from live windows on drop-down so it
        // always reflects what is actually running.
        g_procCombo = CreateWindowW(L"COMBOBOX", nullptr,
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
            340, 12, 400, 320, hwnd, (HMENU)1003, nullptr, nullptr);
        SendMessageW(g_procCombo, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
        SendMessageW(g_procCombo, CB_ADDSTRING, 0, (LPARAM)L"All processes (system-wide)");
        SendMessageW(g_procCombo, CB_SETITEMDATA, 0, (LPARAM)-1);
        SendMessageW(g_procCombo, CB_SETCURSEL, 0, 0);

        g_st.status = L"Idle";
        g_st.statusDetail = L"Pick a target process, then press Start (runs elevated).";

        // Frame-time polling runs regardless of whether uProf is collecting.
        SetTimer(hwnd, 2, 1000, nullptr);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == 1001) {
            if (g_st.running) StopCollection(); else StartCollection();
        } else if (LOWORD(wp) == 1003) {
            if (HIWORD(wp) == CBN_DROPDOWN) {
                // Rebuild on open; keep the current pick if it is still alive.
                int keep = (int)SendMessageW(g_procCombo, CB_GETCURSEL, 0, 0);
                int keepPid = (keep > 0)
                    ? (int)SendMessageW(g_procCombo, CB_GETITEMDATA, keep, 0) : -1;
                RefreshProcessList();
                SendMessageW(g_procCombo, CB_RESETCONTENT, 0, 0);
                SendMessageW(g_procCombo, CB_ADDSTRING, 0, (LPARAM)L"All processes (system-wide)");
                SendMessageW(g_procCombo, CB_SETITEMDATA, 0, (LPARAM)-1);
                int restore = 0;
                for (size_t i = 0; i < g_procs.size(); ++i) {
                    wchar_t b[400];
                    swprintf_s(b, L"%s  (pid %d)   - %s", g_procs[i].name.c_str(),
                               g_procs[i].pid, g_procs[i].title.c_str());
                    int row = (int)SendMessageW(g_procCombo, CB_ADDSTRING, 0, (LPARAM)b);
                    SendMessageW(g_procCombo, CB_SETITEMDATA, row, (LPARAM)(int)i);
                    if (g_procs[i].pid == keepPid) restore = row;
                }
                SendMessageW(g_procCombo, CB_SETCURSEL, restore, 0);
            }
        }
        return 0;
    case WM_TIMER:
        if (wp == 1) {
            RefreshPoll();
        } else if (wp == 2) {
            // Frame capture keeps updating even when uProf is not collecting.
            FeedFrames(g_st);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        DrawAll(mem, rc, g_st);
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        if (g_combo) {
            int w = LOWORD(lp), h = HIWORD(lp);
            (void)h;
            (void)w;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 2);
        StopCollection();
        if (g_font) DeleteObject(g_font);
        if (g_fontSmall) DeleteObject(g_fontSmall);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR lpCmdLine, int) {
    // The uProf PMU driver admits one collector at a time; a second instance
    // would silently starve the first, so refuse to start twice.
    HANDLE onceMutex = CreateMutexW(nullptr, TRUE, L"PerfMonitor.uProf.single");
    if (onceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr,
            L"CPU Performance Monitor is already running.\n\n"
            L"Only one collector may use the AMD uProf PMU driver at a time.\n"
            L"Close the other window (check the taskbar) and start again.",
            L"Already running", MB_ICONINFORMATION | MB_OK);
        CloseHandle(onceMutex);
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"PerfMonWnd";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    RegisterClassW(&wc);

    g_hwnd = CreateWindowW(L"PerfMonWnd", L"CPU Performance Monitor",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1280, 820,
        nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd) {
        // Without this check the process would spin in a message loop with no
        // window while still holding the single-instance mutex, which blocks
        // every later launch until the machine is restarted.
        wchar_t msg[160];
        swprintf_s(msg, L"Could not create the main window (error %lu).", GetLastError());
        MessageBoxW(nullptr, msg, L"Startup failed", MB_ICONERROR | MB_OK);
        CloseHandle(onceMutex);
        CoUninitialize();
        return 1;
    }
    ShowWindow(g_hwnd, SW_SHOW);

    // --autostart begins collecting immediately, which is required when the
    // window cannot be driven from an unelevated automation host.
    if (lpCmdLine && wcsstr(lpCmdLine, L"--autostart")) {
        PostMessageW(g_hwnd, WM_COMMAND, 1001, 0);
    }

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    CoUninitialize();
    return 0;
}

