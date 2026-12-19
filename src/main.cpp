#include "app.h"
#include <windowsx.h>
#include <commctrl.h>
#include <shlobj.h>
#include <sstream>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <dwmapi.h>
#include <commdlg.h>

#undef min
#undef max
#pragma comment(lib, "comctl32.lib")

// ---------------- theme ----------------
static const COLORREF C_BG     = RGB(247, 248, 250);
static const COLORREF C_SIDE   = RGB(255, 255, 255);
static const COLORREF C_CARD   = RGB(255, 255, 255);
static const COLORREF C_BORDER = RGB(228, 230, 235);
static const COLORREF C_TEXT   = RGB(23, 24, 27);
static const COLORREF C_MUTED  = RGB(99, 104, 114);
static const COLORREF C_ACCENT = RGB(94, 106, 210);
static const COLORREF C_GREEN  = RGB(39, 166, 68);
static const COLORREF C_ORANGE = RGB(202, 138, 4);
static const COLORREF C_RED    = RGB(220, 38, 38);
static const COLORREF C_PURPLE = RGB(139, 92, 246);
static const COLORREF C_CYAN   = RGB(8, 145, 178);
static const COLORREF C_YELLOW = RGB(180, 130, 10);
static const COLORREF C_SELBG  = RGB(238, 240, 251);

static const double kWin = 30.0;          // seconds of time axis
static const int kEff[] = { 272, 544, 816, 1088, 2176 };
static const int SIDEBAR_W = 200;
static const int TOPBAR_H = 70;

static AppState g_st;
static HWND g_hwnd = nullptr, g_combo = nullptr, g_procCombo = nullptr, g_btn = nullptr;
static HFONT g_fTitle = nullptr, g_fH1 = nullptr, g_fBody = nullptr, g_fSmall = nullptr, g_fTiny = nullptr;
static HBRUSH g_bgBrush = nullptr, g_sideBrush = nullptr;
static RECT g_navRects[5];
static std::vector<RECT> g_repRects;
static int g_repDetail = -1;
static RECT g_repCardRects[9]{};
static RECT g_repBackRect{};
static int g_repCoreSel = -1;
static RECT g_repCoreRects[64]{};
static RECT g_repReplay{};
static int g_repScroll = 0;
static std::vector<int> g_repVis;
static std::vector<RECT> g_repStarRects;
static RECT g_repAllBtn{}, g_repFavBtn{}, g_repSearchBox{};
static int g_repFilter = 0;
static wchar_t g_repSearch[64] = L"";
static bool g_repSearchFocus = false;
static std::vector<std::wstring> g_favs;
static RECT g_repExportBtn{}, g_repDelBtn{};
static RECT g_repCmpBtn{}, g_repBulkBtn{};
static int g_repCompare = 0; static int g_repCmpB = -1;
static ReportDetail g_cmpA;
static RECT g_repMdBtn{}, g_repPdfBtn{}, g_repSwapBtn{};
static bool g_bulkMode = false; static std::vector<char> g_bulkSel;
static std::vector<RECT> g_confRects;
static std::vector<std::wstring> g_confPaths;
static bool g_cardOn[10] = { true, true, true, false, false, false, true, false, true, true };
static bool g_cardPanel = false;
static RECT g_cardBtn{}, g_cardRows[10]{};
static const wchar_t* kCardNames[10] = { L"IPC", L"L3 缺失率", L"分核心占用", L"帧时间", L"CPU 有效频率", L"功耗", L"温度", L"VID 电压", L"内存带宽", L"分支预测失误" };
static POINT g_mousePos{};
static RECT g_detPlot{};
static const std::vector<float>* g_detSer = nullptr;
static int g_detDec = 2;
static const wchar_t* g_detUnit = L"";
static std::vector<RECT> g_repSparkIpcs, g_repSparkFrames;

struct ProcEntry { int pid; std::wstring name; std::wstring title; };
static std::vector<ProcEntry> g_procs;
static void RefreshProcessList();
static int g_selInterval = 1;
static int g_selProc = 0;          // index into g_procs, -1 = whole system
static int g_dropdown = 0;         // 0 none, 1 interval, 2 process
static RECT g_selIntRect{}, g_selProcRect{};
static std::vector<RECT> g_dropRects;
static RECT g_onboardBtn{};
static bool g_showOnboarding = true;
static bool g_recording = false;
static double g_recStart = 0.0;
static RECT g_tourBtn{};
static const int kMaxCores = 64;
static bool g_coreOn[kMaxCores];
static RECT g_coreRects[kMaxCores];
static std::wstring g_uprofPath;
static RECT g_uprofBtn{};
static RECT g_uprofChip{};

static double NowSec() { return (double)GetTickCount64() / 1000.0; }

// ---------------- gdi helpers ----------------
static void FillRound(HDC dc, RECT r, COLORREF fill, COLORREF border, int radius) {
    HBRUSH b = CreateSolidBrush(fill);
    HPEN p = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(b); DeleteObject(p);
}

static void TextAt(HDC dc, int x, int y, const wchar_t* s, COLORREF c, HFONT f) {
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    TextOutW(dc, x, y, s, (int)wcslen(s));
    SelectObject(dc, of);
}

static void TextBox(HDC dc, RECT r, const wchar_t* s, COLORREF c, HFONT f, UINT flags) {
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &r, flags);
    SelectObject(dc, of);
}

static double NiceMax(double m) {
    if (m <= 0) return 1;
    double e = pow(10.0, floor(log10(m)));
    double n = m / e;
    double nn = n <= 1 ? 1 : n <= 2 ? 2 : n <= 2.5 ? 2.5 : n <= 5 ? 5 : 10;
    return nn * e;
}

static Stats CalcStats(const Curve& c, double now, double win) {
    std::vector<double> v;
    double lo = now - win;
    for (auto& pt : c.p) if (pt.t >= lo) v.push_back(pt.v);
    Stats s;
    s.n = (int)v.size();
    if (v.empty()) return s;
    double sum = 0;
    s.mn = s.mx = v[0];
    for (double x : v) { sum += x; if (x < s.mn) s.mn = x; if (x > s.mx) s.mx = x; }
    s.avg = sum / v.size();
    std::sort(v.begin(), v.end());
    auto at = [&](double q) { size_t i = (size_t)std::min<double>((double)v.size() - 1.0, q * (v.size() - 1)); return v[i]; };
    s.p50 = at(0.5); s.p95 = at(0.95); s.p99 = at(0.99);
    return s;
}

// ---------------- chart ----------------
static void DrawChart(HDC dc, RECT r, const Curve& c, double now, COLORREF col,
                      double yMaxFix, bool autoMax, int dec, const wchar_t* unit) {
    if (r.right <= r.left + 10 || r.bottom <= r.top + 10) return;
    // plot area leaves room for y labels on the left
    RECT plot{ r.left + 44, r.top + 4, r.right - 6, r.bottom - 16 };

    double yMax = yMaxFix;
    if (autoMax) {
        double mx = 0;
        for (auto& pt : c.p) if (pt.t >= now - kWin && pt.v > mx) mx = pt.v;
        yMax = NiceMax(mx * 1.12);
        if (yMax <= 0) yMax = 1;
    }
    if (yMax <= 0) yMax = 1;

    // horizontal grid + labels
    HPEN grid = CreatePen(PS_SOLID, 1, RGB(232, 235, 240));
    HGDIOBJ op = SelectObject(dc, grid);
    for (int i = 0; i <= 3; ++i) {
        int y = plot.bottom - (int)((plot.bottom - plot.top) * i / 3.0);
        MoveToEx(dc, plot.left, y, nullptr); LineTo(dc, plot.right, y);
        wchar_t lb[32];
        swprintf_s(lb, L"%.*f", dec, yMax * i / 3.0);
        RECT lr{ r.left, y - 8, plot.left - 4, y + 8 };
        TextBox(dc, lr, lb, C_MUTED, g_fTiny, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
    }
    // vertical grid + time labels
    for (int i = 0; i <= 3; ++i) {
        int x = plot.left + (int)((plot.right - plot.left) * i / 3.0);
        if (i > 0 && i < 3) { MoveToEx(dc, x, plot.top, nullptr); LineTo(dc, x, plot.bottom); }
        wchar_t lb[32];
        swprintf_s(lb, L"%d秒", (int)(-kWin + kWin * i / 3.0));
        RECT lr{ x - 24, plot.bottom + 1, x + 24, r.bottom };
        UINT fl = (i == 0) ? DT_LEFT : (i == 3) ? DT_RIGHT : DT_CENTER;
        TextBox(dc, lr, lb, C_MUTED, g_fTiny, fl | DT_SINGLELINE | DT_TOP);
    }
    SelectObject(dc, op); DeleteObject(grid);

    // clip and polyline
    HRGN clip = CreateRectRgn(plot.left, plot.top, plot.right, plot.bottom);
    int saved = SaveDC(dc);
    SelectClipRgn(dc, clip);

    HPEN pen = CreatePen(PS_SOLID, 2, col);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    double t0 = now - kWin;
    bool has = false; POINT prev{};
    for (auto& pt : c.p) {
        if (pt.t < t0) continue;
        if (pt.t > now) break;
        int x = plot.left + (int)((pt.t - t0) / kWin * (plot.right - plot.left));
        double nrm = std::clamp(pt.v / yMax, 0.0, 1.0);
        int y = plot.bottom - (int)(nrm * (plot.bottom - plot.top));
        POINT cur{ x, y };
        if (!has) { prev = cur; has = true; }
        else { MoveToEx(dc, prev.x, prev.y, nullptr); LineTo(dc, cur.x, cur.y); prev = cur; }
    }
    SelectObject(dc, oldPen); DeleteObject(pen);
    RestoreDC(dc, saved);
    DeleteObject(clip);
}

static void DrawCardFrame(HDC dc, RECT r, const wchar_t* title, const wchar_t* value,
                          const wchar_t* sub, COLORREF accent) {
    FillRound(dc, r, C_CARD, C_BORDER, 10);
    // accent dot
    HBRUSH b = CreateSolidBrush(accent);
    RECT dot{ r.left + 14, r.top + 14, r.left + 22, r.top + 22 };
    HGDIOBJ ob = SelectObject(dc, b); HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, dot.left, dot.top, dot.right, dot.bottom);
    SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(b);

    TextAt(dc, r.left + 28, r.top + 9, title, C_MUTED, g_fSmall);
    TextAt(dc, r.left + 14, r.top + 26, value, C_TEXT, g_fH1);
    if (sub && *sub) {
        RECT sr{ r.left + 14, r.top + 33, r.right - 12, r.top + 52 };
        TextBox(dc, sr, sub, C_MUTED, g_fTiny, DT_RIGHT | DT_SINGLELINE | DT_TOP);
    }
}

static void DrawChartCard(HDC dc, RECT r, const wchar_t* title, const wchar_t* value,
                          const wchar_t* sub, const Curve& c, double now, COLORREF col,
                          double yMaxFix, bool autoMax, int dec, const wchar_t* unit) {
    DrawCardFrame(dc, r, title, value, sub, col);
    RECT chart{ r.left + 8, r.top + 56, r.right - 8, r.bottom - 6 };
    DrawChart(dc, chart, c, now, col, yMaxFix, autoMax, dec, unit);
}

static void DrawCoreCard(HDC dc, RECT r, double now) {
    // value = average util; sub shows peak
    double sum = 0; int n = 0; double mx = 0;
    for (size_t ci = 0; ci < g_st.util.size(); ++ci) {
        if (ci < (size_t)kMaxCores && !g_coreOn[ci]) continue;
        for (auto& pt : g_st.util[ci].p) if (pt.t >= now - kWin) { sum += pt.v; ++n; if (pt.v > mx) mx = pt.v; }
    }
    double avg = n ? sum / n : 0;
    wchar_t val[32], sub[96];
    swprintf_s(val, L"%.1f%%", avg);
    swprintf_s(sub, L"%d 核 · 峰值 %.0f%%", (int)g_st.util.size(), mx);
    DrawCardFrame(dc, r, L"分核心占用 (%)", val, sub, C_GREEN);

    RECT chart{ r.left + 8, r.top + 56, r.right - 8, r.bottom - 6 };
    static const COLORREF pal[] = { RGB(94,106,210), RGB(14,165,165), RGB(224,161,0), RGB(139,92,246), RGB(8,145,178), RGB(229,72,77), RGB(39,166,68), RGB(100,116,139) };

    RECT plot{ chart.left + 44, chart.top + 4, chart.right - 6, chart.bottom - 16 };
    HPEN grid = CreatePen(PS_SOLID, 1, RGB(232, 235, 240));
    HGDIOBJ op = SelectObject(dc, grid);
    for (int i = 0; i <= 3; ++i) {
        int y = plot.bottom - (int)((plot.bottom - plot.top) * i / 3.0);
        MoveToEx(dc, plot.left, y, nullptr); LineTo(dc, plot.right, y);
        wchar_t lb[16]; swprintf_s(lb, L"%d", i * 33);
        RECT lr{ chart.left, y - 8, plot.left - 4, y + 8 };
        TextBox(dc, lr, lb, C_MUTED, g_fTiny, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
    }
    SelectObject(dc, op); DeleteObject(grid);

    HRGN clip = CreateRectRgn(plot.left, plot.top, plot.right, plot.bottom);
    int saved = SaveDC(dc); SelectClipRgn(dc, clip);
    double t0 = now - kWin;
    for (size_t ci = 0; ci < g_st.util.size(); ++ci) {
        if (ci < (size_t)kMaxCores && !g_coreOn[ci]) continue;
        HPEN pen = CreatePen(PS_SOLID, 1, pal[ci % 8]);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        bool has = false; POINT prev{};
        for (auto& pt : g_st.util[ci].p) {
            if (pt.t < t0) continue; if (pt.t > now) break;
            int x = plot.left + (int)((pt.t - t0) / kWin * (plot.right - plot.left));
            double nrm = std::clamp(pt.v / 100.0, 0.0, 1.0);
            int y = plot.bottom - (int)(nrm * (plot.bottom - plot.top));
            POINT cur{ x, y };
            if (!has) { prev = cur; has = true; }
            else { MoveToEx(dc, prev.x, prev.y, nullptr); LineTo(dc, cur.x, cur.y); prev = cur; }
        }
        SelectObject(dc, oldPen); DeleteObject(pen);
    }
    RestoreDC(dc, saved); DeleteObject(clip);

    // legend (right-aligned so it never covers the title)
    int onCount = 0;
    for (size_t ci = 0; ci < g_st.util.size() && ci < (size_t)kMaxCores; ++ci) if (g_coreOn[ci]) ++onCount;
    int stepLx = (onCount > 12) ? 17 : 26;
    int lx = r.right - 12 - onCount * stepLx;
    for (size_t ci = 0; ci < g_st.util.size(); ++ci) {
        if (ci < (size_t)kMaxCores && !g_coreOn[ci]) continue;
        if (stepLx == 17 && (ci % 2) == 1) { lx += stepLx; continue; }
        wchar_t lb[16]; swprintf_s(lb, L"C%zu", ci);
        TextAt(dc, lx, r.top + 9, lb, pal[ci % 8], g_fTiny);
        lx += stepLx;
    }
}

// ---------------- sidebar & page chrome ----------------
static void DrawSidebar(HDC dc, const RECT& rc) {
    RECT s{ rc.left, rc.top, rc.left + SIDEBAR_W, rc.bottom };
    FillRect(dc, &s, g_sideBrush);
    HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, s.right - 1, s.top, nullptr); LineTo(dc, s.right - 1, s.bottom);
    SelectObject(dc, op); DeleteObject(pen);

    TextAt(dc, 18, 18, L"PerfMonitor", C_TEXT, g_fTitle);
    TextAt(dc, 18, 42, L"性能监视器", C_MUTED, g_fTiny);

    const wchar_t* names[3] = { L"监控", L"处理器", L"报告" };
    int y = 92;
    for (int i = 0; i < 3; ++i) {
        RECT r{ 10, y, SIDEBAR_W - 10, y + 42 };
        g_navRects[i] = r;
        if (i == g_st.page) {
            FillRound(dc, r, C_SELBG, C_SELBG, 8);
            RECT bar{ r.left, r.top + 8, r.left + 3, r.bottom - 8 };
            HBRUSH b = CreateSolidBrush(C_ACCENT);
            FillRect(dc, &bar, b);
            DeleteObject(b);
        }
        TextAt(dc, r.left + 18, r.top + 11, names[i], i == g_st.page ? C_TEXT : C_MUTED, g_fBody);
        y += 50;
    }

    if (g_st.page == 0) {
        g_cardBtn = RECT{ 12, rc.bottom - 104, SIDEBAR_W - 12, rc.bottom - 68 };
        FillRound(dc, g_cardBtn, C_CARD, C_BORDER, 8);
        TextBox(dc, g_cardBtn, L"选择监控指标", C_TEXT, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else g_cardBtn = RECT{ 0, 0, 0, 0 };
    // bottom: running state
    int by = rc.bottom - 60;
    HBRUSH stb = CreateSolidBrush(g_st.running ? C_GREEN : RGB(154, 160, 170));
    RECT dot{ 20, by + 4, 28, by + 12 };
    HGDIOBJ ob = SelectObject(dc, stb); HGDIOBJ onp = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, dot.left, dot.top, dot.right, dot.bottom);
    SelectObject(dc, onp); SelectObject(dc, ob); DeleteObject(stb);
    TextAt(dc, 36, by, g_st.running ? L"采集中" : L"待机", C_MUTED, g_fSmall);
}

// ---------------- pages ----------------
#include <intrin.h>
#include "amd_models.h"

static std::wstring CpuNameString() {
    wchar_t buf[160] = L""; HKEY k;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        DWORD sz = sizeof(buf), type = 0;
        RegQueryValueExW(k, L"ProcessorNameString", nullptr, &type, (LPBYTE)buf, &sz);
        RegCloseKey(k);
    }
    return buf;
}
static int AmdSpecBoostMHz(const std::wstring& cpuName) {
    std::wstring kn;
    for (wchar_t ch : cpuName) {
        if (ch >= L'A' && ch <= L'Z') kn += (wchar_t)(ch + 32);
        else if ((ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9')) kn += ch;
    }
    int best = 0; size_t bestLen = 0;
    for (int i = 0; i < kAmdSpecCount; ++i) {
        std::wstring key(kAmdSpecs[i].key);
        if (key.size() <= bestLen) continue;
        if (kn.find(key) != std::wstring::npos) { best = kAmdSpecs[i].boostMHz; bestLen = key.size(); }
    }
    return best;
}
static int CpuidFamModel(int& fam, int& model) {
    int r[4]; __cpuid(r, 0); if (r[0] < 1) return 0;
    __cpuid(r, 1); int eax = r[0];
    int bf = (eax >> 8) & 0xF, ef = (eax >> 20) & 0xFF;
    fam = (bf == 0xF) ? bf + ef : bf;
    int bm = (eax >> 4) & 0xF, em = (eax >> 16) & 0xF;
    model = (bf == 0xF) ? (bm | (em << 4)) : bm;
    return 1;
}
static const wchar_t* AmdArchName(int fam, int model) {
    int m = model & 0xFFF;
    if (fam == 0x17) {
        if (m == 0x01) return L"Zen (Summit Ridge)";
        if (m == 0x08) return L"Zen+ (Pinnacle Ridge)";
        if (m == 0x11) return L"Zen (Raven Ridge)";
        if (m == 0x18) return L"Zen+ (Picasso)";
        if (m == 0x20) return L"Zen (Dali)";
        if (m == 0x31) return L"Zen2 (Rome)";
        if (m == 0x60) return L"Zen2 (Renoir)";
        if (m == 0x68) return L"Zen2 (Lucienne)";
        if (m == 0x70 || m == 0x71) return L"Zen2 (Matisse)";
        if (m == 0x90) return L"Zen2 (Van Gogh)";
        return L"Zen 家族 (17h)";
    }
    if (fam == 0x19) {
        if (m == 0x00 || m == 0x01) return L"Zen3 (Milan)";
        if (m == 0x21) return L"Zen3 (Vermeer)";
        if (m == 0x40 || m == 0x44) return L"Zen3+ (Rembrandt)";
        if (m == 0x50) return L"Zen3 (Cezanne)";
        if (m == 0x60 || m == 0x61) return L"Zen4 (Raphael)";
        if (m == 0x70 || m == 0x74 || m == 0x75) return L"Zen4 (Phoenix/Hawk Point)";
        return L"Zen3 / Zen4 家族 (19h)";
    }
    if (fam == 0x1A) return L"Zen5 (Granite Ridge / Turin)";
    return L"AMD (未知家族)";
}

static void DrawMonitor(HDC dc, RECT body, double now) {
    const int gap = 10;
    int vis[10]; int nv = 0;
    for (int i = 0; i < 10; ++i) if (g_cardOn[i]) vis[nv++] = i;
    int rows = (nv + 1) / 2; if (rows < 1) rows = 1;
    int cw = (body.right - body.left - gap) / 2;
    int ch = (body.bottom - body.top - (rows - 1) * gap) / rows;
    auto rectOf = [&](int id) -> RECT {
        for (int k = 0; k < nv; ++k) if (vis[k] == id) {
            int col = k % 2, row = k / 2;
            int x = body.left + col * (cw + gap);
            int y = body.top + row * (ch + gap);
            return RECT{ x, y, x + cw, y + ch };
        }
        return RECT{ 0, 0, 0, 0 };
    };
    wchar_t val[64], sub[128];
    if (nv == 0) {
        RECT tr{ body.left, body.top + 40, body.right, body.top + 90 };
        TextBox(dc, tr, L"没有勾选任何监控指标。点左下角「选择监控指标」勾选要显示的项目。", C_MUTED, g_fBody, DT_CENTER | DT_SINGLELINE);
    }
    if (g_cardOn[0]) {
        Stats s = CalcStats(g_st.ipc, now, kWin);
        swprintf_s(val, L"%.3f", g_st.ipc.Last());
        swprintf_s(sub, L"avg %.3f  p99 %.3f  max %.3f", s.avg, s.p99, s.mx);
        DrawChartCard(dc, rectOf(0), L"IPC  每周期指令数", val, sub, g_st.ipc, now, C_ACCENT, 0, true, 2, L"");
    }
    if (g_cardOn[1]) {
        Stats s = CalcStats(g_st.l3Pct, now, kWin);
        swprintf_s(val, L"%.2f%%", g_st.l3Pct.Last());
        swprintf_s(sub, L"avg %.2f  p99 %.2f  max %.2f", s.avg, s.p99, s.mx);
        DrawChartCard(dc, rectOf(1), L"L3 缺失率 (%)", val, sub, g_st.l3Pct, now, C_ORANGE, 100, false, 0, L"");
    }
    if (g_cardOn[2]) DrawCoreCard(dc, rectOf(2), now);
    if (g_cardOn[3]) {
        Stats s = CalcStats(g_st.frame, now, kWin);
        swprintf_s(val, L"%.2f ms", g_st.frame.Last());
        swprintf_s(sub, L"avg %.2f  p99 %.2f  max %.2f  (%d 帧)", s.avg, s.p99, s.mx, s.n);
        DrawChartCard(dc, rectOf(3), L"帧时间 (ms)", val, sub, g_st.frame, now, C_GREEN, 0, true, 2, L"");
    }
    if (g_cardOn[4]) {
        Stats s = CalcStats(g_st.effFreq, now, kWin);
        swprintf_s(val, L"%.0f MHz", g_st.effFreq.Last());
        swprintf_s(sub, L"avg %.0f  p99 %.0f  max %.0f  基准 %.0f", s.avg, s.p99, s.mx, g_st.sys.BaseMHz());
        DrawChartCard(dc, rectOf(4), L"CPU 有效频率 (MHz)", val, sub, g_st.effFreq, now, C_CYAN, 0, true, 0, L"");
    }
    if (g_cardOn[5]) {
        Stats s = CalcStats(g_st.power, now, kWin);
        swprintf_s(val, L"%.1f W", g_st.power.Last());
        swprintf_s(sub, L"avg %.1f  p99 %.1f  max %.1f", s.avg, s.p99, s.mx);
        DrawChartCard(dc, rectOf(5), L"功耗 (W)", val, sub, g_st.power, now, C_PURPLE, 0, true, 1, L"");
    }
    if (g_cardOn[6]) {
        Stats s = CalcStats(g_st.temp, now, kWin);
        bool ok = !g_st.temp.Empty();
        swprintf_s(val, ok ? L"%.1f °C" : L"不可用", g_st.temp.Last());
        swprintf_s(sub, ok ? L"avg %.1f  p99 %.1f  max %.1f" : L"本机无温度传感器接口", s.avg, s.p99, s.mx);
        if (g_st.sysLast.ccdCount > 0 && ok) {
            wchar_t ccd[72]; swprintf_s(ccd, L"  · CCD1 %.1f", g_st.sysLast.ccd[0]);
            if (g_st.sysLast.ccdCount > 1) { wchar_t c2[40]; swprintf_s(c2, L" / CCD2 %.1f", g_st.sysLast.ccd[1]); wcscat_s(ccd, c2); }
            wcscat_s(sub, ccd);
        }
        DrawChartCard(dc, rectOf(6), L"温度 (°C)", val, sub, g_st.temp, now, C_RED, 0, true, 1, L"");
    }
    if (g_cardOn[7]) {
        Stats s = CalcStats(g_st.vid, now, kWin);
        bool ok = !g_st.vid.Empty();
        swprintf_s(val, ok ? L"%.3f V" : L"不可用", g_st.vid.Last());
        swprintf_s(sub, ok ? L"avg %.3f  p99 %.3f  max %.3f" : L"需要 SVI2 传感器驱动", s.avg, s.p99, s.mx);
        DrawChartCard(dc, rectOf(7), L"VID 电压 (V)", val, sub, g_st.vid, now, C_YELLOW, 0, true, 3, L"");
    }
    if (g_cardOn[8]) {
        Stats s = CalcStats(g_st.memBw, now, kWin);
        bool ok = !g_st.memBw.Empty();
        swprintf_s(val, ok ? L"%.2f GB/s" : L"不可用", g_st.memBw.Last());
        swprintf_s(sub, ok ? L"avg %.2f  p99 %.2f  max %.2f" : L"uProf 未提供该指标", s.avg, s.p99, s.mx);
        DrawChartCard(dc, rectOf(8), L"内存带宽 (GB/s)", val, sub, g_st.memBw, now, C_CYAN, 0, true, 2, L"");
    }
    if (g_cardOn[9]) {
        Stats s = CalcStats(g_st.brMiss, now, kWin);
        bool ok = !g_st.brMiss.Empty();
        swprintf_s(val, ok ? L"%.2f ‰" : L"不可用", g_st.brMiss.Last());
        swprintf_s(sub, ok ? L"avg %.2f  p99 %.2f  max %.2f" : L"uProf 未提供该指标", s.avg, s.p99, s.mx);
        DrawChartCard(dc, rectOf(9), L"分支预测失误 (‰ 每千条指令)", val, sub, g_st.brMiss, now, C_ORANGE, 0, true, 1, L"");
    }
    if (g_cardPanel) {
        int pw = 388;
        RECT pn{ body.right - pw - 8, body.top + 8, body.right - 8, body.top + 8 + 84 + 5 * 40 };
        FillRound(dc, pn, C_CARD, C_BORDER, 14);
        TextAt(dc, pn.left + 18, pn.top + 14, L"监控指标", C_TEXT, g_fH1);
        TextAt(dc, pn.left + 18, pn.top + 42, L"点击勾选要显示在监控页的卡片", C_MUTED, g_fTiny);
        int cw2 = (pw - 36 - 8) / 2, chh = 32, gyy = 8;
        for (int i = 0; i < 10; ++i) {
            int cx = i % 2, cy = i / 2;
            RECT r{ pn.left + 18 + cx * (cw2 + gyy), pn.top + 70 + cy * (chh + gyy), pn.left + 18 + cx * (cw2 + gyy) + cw2, pn.top + 70 + cy * (chh + gyy) + chh };
            g_cardRows[i] = r;
            if (g_cardOn[i]) FillRound(dc, r, C_SELBG, C_ACCENT, 8);
            else FillRound(dc, r, C_BG, C_BORDER, 8);
            wchar_t lbl[80]; swprintf_s(lbl, L"%s %s", g_cardOn[i] ? L"●" : L"○", kCardNames[i]);
            TextBox(dc, r, lbl, g_cardOn[i] ? C_TEXT : C_MUTED, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }
}

static std::wstring ReportDir() {
    wchar_t buf[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    std::wstring base = std::wstring(buf) + L"\\PerfMonitor";
    CreateDirectoryW(base.c_str(), nullptr);
    std::wstring d = base + L"\\reports";
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}

static void SaveReport(double fromT) {
    if (g_st.ipc.p.size() < 2) return;
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t fn[96];
    swprintf_s(fn, L"report_%04d%02d%02d_%02d%02d%02d.txt", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::wstring path = ReportDir() + L"\\" + fn;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"w, ccs=UTF-8") != 0 || !f) return;

    double now = NowSec();
    double win = (fromT > 0 && now > fromT) ? (now - fromT + 0.01) : 1e9;
    Stats ipc = CalcStats(g_st.ipc, now, win);
    Stats l3 = CalcStats(g_st.l3Pct, now, win);
    Stats lat = CalcStats(g_st.l3Lat, now, win);
    Stats fr = CalcStats(g_st.frame, now, win);
    Stats ef = CalcStats(g_st.effFreq, now, win);
    Stats pw = CalcStats(g_st.power, now, win);
    Stats tp = CalcStats(g_st.temp, now, win);
    Stats vd = CalcStats(g_st.vid, now, win);

    fwprintf(f, L"name=%04d-%02d-%02d %02d:%02d:%02d\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    int recN = 0; for (auto& pt : g_st.ipc.p) if (pt.t >= fromT) ++recN;
    fwprintf(f, L"samples=%d\n", recN);
    { double dur = 0; if (recN >= 1) dur = g_st.ipc.p.back().t - fromT; if (dur < 0) dur = 0; fwprintf(f, L"duration=%.1f\n", dur); }
    fwprintf(f, L"ipc_avg=%.4f\nipc_p99=%.4f\n", ipc.avg, ipc.p99);
    fwprintf(f, L"l3_avg=%.3f\nl3_p99=%.3f\n", l3.avg, l3.p99);
    fwprintf(f, L"lat_avg=%.2f\n", lat.avg);
    fwprintf(f, L"frame_avg=%.3f\nframe_p99=%.3f\nframe_max=%.3f\nframe_n=%d\n", fr.avg, fr.p99, fr.mx, fr.n);
    { std::vector<double> fv; for (auto& pt : g_st.frame.p) if (pt.t >= fromT) fv.push_back(pt.v);
      if (fv.size() >= 2) { std::vector<double> sv2 = fv; std::sort(sv2.begin(), sv2.end()); auto pct = [&](double q) { size_t i = (size_t)(q * (sv2.size() - 1)); return sv2[i]; }; double med = pct(0.5), p999 = pct(0.999); size_t n1 = sv2.size() / 100; if (n1 < 1) n1 = 1; double w1 = 0; for (size_t i = sv2.size() - n1; i < sv2.size(); ++i) w1 += sv2[i]; w1 /= (double)n1; size_t n01 = sv2.size() / 1000; if (n01 < 1) n01 = 1; double w01 = 0; for (size_t i = sv2.size() - n01; i < sv2.size(); ++i) w01 += sv2[i]; w01 /= (double)n01; double thr = (1.5 * med > 12.0) ? 1.5 * med : 12.0; int stn = 0; for (double vv : fv) if (vv > thr) ++stn;
        fwprintf(f, L"fps_avg=%.1f\nfps_1low=%.1f\nfps_01low=%.1f\nframe_p50=%.3f\nframe_p999=%.3f\nstutter_n=%d\nstutter_thr=%.2f\n", fr.avg > 0 ? 1000.0 / fr.avg : 0.0, w1 > 0 ? 1000.0 / w1 : 0.0, w01 > 0 ? 1000.0 / w01 : 0.0, med, p999, stn, thr); } }
    fwprintf(f, L"eff_avg=%.1f\neff_max=%.1f\n", ef.avg, ef.mx);
    fwprintf(f, L"power_avg=%.2f\npower_max=%.2f\n", pw.avg, pw.mx);
    fwprintf(f, L"temp_avg=%.1f\ntemp_has=%d\n", tp.avg, tp.n ? 1 : 0);
    fwprintf(f, L"vid_avg=%.3f\nvid_has=%d\n", vd.avg, vd.n ? 1 : 0);
    fwprintf(f, L"target=%s\n", g_st.targetLabel.c_str());

    // sparkline series (downsampled to <= 400 points)
    auto dump = [&](const wchar_t* key, const Curve& c) {
        fwprintf(f, L"%s=", key);
        size_t n = c.p.size();
        size_t s0 = 0; while (s0 < n && c.p[s0].t < fromT) ++s0;
        size_t step = (n - s0) > 400 ? (n - s0) / 400 : 1;
        bool first = true;
        for (size_t i = s0; i < n; i += step) {
            fwprintf(f, first ? L"%.4f" : L",%.4f", c.p[i].v);
            first = false;
        }
        fwprintf(f, L"\n");
    };
    dump(L"series_ipc", g_st.ipc);
    dump(L"series_frame", g_st.frame);
    dump(L"series_l3", g_st.l3Pct);
    dump(L"series_eff", g_st.effFreq);
    dump(L"series_power", g_st.power);
    dump(L"series_temp", g_st.temp);
    dump(L"series_vid", g_st.vid);
    dump(L"series_mem", g_st.memPct);
    for (size_t ci = 0; ci < g_st.util.size() && ci < 64; ++ci) {
        wchar_t kk[32]; swprintf_s(kk, L"series_core%zu", ci);
        dump(kk, g_st.util[ci]);
    }

    fclose(f);
}

static void LoadReports() {
    g_st.reports.clear();
    std::wstring dir = ReportDir();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\report_*.txt").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::wstring path = dir + L"\\" + fd.cFileName;
            ReportSummary s; s.file = path;
            FILE* f = nullptr;
            if (_wfopen_s(&f, path.c_str(), L"r, ccs=UTF-8") == 0 && f) {
                wchar_t line[4096];
                while (fgetws(line, 4096, f)) {
                    std::wstring L(line);
                    while (!L.empty() && (L.back() == L'\n' || L.back() == L'\r')) L.pop_back();
                    auto eq = L.find(L'=');
                    if (eq == std::wstring::npos) continue;
                    std::wstring k = L.substr(0, eq), v = L.substr(eq + 1);
                    if (k == L"name") s.name = v;
                    else if (k == L"samples") s.samples = _wtoi(v.c_str());
                    else if (k == L"duration") s.duration = _wtof(v.c_str());
                    else if (k == L"ipc_avg") s.ipcAvg = _wtof(v.c_str());
                    else if (k == L"l3_avg") s.l3Avg = _wtof(v.c_str());
                    else if (k == L"lat_avg") s.l3LatAvg = _wtof(v.c_str());
                    else if (k == L"frame_avg") s.frameAvg = _wtof(v.c_str());
                    else if (k == L"frame_p99") s.frameP99 = _wtof(v.c_str());
                    else if (k == L"frame_max") s.frameMax = _wtof(v.c_str());
                    else if (k == L"frame_n") s.hasFrame = _wtoi(v.c_str()) > 0;
        else if (k == L"fps_avg") s.fpsAvg = _wtof(v.c_str());
        else if (k == L"fps_1low") s.fps1Low = _wtof(v.c_str());
        else if (k == L"fps_01low") s.fps01Low = _wtof(v.c_str());
        else if (k == L"frame_p50") s.frameP50 = _wtof(v.c_str());
        else if (k == L"frame_p999") s.frameP999 = _wtof(v.c_str());
        else if (k == L"stutter_n") s.stutterN = _wtoi(v.c_str());
        else if (k == L"stutter_thr") s.stutterThr = _wtof(v.c_str());
                    else if (k == L"eff_avg") s.effAvg = _wtof(v.c_str());
                    else if (k == L"power_avg") s.powerAvg = _wtof(v.c_str());
                    else if (k == L"temp_avg") s.tempAvg = _wtof(v.c_str());
                    else if (k == L"temp_has") s.hasTemp = _wtoi(v.c_str()) > 0;
                    else if (k == L"vid_avg") s.vidAvg = _wtof(v.c_str());
                    else if (k == L"vid_has") s.hasVid = _wtoi(v.c_str()) > 0;
                    else if (k == L"time") s.time = v;
                }
                fclose(f);
            }
            if (s.name.empty()) s.name = fd.cFileName;
            g_st.reports.push_back(s);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    // newest first by name (timestamped)
    std::sort(g_st.reports.begin(), g_st.reports.end(), [](const ReportSummary& a, const ReportSummary& b) { return a.name > b.name; });
    if (g_st.selReport >= (int)g_st.reports.size()) g_st.selReport = -1;
}

static void LoadReportDetail(int idx) {
    g_st.detail = ReportDetail{};
    if (idx < 0 || idx >= (int)g_st.reports.size()) return;
    const std::wstring& path = g_st.reports[idx].file;
    g_st.detail.s = g_st.reports[idx];
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"r, ccs=UTF-8") != 0 || !f) return;
    wchar_t line[8192];
    while (fgetws(line, 8192, f)) {
        std::wstring L(line);
        while (!L.empty() && (L.back() == L'\n' || L.back() == L'\r')) L.pop_back();
        auto eq = L.find(L'=');
        if (eq == std::wstring::npos) continue;
        std::wstring k = L.substr(0, eq), v = L.substr(eq + 1);
        auto parseSeries = [&](std::vector<float>& outS) {
            std::wstringstream ss(v);
            std::wstring item;
            while (std::getline(ss, item, L',')) { try { outS.push_back((float)_wtof(item.c_str())); } catch (...) {} }
        };
        if (k == L"series_ipc") parseSeries(g_st.detail.ipcSeries);
        else if (k == L"series_frame") parseSeries(g_st.detail.frameSeries);
        else if (k == L"series_l3") parseSeries(g_st.detail.l3Series);
        else if (k == L"series_eff") parseSeries(g_st.detail.effSeries);
        else if (k == L"series_power") parseSeries(g_st.detail.powerSeries);
        else if (k == L"series_temp") parseSeries(g_st.detail.tempSeries);
        else if (k == L"series_vid") parseSeries(g_st.detail.vidSeries);
        else if (k == L"series_mem") parseSeries(g_st.detail.memSeries);
        else if (k.rfind(L"series_core", 0) == 0 && k.size() > 11) {
            int ci = _wtoi(k.c_str() + 11);
            if (ci >= 0 && ci < 64) {
                if ((int)g_st.detail.coreSeries.size() <= ci) g_st.detail.coreSeries.resize(ci + 1);
                parseSeries(g_st.detail.coreSeries[ci]);
            }
        }
    }
    fclose(f);
    g_st.detail.loaded = true;
}

static void DrawSpark(HDC dc, RECT r, const std::vector<float>& vals, COLORREF col) {
    if (vals.size() < 2 || r.right <= r.left || r.bottom <= r.top) return;
    float mn = vals[0], mx = vals[0];
    for (float v : vals) { if (v < mn) mn = v; if (v > mx) mx = v; }
    if (mx - mn < 1e-6f) mx = mn + 1;
    HPEN pen = CreatePen(PS_SOLID, 2, col);
    HGDIOBJ op = SelectObject(dc, pen);
    POINT prev{};
    for (size_t i = 0; i < vals.size(); ++i) {
        int x = r.left + (int)((double)i / (vals.size() - 1) * (r.right - r.left));
        int y = r.bottom - (int)((vals[i] - mn) / (mx - mn) * (r.bottom - r.top));
        if (i == 0) prev = POINT{ x, y };
        else { MoveToEx(dc, prev.x, prev.y, nullptr); LineTo(dc, x, y); prev = POINT{ x, y }; }
    }
    SelectObject(dc, op); DeleteObject(pen);
}

static double g_resT0 = 0.0;   // report result animation start

static void DrawRepSpark(HDC dc, RECT r, const std::vector<float>& v, COLORREF col, double reveal) {
    if (v.size() < 2 || reveal <= 0) return;
    float mn = v[0], mx = v[0];
    for (float x : v) { if (x < mn) mn = x; if (x > mx) mx = x; }
    if (mx - mn < 1e-6f) mx = mn + 1.0f;
    int w = (int)((r.right - r.left) * reveal);
    if (w < 2) return;
    HRGN clip = CreateRectRgn(r.left, r.top, r.left + w, r.bottom);
    int sv = SaveDC(dc); SelectClipRgn(dc, clip);
    HPEN pen = CreatePen(PS_SOLID, 2, col);
    HGDIOBJ op = SelectObject(dc, pen);
    POINT prev{};
    for (size_t i = 0; i < v.size(); ++i) {
        int x = r.left + (int)((double)i / (double)(v.size() - 1) * (r.right - r.left));
        int y = r.bottom - (int)((v[i] - mn) / (mx - mn) * (r.bottom - r.top));
        if (i == 0) prev = POINT{ x, y };
        else { MoveToEx(dc, prev.x, prev.y, nullptr); LineTo(dc, x, y); prev = POINT{ x, y }; }
    }
    SelectObject(dc, op); DeleteObject(pen);
    RestoreDC(dc, sv); DeleteObject(clip);
}

static void VecStats(const std::vector<float>& v, double& avg, double& p99, double& mx) {
    avg = p99 = mx = 0;
    if (v.empty()) return;
    struct Ent { const void* p; size_t n; float f; float b; double avg, p99, mx; };
    static Ent cache[256]; static int cn = 0;
    float f0 = v.front(), b0 = v.back();
    for (int i = 0; i < cn; ++i) if (cache[i].p == &v && cache[i].n == v.size() && cache[i].f == f0 && cache[i].b == b0) { avg = cache[i].avg; p99 = cache[i].p99; mx = cache[i].mx; return; }
    std::vector<float> s = v;
    double sum = 0; mx = s[0];
    for (float x : s) { sum += x; if (x > mx) mx = x; }
    avg = sum / s.size();
    std::sort(s.begin(), s.end());
    size_t i = (size_t)std::min<double>((double)s.size() - 1.0, 0.99 * (double)(s.size() - 1));
    p99 = s[i];
    if (cn < 256) cache[cn++] = Ent{ &v, v.size(), f0, b0, avg, p99, mx };
}
static void DrawReportCores(HDC dc, RECT rp, double now) {
    g_detSer = nullptr;
    const ReportDetail& d = g_st.detail;
    g_repBackRect = RECT{ rp.left + 16, rp.top + 10, rp.left + 124, rp.top + 36 };
    FillRound(dc, g_repBackRect, C_BG, C_BORDER, 8);
    TextBox(dc, g_repBackRect, L"← 返回报告", C_TEXT, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_repReplay = RECT{ rp.right - 176, rp.top + 10, rp.right - 84, rp.top + 36 };
    FillRound(dc, g_repReplay, C_BG, C_BORDER, 8);
    TextBox(dc, g_repReplay, L"重播动效", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_repExportBtn = RECT{ rp.right - 352, rp.top + 12, rp.right - 280, rp.top + 36 };
    FillRound(dc, g_repExportBtn, C_BG, C_BORDER, 8);
    TextBox(dc, g_repExportBtn, L"导出", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_repDelBtn = RECT{ rp.right - 274, rp.top + 12, rp.right - 202, rp.top + 36 };
    FillRound(dc, g_repDelBtn, C_BG, C_BORDER, 8);
    TextBox(dc, g_repDelBtn, L"删除", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_repCmpBtn = RECT{ rp.right - 434, rp.top + 12, rp.right - 358, rp.top + 36 };
    FillRound(dc, g_repCmpBtn, g_repCompare ? C_SELBG : C_BG, g_repCompare ? C_ACCENT : C_BORDER, 8);
    TextBox(dc, g_repCmpBtn, L"对比", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    TextAt(dc, rp.left + 136, rp.top + 12, L"报告 / 分核占用", C_MUTED, g_fSmall);
    TextAt(dc, rp.left + 18, rp.top + 46, L"分核占用 · 各核心", C_TEXT, g_fH1);
    { int bn = (int)d.coreSeries.size(); double tot = 0; int busiest = -1, idlest = -1; double bv = -1, lv = 1e9; int samples = 0;
      for (int i = 0; i < bn; ++i) { double a = 0, q = 0, m = 0; VecStats(d.coreSeries[i], a, q, m); tot += a; if (a > bv) { bv = a; busiest = i; } if (a < lv) { lv = a; idlest = i; } if ((int)d.coreSeries[i].size() > samples) samples = (int)d.coreSeries[i].size(); }
      wchar_t sub[200];
      if (bn > 0) swprintf_s(sub, L"均值 %.1f%% · 最忙 C%d %.1f%% · 最闲 C%d %.1f%% · 样本 %d", tot / bn, busiest, bv, idlest, lv, samples);
      else swprintf_s(sub, L"共 0 个核心");
      TextAt(dc, rp.left + 18, rp.top + 78, sub, C_MUTED, g_fSmall); }
    int n0 = (int)d.coreSeries.size();
    int cols = (n0 > 20) ? 8 : 4, gx = 10, gy = 10;
    int cw = (rp.right - rp.left - 36 - (cols - 1) * gx) / cols;
    int chh = (cols > 4) ? 72 : 112;
    int top = rp.top + 106;
    int n = (int)d.coreSeries.size();
    for (int i = 0; i < n && i < 64; ++i) {
        int cx = i % cols, cy = i / cols;
        RECT r{ rp.left + 18 + cx * (cw + gx), top + cy * (chh + gy), rp.left + 18 + cx * (cw + gx) + cw, top + cy * (chh + gy) + chh };
        if (r.bottom > rp.bottom - 12) break;
        g_repCoreRects[i] = r;
        FillRound(dc, r, C_BG, C_BORDER, 10);
        { double a0 = 0, q0 = 0, m0 = 0; VecStats(d.coreSeries[i], a0, q0, m0); const wchar_t* stt = a0 >= 70 ? L"偏忙" : (a0 >= 25 ? L"均衡" : L"空闲"); COLORREF stc = a0 >= 70 ? C_RED : (a0 >= 25 ? C_GREEN : C_MUTED); wchar_t nm[32]; swprintf_s(nm, L"C%d · %s", i, stt); TextAt(dc, r.left + 12, r.top + 8, nm, stc, g_fSmall); }
        const std::vector<float>& cs = d.coreSeries[i];
        double avg = 0, p99 = 0, mx = 0; VecStats(cs, avg, p99, mx);
        wchar_t vb[32]; swprintf_s(vb, cs.empty() ? L"—" : L"%.1f %%", avg);
        TextAt(dc, r.right - 74, r.top + 8, vb, C_TEXT, g_fSmall);
        RECT sp{ r.left + 10, r.top + 40, r.right - 10, r.bottom - 8 };
        if (cs.size() >= 2) {
            double sp0 = now - g_resT0 - 0.12 - (i % 4) * 0.07;
            double spP = sp0 <= 0 ? 0.0 : (sp0 >= 0.86 ? 1.0 : sp0 / 0.86);
            double se = spP <= 0 ? 0.0 : (spP >= 1.0 ? 1.0 : 1.0 - pow(2.0, -10.0 * spP));
            DrawRepSpark(dc, sp, cs, C_CYAN, se);
        }
    }
    if (n == 0) { RECT tr{ rp.left + 18, top, rp.right - 18, top + 40 }; TextBox(dc, tr, L"这份报告没有保存各核心的占用序列。", C_MUTED, g_fBody, DT_LEFT | DT_WORDBREAK); }
}

static void DrawReportDetail(HDC dc, RECT rp, double now) {
    const ReportDetail& d = g_st.detail;
    const ReportSummary& s = d.s;
    int idx = g_repDetail;
    static std::vector<float> s_coreAvg;
    const std::vector<float>* ser = nullptr;
    const wchar_t* name = L"";
    const wchar_t* unit = L"";
    int dec = 2; COLORREF col = C_ACCENT;
    if (idx == 7 && g_repCoreSel < 0) { DrawReportCores(dc, rp, now); return; }
    if (idx == 7 && g_repCoreSel >= 0) {
        static wchar_t s_coreName[40];
        swprintf_s(s_coreName, L"核心 C%d 占用", g_repCoreSel);
        name = s_coreName; dec = 1; col = C_CYAN; unit = L" %";
        if (g_repCoreSel < (int)d.coreSeries.size()) ser = &d.coreSeries[g_repCoreSel];
    } else
    switch (idx) {
    case 0: name = L"IPC（每周期指令数）"; ser = &d.ipcSeries; dec = 3; col = C_ACCENT; break;
    case 1: name = L"L3 缺失率"; ser = &d.l3Series; dec = 2; col = C_ORANGE; unit = L" %"; break;
    case 2: name = L"帧时间 Frame Time"; ser = &d.frameSeries; dec = 2; col = C_GREEN; unit = L" ms"; break;
    case 3: name = L"CPU 有效频率"; ser = &d.effSeries; dec = 0; col = C_CYAN; unit = L" MHz"; break;
    case 4: name = L"功耗"; ser = &d.powerSeries; dec = 1; col = C_PURPLE; unit = L" W"; break;
    case 5: name = L"温度"; ser = &d.tempSeries; dec = 1; col = C_RED; unit = L" °C"; break;
    case 6: name = L"VID 电压"; ser = &d.vidSeries; dec = 3; col = C_YELLOW; unit = L" V"; break;
    case 7: {
        s_coreAvg.clear();
        size_t nn = 0; for (auto& cs : d.coreSeries) if (cs.size() > nn) nn = cs.size();
        s_coreAvg.assign(nn, 0.0f);
        for (size_t i = 0; i < nn; ++i) { float sum = 0; int cnt = 0; for (auto& cs : d.coreSeries) if (i < cs.size()) { sum += cs[i]; ++cnt; } s_coreAvg[i] = cnt ? sum / cnt : 0.0f; }
        name = L"分核占用（各核心平均）"; ser = &s_coreAvg; dec = 1; col = C_CYAN; unit = L" %"; break;
    }
    case 8: name = L"内存使用率"; ser = &d.memSeries; dec = 1; col = C_PURPLE; unit = L" %"; break;
    default: name = L"该指标暂无数据"; break;
    }
    g_repBackRect = RECT{ rp.left + 16, rp.top + 10, rp.left + 124, rp.top + 36 };
    FillRound(dc, g_repBackRect, C_BG, C_BORDER, 8);
    TextBox(dc, g_repBackRect, L"← 返回报告", C_TEXT, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_repReplay = RECT{ rp.right - 176, rp.top + 10, rp.right - 84, rp.top + 36 };
    FillRound(dc, g_repReplay, C_BG, C_BORDER, 8);
    TextBox(dc, g_repReplay, L"重播动效", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    wchar_t crumb[200]; swprintf_s(crumb, L"报告 / %s", name);
    TextAt(dc, rp.left + 136, rp.top + 12, crumb, C_MUTED, g_fSmall);
    TextAt(dc, rp.left + 18, rp.top + 46, name, C_TEXT, g_fH1);
    if (!ser || ser->empty()) {
        RECT tr{ rp.left + 18, rp.top + 100, rp.right - 18, rp.top + 140 };
        TextBox(dc, tr, L"这份报告没有保存该指标的时间序列数据。", C_MUTED, g_fBody, DT_LEFT | DT_WORDBREAK);
        return;
    }
    double avg = 0, p99 = 0, mx = 0; VecStats(*ser, avg, p99, mx);
    wchar_t sv[4][40]; const wchar_t* st[4];
    if (idx == 2) {
        st[0] = L"平均帧时间 / 平均 FPS"; swprintf_s(sv[0], L"%.2f ms · %.0f FPS", avg, s.fpsAvg > 0 ? s.fpsAvg : (avg > 0 ? 1000.0 / avg : 0.0));
        st[1] = L"1% Low FPS"; swprintf_s(sv[1], L"%.0f FPS", s.fps1Low);
        st[2] = L"0.1% Low FPS"; swprintf_s(sv[2], L"%.0f FPS", s.fps01Low);
        st[3] = L"卡顿点 / 阈值"; swprintf_s(sv[3], L"%d · ≥%.1f ms", s.stutterN, s.stutterThr);
    } else {
        st[0] = L"平均值"; swprintf_s(sv[0], L"%.*f%s", dec, avg, unit);
        st[1] = L"P99"; swprintf_s(sv[1], L"%.*f%s", dec, p99, unit);
        st[2] = L"最大值"; swprintf_s(sv[2], L"%.*f%s", dec, mx, unit);
        st[3] = L"样本数"; swprintf_s(sv[3], L"%d", (int)ser->size());
    }
    int kw = (rp.right - rp.left - 36 - 24) / 4;
    for (int i = 0; i < 4; ++i) {
        RECT k{ rp.left + 18 + i * (kw + 8), rp.top + 80, rp.left + 18 + i * (kw + 8) + kw, rp.top + 136 };
        FillRound(dc, k, C_BG, C_BORDER, 10);
        TextAt(dc, k.left + 12, k.top + 8, st[i], C_MUTED, g_fTiny);
        TextAt(dc, k.left + 12, k.top + 26, sv[i], C_TEXT, g_fH1);
    }
    RECT ch{ rp.left + 18, rp.top + 150, rp.right - 18, rp.top + 470 };
    FillRound(dc, ch, C_BG, C_BORDER, 10);
    RECT plot{ ch.left + 60, ch.top + 26, ch.right - 20, ch.bottom - 28 };
    double ymax = mx * 1.12; if (ymax <= 0) ymax = 1.0;
    g_detPlot = plot; g_detSer = ser; g_detDec = dec; g_detUnit = unit;
    HPEN gpen = CreatePen(PS_SOLID, 1, RGB(226, 230, 238));
    HGDIOBJ oldp = SelectObject(dc, gpen);
    for (int i = 0; i <= 4; ++i) {
        int yy = plot.bottom - (plot.bottom - plot.top) * i / 4;
        MoveToEx(dc, plot.left, yy, nullptr); LineTo(dc, plot.right, yy);
        wchar_t lb[32]; swprintf_s(lb, L"%.*f", (dec == 0 ? 0 : (dec > 1 ? 1 : dec)), ymax * i / 4.0);
        RECT lr{ ch.left + 4, yy - 8, plot.left - 6, yy + 8 };
        TextBox(dc, lr, lb, C_MUTED, g_fTiny, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
    }
    for (int i = 0; i <= 4; ++i) { int xx = plot.left + (plot.right - plot.left) * i / 4; MoveToEx(dc, xx, plot.top, nullptr); LineTo(dc, xx, plot.bottom); }
    SelectObject(dc, oldp); DeleteObject(gpen);
    { wchar_t lb[32]; swprintf_s(lb, L"-%.0fs", d.s.duration); TextAt(dc, plot.left, plot.bottom + 6, lb, C_MUTED, g_fTiny); TextAt(dc, plot.right - 20, plot.bottom + 6, L"0s", C_MUTED, g_fTiny); }

    double reveal = (now - g_resT0) / 0.86; if (reveal > 1) reveal = 1; if (reveal < 0) reveal = 0;
    int sd = SaveDC(dc);
    HRGN clip = CreateRectRgn(plot.left, plot.top, plot.left + (int)((plot.right - plot.left) * reveal) + 1, plot.bottom + 1);
    SelectClipRgn(dc, clip);
    HPEN pen = CreatePen(PS_SOLID, 2, col);
    HGDIOBJ op = SelectObject(dc, pen);
    int n = (int)ser->size();
    POINT prev{}; bool hasP = false;
    for (int i = 0; i < n; ++i) {
        int x = plot.left + (int)((double)i / (n > 1 ? n - 1 : 1) * (plot.right - plot.left));
        double v = (*ser)[i]; if (v < 0) v = 0;
        int y = plot.bottom - (int)(v / ymax * (plot.bottom - plot.top));
        POINT cur{ x, y };
        if (!hasP) { prev = cur; hasP = true; }
        else { MoveToEx(dc, prev.x, prev.y, nullptr); LineTo(dc, cur.x, cur.y); prev = cur; }
    }
    SelectObject(dc, op); DeleteObject(pen);
    RestoreDC(dc, sd); DeleteObject(clip);

    if (idx == 2) {
        double thr = s.stutterThr > 0 ? s.stutterThr : (avg * 1.5 > 12.0 ? avg * 1.5 : 12.0);
        int stalls = 0;
        HBRUSH rb = CreateSolidBrush(RGB(244, 143, 177));
        HGDIOBJ ob3 = SelectObject(dc, rb); HGDIOBJ op3 = SelectObject(dc, GetStockObject(NULL_PEN));
        for (int i = 0; i < n; ++i) {
            if ((*ser)[i] <= thr) continue;
            ++stalls;
            if (i > (int)(reveal * (n - 1))) continue;
            int x = plot.left + (int)((double)i / (n > 1 ? n - 1 : 1) * (plot.right - plot.left));
            int y = plot.bottom - (int)((*ser)[i] / ymax * (plot.bottom - plot.top));
            Ellipse(dc, x - 4, y - 4, x + 4, y + 4);
        }
        SelectObject(dc, op3); SelectObject(dc, ob3); DeleteObject(rb);
        if (s.stutterN > 0) stalls = s.stutterN;
        { int ty = plot.bottom - (int)(thr / ymax * (plot.bottom - plot.top)); if (ty > plot.top + 2 && ty < plot.bottom) { HPEN tp2 = CreatePen(PS_DOT, 1, C_RED); HGDIOBJ top2 = SelectObject(dc, tp2); MoveToEx(dc, plot.left, ty, nullptr); LineTo(dc, plot.right, ty); SelectObject(dc, top2); DeleteObject(tp2); wchar_t tl2[64]; swprintf_s(tl2, L"阈值 ≥ %.1f ms", thr); TextAt(dc, plot.right - 110, ty + 2, tl2, C_RED, g_fTiny); } }
        wchar_t lg[140]; swprintf_s(lg, L"卡顿点 %d 个 · 阈值 ≥ %.1f ms", stalls, thr);
        TextAt(dc, plot.left + 8, plot.top + 2, lg, C_RED, g_fTiny);
    }
    if (reveal >= 1.0) {
        int mi = 0; for (int i = 1; i < n; ++i) if ((*ser)[i] > (*ser)[mi]) mi = i;
        int x = plot.left + (int)((double)mi / (n > 1 ? n - 1 : 1) * (plot.right - plot.left));
        int y = plot.bottom - (int)((*ser)[mi] / ymax * (plot.bottom - plot.top));
        HBRUSH b = CreateSolidBrush(col); HGDIOBJ ob2 = SelectObject(dc, b); HGDIOBJ op2 = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, x - 4, y - 4, x + 4, y + 4);
        SelectObject(dc, op2); SelectObject(dc, ob2); DeleteObject(b);
        wchar_t ml[48]; swprintf_s(ml, L"max %.*f%s", dec, mx, unit);
        TextAt(dc, x + 10 < plot.right - 100 ? x + 10 : x - 100, y - 18, ml, C_TEXT, g_fTiny);
    }
    if (g_detSer == ser && n > 1 && g_mousePos.x >= plot.left && g_mousePos.x <= plot.right && g_mousePos.y >= plot.top && g_mousePos.y <= plot.bottom) {
        int hi = (int)lround((double)(g_mousePos.x - plot.left) / (plot.right - plot.left) * (n - 1));
        if (hi < 0) hi = 0; if (hi > n - 1) hi = n - 1;
        int hx = plot.left + (int)((double)hi / (n - 1) * (plot.right - plot.left));
        HPEN cpen = CreatePen(PS_SOLID, 1, RGB(160, 166, 180));
        HGDIOBJ cop = SelectObject(dc, cpen);
        MoveToEx(dc, hx, plot.top, nullptr); LineTo(dc, hx, plot.bottom);
        SelectObject(dc, cop); DeleteObject(cpen);
        int hy = plot.bottom - (int)((*ser)[hi] / ymax * (plot.bottom - plot.top));
        HBRUSH hb = CreateSolidBrush(col); HGDIOBJ hob = SelectObject(dc, hb); HGDIOBJ hop = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, hx - 5, hy - 5, hx + 5, hy + 5);
        SelectObject(dc, hop); SelectObject(dc, hob); DeleteObject(hb);
        double tt = -(double)(n - 1 - hi) * (d.s.duration / (n - 1));
        wchar_t rd[128];
        if (idx == 2 && s.stutterThr > 0 && (*ser)[hi] > s.stutterThr) swprintf_s(rd, L"%.1fs   %.*f%s   卡顿点", tt, dec, (double)(*ser)[hi], unit);
        else swprintf_s(rd, L"%.1fs   %.*f%s", tt, dec, (double)(*ser)[hi], unit);
        int bw2 = 150; int bx = hx + 12; if (bx + bw2 > ch.right - 8) bx = hx - 12 - bw2; int byy = ch.top + 8;
        RECT rb{ bx, byy, bx + bw2, byy + 26 };
        FillRound(dc, rb, RGB(255,255,255), C_BORDER, 8);
        TextBox(dc, rb, rd, C_TEXT, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    std::wstring ex, ad;
    switch (idx) {
    case 0: ex = L"IPC 是每个时钟周期退休的指令数，越高说明 CPU 流水线干得越满。"; ad = L"IPC 持续低于 1 通常对应访存或分支预测受限；可结合 L3 缺失率与分支预测失误率进一步判断。"; break;
    case 1: ex = L"L3 缺失率表示最后一次缓存查询落空、必须去内存取数据的比例。"; ad = L"L3 缺失率持续高于 25% 通常对应内存子系统受限；可通过开启 XMP/EXPO、提高内存频率或收紧时序改善。"; break;
    case 2: ex = L"帧时间越低越流畅；1% Low 反映最差那 1% 的帧，卡顿点是超过 max(1.35×平均, 12ms) 的帧。"; ad = L"卡顿点较多时，可依次排查后台叠加层、录屏、浏览器标签、电源计划与显卡驱动。"; break;
    case 3: ex = L"有效频率 = 基准频率 × PDH % Processor Performance；加速（turbo）时会高于基准，这是正常的。"; ad = L"有效频率长期低于基准频率，通常来自功耗或温度限制、或节能降频策略。"; break;
    case 4: ex = L"功耗是 CPU 封装（Package）的实时功率。"; ad = L"接近功耗墙时频率会回落；可在 BIOS 中检查 PBO / PPT 设置与散热条件。"; break;
    case 5: ex = L"温度来自 CPU 的 Tctl/Tdie 传感器（SMN 0x59800，按 k10temp 公式解码）。"; ad = L"平均温度持续高于 72 °C 时：若平均电压高于 1.36 V，建议降低电压；低于 1.36 V 则建议检查散热。"; break;
    case 6: ex = L"VID 电压来自 SVI2 TFN 遥测（SMN 0x5A010），1.550 − 0.00625 × code。"; ad = L"平均电压高于 1.36 V 时建议降低电压（BIOS 负偏移，需自行验证稳定性）；电压越高，功耗与温度越高。"; break;
    case 7: ex = L"分核占用是各核心的忙碌百分比（这里展示各核心的平均值）。"; ad = L"个别核心接近 100% 而其余核心空闲，属于单线程瓶颈，帧率受主线程限制。"; break;
    case 8: ex = L"内存占用是系统物理内存的使用比例。"; ad = L"内存占用接近上限时系统会频繁换页到磁盘，导致卡顿；可关闭后台程序或增加内存。"; break;
    default: ex = L"这份报告没有该指标的序列。"; ad = L"重新录制一份报告即可看到。"; break;
    }
    int by = ch.bottom + 12;
    RECT b1{ rp.left + 18, by, rp.right - 18, rp.bottom - 12 };
    FillRound(dc, b1, C_BG, C_BORDER, 12);
    TextAt(dc, b1.left + 16, b1.top + 10, L"说明", C_TEXT, g_fBody);
    RECT t1{ b1.left + 16, b1.top + 36, b1.right - 16, b1.bottom - 8 };
    { std::wstring both = ex; if (!both.empty() && !ad.empty()) both += L"  "; both += ad; TextBox(dc, t1, both.c_str(), C_MUTED, g_fSmall, DT_LEFT | DT_WORDBREAK); }
}

static void LoadFavs() { g_favs.clear(); wchar_t ad[MAX_PATH] = { 0 }; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH); FILE* f = nullptr; if (_wfopen_s(&f, (std::wstring(ad) + L"\\PerfMonitor\\favorites.txt").c_str(), L"r, ccs=UTF-8") == 0 && f) { wchar_t line[512]; while (fgetws(line, 512, f)) { std::wstring x = line; while (!x.empty() && (x.back() == L'\n' || x.back() == L'\r')) x.pop_back(); if (!x.empty()) g_favs.push_back(x); } fclose(f); } }
static bool IsFav(const std::wstring& f) { for (auto& x : g_favs) if (x == f) return true; return false; }
static void SaveFavs() { wchar_t ad[MAX_PATH] = { 0 }; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH); std::wstring dir = std::wstring(ad) + L"\\PerfMonitor"; CreateDirectoryW(dir.c_str(), nullptr); FILE* f = nullptr; if (_wfopen_s(&f, (dir + L"\\favorites.txt").c_str(), L"w, ccs=UTF-8") == 0 && f) { for (auto& x : g_favs) fwprintf(f, L"%s\n", x.c_str()); fclose(f); } }
static void DrawCompare(HDC dc, RECT rp, double now) {
    (void)now;
    if (!g_cmpA.loaded) g_cmpA = g_st.detail;
    g_repBackRect = RECT{ rp.left + 16, rp.top + 10, rp.left + 124, rp.top + 36 };
    FillRound(dc, g_repBackRect, C_BG, C_BORDER, 8);
    TextBox(dc, g_repBackRect, L"← 返回报告", C_TEXT, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    TextAt(dc, rp.left + 136, rp.top + 12, L"报告 / 对比", C_MUTED, g_fSmall);
    bool hasB = (g_repCmpB >= 0 && g_repCmpB < (int)g_st.reports.size() && g_st.detail.loaded && g_repCmpB != g_st.selReport);
    int innerL = rp.left + 14, innerR = rp.right - 14, innerT = rp.top + 46, innerB = rp.bottom - 12;
    int innerW = innerR - innerL, innerH = innerB - innerT;
    int rightW = innerW * 34 / 100; if (rightW < 250) rightW = 250;
    int leftW = innerW - rightW - 12;
    RECT L{ innerL, innerT, innerL + leftW, innerB };
    FillRound(dc, L, C_CARD, C_BORDER, 12);
    TextAt(dc, L.left + 16, L.top + 10, L"A/B 报告对比", C_TEXT, g_fH1);
    g_repSwapBtn = RECT{ L.right - 104, L.top + 12, L.right - 14, L.top + 34 };
    FillRound(dc, g_repSwapBtn, C_BG, C_BORDER, 8);
    TextBox(dc, g_repSwapBtn, L"互换 A / B", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    std::wstring asub = g_cmpA.loaded ? g_cmpA.s.name : L"";
    TextAt(dc, L.left + 16, L.top + 34, (L"A · " + asub + (hasB ? (L"   /   B · " + g_st.detail.s.name) : L"")).c_str(), C_MUTED, g_fTiny);
    if (!hasB) {
        RECT tr{ L.left + 16, L.top + 90, L.right - 16, L.top + 140 };
        TextBox(dc, tr, L"点击左侧另一份报告选择对比对象（B）。", C_MUTED, g_fBody, DT_LEFT | DT_WORDBREAK);
        return;
    }
    const ReportSummary& a = g_cmpA.s;
    const ReportSummary& b = g_st.detail.s;
    // legend
    { int ly = L.top + 58; FillRound(dc, RECT{ L.left + 16, ly + 5, L.left + 28, ly + 9 }, RGB(94, 106, 210), RGB(94, 106, 210), 2); TextBox(dc, RECT{ L.left + 34, ly - 2, L.left + 320, ly + 18 }, (L"A · " + a.name).c_str(), C_TEXT, g_fTiny, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX); }
    { int ly = L.top + 76; FillRound(dc, RECT{ L.left + 16, ly + 5, L.left + 28, ly + 9 }, RGB(31, 164, 154), RGB(31, 164, 154), 2); TextBox(dc, RECT{ L.left + 34, ly - 2, L.left + 320, ly + 18 }, (L"B · " + b.name).c_str(), C_TEXT, g_fTiny, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX); }
    const std::vector<float>* sa = nullptr; const std::vector<float>* sb = nullptr; const wchar_t* sm = L"";
    if (g_cmpA.frameSeries.size() >= 2 && g_st.detail.frameSeries.size() >= 2) { sa = &g_cmpA.frameSeries; sb = &g_st.detail.frameSeries; sm = L"帧时间 (ms)"; }
    else if (g_cmpA.ipcSeries.size() >= 2 && g_st.detail.ipcSeries.size() >= 2) { sa = &g_cmpA.ipcSeries; sb = &g_st.detail.ipcSeries; sm = L"IPC"; }
    RECT plot{ L.left + 16, L.top + 124, L.right - 16, L.bottom - 160 };
    if (plot.bottom > plot.top + 40) {
        if (!sa || !sb) {
            TextBox(dc, plot, L"两份报告没有可对比的时间序列。", C_MUTED, g_fBody, DT_LEFT | DT_WORDBREAK);
        } else {
            double mx = 0; for (float f : *sa) if (f > mx) mx = f; for (float f : *sb) if (f > mx) mx = f; if (mx <= 0) mx = 1.0;
            HPEN gpen = CreatePen(PS_SOLID, 1, RGB(232, 234, 240)); HGDIOBJ og = SelectObject(dc, gpen);
            for (int k = 0; k <= 3; ++k) { int y = plot.bottom - k * (plot.bottom - plot.top) / 3; MoveToEx(dc, plot.left, y, nullptr); LineTo(dc, plot.right, y); }
            SelectObject(dc, og); DeleteObject(gpen);
            auto line = [&](const std::vector<float>& v, COLORREF col) {
                HPEN pen = CreatePen(PS_SOLID, 2, col); HGDIOBJ op = SelectObject(dc, pen);
                for (size_t i = 0; i < v.size(); ++i) { int x = plot.left + (int)((double)i / (double)(v.size() - 1) * (plot.right - plot.left)); int y = plot.bottom - (int)((double)v[i] / mx * (plot.bottom - plot.top)); if (i == 0) MoveToEx(dc, x, y, nullptr); else LineTo(dc, x, y); }
                SelectObject(dc, op); DeleteObject(pen);
            };
            line(*sa, RGB(94, 106, 210));
            line(*sb, RGB(31, 164, 154));
            TextAt(dc, plot.left, plot.top - 16, sm, C_MUTED, g_fTiny);
            double dur = a.duration > b.duration ? a.duration : b.duration; if (dur <= 0) dur = 1;
            for (int k = 0; k <= 4; ++k) { int sec = (int)(dur * k / 4.0); wchar_t lb[16]; swprintf_s(lb, L"%02d:%02d", sec / 60, sec % 60); int x = plot.left + k * (plot.right - plot.left) / 4 - (k == 4 ? 34 : (k == 0 ? 0 : 14)); TextAt(dc, x, plot.bottom + 4, lb, C_MUTED, g_fTiny); }
        }
    }
    // delta tiles
    int tileW = (L.right - L.left - 32 - 16) / 3;
    auto tile = [&](int i, const wchar_t* label, const std::wstring& val, COLORREF vc, const std::wstring& sub) {
        int x = L.left + 16 + i * (tileW + 8);
        RECT tr{ x, L.bottom - 144, x + tileW, L.bottom - 12 };
        FillRound(dc, tr, C_BG, C_BORDER, 10);
        TextAt(dc, tr.left + 12, tr.top + 8, label, C_MUTED, g_fTiny);
        TextAt(dc, tr.left + 12, tr.top + 26, val.c_str(), vc, g_fH1);
        TextBox(dc, RECT{ tr.left + 12, tr.top + 64, tr.right - 8, tr.top + 84 }, sub.c_str(), C_MUTED, g_fTiny, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    };
    { wchar_t v[48], sub[96];
      if (a.frameP99 > 0 && b.frameP99 > 0) { double dl = (b.frameP99 - a.frameP99) / a.frameP99 * 100.0; swprintf_s(v, L"%+.1f%%", dl); swprintf_s(sub, L"%.1f ms → %.1f ms", a.frameP99, b.frameP99); tile(0, L"帧时间 p99", v, dl <= 0 ? C_GREEN : C_RED, sub); }
      else tile(0, L"帧时间 p99", L"—", C_MUTED, L"");
      if (a.effAvg > 0 && b.effAvg > 0) { swprintf_s(v, L"%+.0f MHz", b.effAvg - a.effAvg); swprintf_s(sub, L"%.0f → %.0f MHz", a.effAvg, b.effAvg); tile(1, L"平均有效频率", v, C_TEXT, sub); }
      else tile(1, L"平均有效频率", L"—", C_MUTED, L"");
      if (a.tempAvg > 0 && b.tempAvg > 0) { double dt = b.tempAvg - a.tempAvg; swprintf_s(v, L"%+.1f °C", dt); swprintf_s(sub, L"%.1f → %.1f °C", a.tempAvg, b.tempAvg); tile(2, L"最高温度", v, dt > 0 ? C_RED : C_GREEN, sub); }
      else tile(2, L"最高温度", L"—", C_MUTED, L"");
    }
    // right column
    int rx = innerL + leftW + 12;
    RECT R1{ rx, innerT, innerR, innerT + innerH * 46 / 100 };
    FillRound(dc, R1, C_CARD, C_BORDER, 12);
    TextAt(dc, R1.left + 14, R1.top + 8, L"导出与分享", C_TEXT, g_fBody);
    TextAt(dc, R1.left + 14, R1.top + 30, L"当前对比结果", C_MUTED, g_fTiny);
    { RECT ch{ R1.right - 106, R1.top + 10, R1.right - 12, R1.top + 30 }; FillRound(dc, ch, C_BG, C_BORDER, 10); TextBox(dc, ch, L"Markdown", C_MUTED, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
    RECT sheet{ R1.left + 14, R1.top + 50, R1.left + (R1.right - R1.left) * 42 / 100, R1.bottom - 10 };
    if (sheet.bottom > sheet.top + 30) {
        FillRound(dc, sheet, C_BG, C_BORDER, 8);
        std::wstring dn = a.name + L".md";
        TextBox(dc, RECT{ sheet.left + 8, sheet.top + 4, sheet.right - 8, sheet.top + 22 }, dn.c_str(), C_TEXT, g_fTiny, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        for (int k = 0; k < 5; ++k) { int yy = sheet.top + 30 + k * 11; if (yy + 4 > sheet.bottom) break; int lw = (sheet.right - sheet.left - 24) * (k == 0 ? 42 : (k == 1 ? 88 : (k == 2 ? 70 : (k == 3 ? 80 : 50)))) / 100; COLORREF lc = k == 0 ? C_ACCENT : RGB(210, 214, 224); FillRound(dc, RECT{ sheet.left + 12, yy, sheet.left + 12 + lw, yy + 3 }, lc, lc, 1); }
    }
    int exL = sheet.right + 10, exR = R1.right - 12, ey = R1.top + 50;
    g_repMdBtn = RECT{ exL, ey, exR, ey + 42 };
    if (g_repMdBtn.bottom < R1.bottom - 6) {
        FillRound(dc, g_repMdBtn, C_BG, C_BORDER, 10);
        FillRound(dc, RECT{ exL + 8, ey + 9, exL + 38, ey + 33 }, RGB(236, 238, 252), RGB(236, 238, 252), 6);
        TextBox(dc, RECT{ exL + 8, ey + 9, exL + 38, ey + 33 }, L"MD", RGB(94, 106, 210), g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        TextAt(dc, exL + 46, ey + 5, L"Markdown 导出", C_TEXT, g_fSmall);
        TextAt(dc, exL + 46, ey + 23, L"写入 reports\\export_*.md", C_MUTED, g_fTiny);
    } else g_repMdBtn = RECT{ 0, 0, 0, 0 };
    ey += 48;
    g_repPdfBtn = RECT{ exL, ey, exR, ey + 42 };
    if (g_repPdfBtn.bottom < R1.bottom - 6) {
        FillRound(dc, g_repPdfBtn, C_BG, C_BORDER, 10);
        FillRound(dc, RECT{ exL + 8, ey + 9, exL + 38, ey + 33 }, RGB(253, 238, 239), RGB(253, 238, 239), 6);
        TextBox(dc, RECT{ exL + 8, ey + 9, exL + 38, ey + 33 }, L"PDF", RGB(185, 83, 93), g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        TextAt(dc, exL + 46, ey + 5, L"打印为 PDF", C_TEXT, g_fSmall);
        TextAt(dc, exL + 46, ey + 23, L"未实现（仅 Markdown / CSV）", C_MUTED, g_fTiny);
    } else g_repPdfBtn = RECT{ 0, 0, 0, 0 };
    RECT R2{ rx, R1.bottom + 10, innerR, innerB };
    if (R2.bottom > R2.top + 60) {
        FillRound(dc, R2, C_CARD, C_BORDER, 12);
        TextAt(dc, R2.left + 14, R2.top + 8, L"数据源", C_TEXT, g_fBody);
        TextAt(dc, R2.left + 14, R2.top + 30, L"当前实际来源", C_MUTED, g_fTiny);
        struct SR { const wchar_t* name; const wchar_t* desc; const wchar_t* st; COLORREF sc; };
        bool upOk = GetFileAttributesW(GetUProfExePath().c_str()) != INVALID_FILE_ATTRIBUTES;
        COLORREF weak = RGB(150, 155, 165);
        SR srs[6] = {
            { L"AMD uProf PMU", L"PMU 指标", upOk ? L"已接入" : L"未找到", upOk ? C_GREEN : C_RED },
            { L"PDH（Windows）", L"频率 · 功耗", L"已接入", C_GREEN },
            { L"SMN + inpoutx64", L"温度 · VID", L"已接入", C_GREEN },
            { L"DXGI ETW", L"帧时间", L"已接入", C_GREEN },
            { L"LibreHardwareMonitor", L"JSON 快照", L"未接入", weak },
            { L"PresentMon", L"CSV 导入", L"未接入", weak },
        };
        int sy = R2.top + 50;
        for (int i = 0; i < 6; ++i) {
            if (sy + 24 > R2.bottom - 22) break;
            RECT sr{ R2.left + 10, sy, R2.right - 10, sy + 24 };
            FillRound(dc, sr, C_BG, C_BORDER, 8);
            FillRound(dc, RECT{ sr.left + 8, sy + 10, sr.left + 16, sy + 17 }, srs[i].sc, srs[i].sc, 4);
            TextBox(dc, RECT{ sr.left + 24, sy + 4, sr.left + 148, sy + 22 }, srs[i].name, C_TEXT, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            TextBox(dc, RECT{ sr.left + 150, sy + 5, sr.right - 46, sy + 21 }, srs[i].desc, C_MUTED, g_fTiny, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            TextBox(dc, RECT{ sr.right - 46, sy + 5, sr.right - 4, sy + 21 }, srs[i].st, srs[i].sc, g_fTiny, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            sy += 27;
        }

    }
}
static void DrawReports(HDC dc, RECT body, double now) {
    g_detSer = nullptr;
    RECT lp{ body.left, body.top, body.left + 272, body.bottom };
    FillRound(dc, lp, C_CARD, C_BORDER, 12);
    TextAt(dc, lp.left + 16, lp.top + 14, L"历史报告", C_TEXT, g_fH1);
    wchar_t cnt[64]; swprintf_s(cnt, L"%d 份", (int)g_st.reports.size());
    TextAt(dc, lp.left + 16, lp.top + 42, cnt, C_MUTED, g_fTiny);
    g_repRects.clear(); g_repVis.clear(); g_repStarRects.clear();
    // filter chips + search box
    g_repAllBtn = RECT{ lp.left + 12, lp.top + 58, lp.left + 66, lp.top + 82 };
    g_repFavBtn = RECT{ lp.left + 72, lp.top + 58, lp.left + 126, lp.top + 82 };
    FillRound(dc, g_repAllBtn, g_repFilter == 0 ? C_SELBG : C_BG, g_repFilter == 0 ? C_ACCENT : C_BORDER, 8);
    TextBox(dc, g_repAllBtn, L"全部", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    FillRound(dc, g_repFavBtn, g_repFilter == 1 ? C_SELBG : C_BG, g_repFilter == 1 ? C_ACCENT : C_BORDER, 8);
    TextBox(dc, g_repFavBtn, L"收藏", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_repSearchBox = RECT{ lp.left + 132, lp.top + 58, lp.right - 12, lp.top + 82 };
    FillRound(dc, g_repSearchBox, C_BG, g_repSearchFocus ? C_ACCENT : C_BORDER, 8);
    TextBox(dc, g_repSearchBox, g_repSearch[0] ? g_repSearch : L"搜索…", g_repSearch[0] ? C_TEXT : C_MUTED, g_fTiny, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (g_favs.empty()) LoadFavs();
    g_repBulkBtn = RECT{ lp.right - 88, lp.top + 12, lp.right - 10, lp.top + 36 };
    FillRound(dc, g_repBulkBtn, g_bulkMode ? C_SELBG : C_BG, g_bulkMode ? C_ACCENT : C_BORDER, 8);
    TextBox(dc, g_repBulkBtn, g_bulkMode ? L"删除所选" : L"批量删除", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    for (int i = 0; i < (int)g_st.reports.size(); ++i) {
        if (g_repFilter == 1 && !IsFav(g_st.reports[i].file)) continue;
        if (g_repSearch[0] && g_st.reports[i].name.find(g_repSearch) == std::wstring::npos) continue;
        g_repVis.push_back(i);
    }
    if (g_repScroll > (int)g_repVis.size() - 1) g_repScroll = (int)g_repVis.size() - 1;
    if (g_repScroll < 0) g_repScroll = 0;
    int y = lp.top + 92;
    std::wstring lastGroup;
    if (g_repVis.empty()) {
        RECT tr{ lp.left + 16, lp.top + 110, lp.right - 16, lp.top + 150 };
        TextBox(dc, tr, g_st.reports.empty() ? L"还没有报告。" : L"没有符合条件的报告。", C_MUTED, g_fSmall, DT_LEFT | DT_WORDBREAK);
    }
    for (size_t k = (size_t)g_repScroll; k < g_repVis.size(); ++k) {
        int i = g_repVis[k];
        std::wstring grp = g_st.reports[i].name.substr(0, 10);
        if (grp != lastGroup) {
            if (y + 24 > lp.bottom - 8) break;
            TextAt(dc, lp.left + 16, y, grp.c_str(), C_MUTED, g_fTiny);
            y += 20; lastGroup = grp;
        }
        RECT rr{ lp.left + 8, y, lp.right - 20, y + 50 };
        if (rr.bottom > lp.bottom - 8) break;
        g_repRects.push_back(rr);
        g_repStarRects.push_back(RECT{ rr.right - 24, rr.top + 4, rr.right - 4, rr.top + 24 });
        bool bsel = (g_bulkMode && i < (int)g_bulkSel.size() && g_bulkSel[i]);
        bool sel = (i == g_st.selReport);
        FillRound(dc, rr, bsel ? C_SELBG : (sel ? C_SELBG : C_CARD), (bsel || sel) ? C_ACCENT : C_CARD, 8);
        std::wstring tm = g_st.reports[i].name.size() > 11 ? g_st.reports[i].name.substr(11) : g_st.reports[i].name;
        TextAt(dc, rr.left + 12, rr.top + 6, tm.c_str(), C_TEXT, g_fBody);
        wchar_t sub2[96]; swprintf_s(sub2, L"%d 样本 · %.1f s", g_st.reports[i].samples, g_st.reports[i].duration);
        TextAt(dc, rr.left + 12, rr.top + 28, sub2, C_MUTED, g_fTiny);
        TextBox(dc, g_repStarRects.back(), IsFav(g_st.reports[i].file) ? L"★" : L"☆", IsFav(g_st.reports[i].file) ? RGB(224,161,0) : C_MUTED, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (sel) { RECT tg{ rr.right - 84, rr.top + 8, rr.right - 28, rr.top + 26 }; FillRound(dc, tg, C_ACCENT, C_ACCENT, 6); TextBox(dc, tg, L"查看中", RGB(255,255,255), g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
        y += 54;
    }
    { int total = (int)g_repVis.size(); int area = lp.bottom - 8 - (lp.top + 92); int visible = area / 54; if (visible < 1) visible = 1;
      if (total > visible) { int trackTop = lp.top + 92, trackBot = lp.bottom - 8; int thh = (int)((double)visible / total * (trackBot - trackTop)); if (thh < 24) thh = 24; int maxSc = total - visible; int off = maxSc > 0 ? (int)((double)g_repScroll / maxSc * (trackBot - trackTop - thh)) : 0; RECT th{ lp.right - 12, trackTop + off, lp.right - 6, trackTop + off + thh }; FillRound(dc, th, RGB(208, 212, 224), RGB(208, 212, 224), 3); } }
    RECT rp{ lp.right + 12, body.top, body.right, body.bottom };
    FillRound(dc, rp, C_CARD, C_BORDER, 12);
    if (g_st.selReport < 0 || !g_st.detail.loaded) {
        RECT tr{ rp.left + 20, rp.top + 20, rp.right - 20, rp.top + 70 };
        TextBox(dc, tr, L"在左侧选择一份报告查看结果。", C_MUTED, g_fBody, DT_LEFT | DT_WORDBREAK);
        return;
    }
    if (g_repDetail >= 0) { DrawReportDetail(dc, rp, now); return; }
    if (g_repCompare) { DrawCompare(dc, rp, now); return; }
    const ReportDetail& d = g_st.detail;
    const ReportSummary& s = d.s;
    TextAt(dc, rp.left + 18, rp.top + 12, s.name.c_str(), C_TEXT, g_fH1);
    wchar_t meta[200]; swprintf_s(meta, L"样本 %d · 时长 %.1f s", s.samples, s.duration);
    TextAt(dc, rp.left + 18, rp.top + 40, meta, C_MUTED, g_fSmall);
    RECT tag{ rp.right - 76, rp.top + 14, rp.right - 16, rp.top + 36 };
    FillRound(dc, tag, RGB(232, 245, 233), RGB(200, 230, 201), 8);
    TextBox(dc, tag, L"已完成", RGB(46, 125, 50), g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_repReplay = RECT{ rp.right - 176, rp.top + 12, rp.right - 84, rp.top + 36 };
    FillRound(dc, g_repReplay, C_BG, C_BORDER, 8);
    TextBox(dc, g_repReplay, L"重播动效", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_repExportBtn = RECT{ rp.right - 352, rp.top + 12, rp.right - 280, rp.top + 36 };
    FillRound(dc, g_repExportBtn, C_BG, C_BORDER, 8);
    TextBox(dc, g_repExportBtn, L"导出", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_repDelBtn = RECT{ rp.right - 274, rp.top + 12, rp.right - 202, rp.top + 36 };
    FillRound(dc, g_repDelBtn, C_BG, C_BORDER, 8);
    TextBox(dc, g_repDelBtn, L"删除", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_repCmpBtn = RECT{ rp.right - 434, rp.top + 12, rp.right - 358, rp.top + 36 };
    FillRound(dc, g_repCmpBtn, g_repCompare ? C_SELBG : C_BG, g_repCompare ? C_ACCENT : C_BORDER, 8);
    TextBox(dc, g_repCmpBtn, L"对比", C_TEXT, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    double tAvg = 0, tP99 = 0, tMx = 0;
    VecStats(d.tempSeries, tAvg, tP99, tMx);
    wchar_t kv[4][40];
    if (!d.ipcSeries.empty()) swprintf_s(kv[0], L"%.3f", s.ipcAvg); else wcscpy_s(kv[0], L"—");
    if (s.hasFrame) swprintf_s(kv[1], L"%.2f ms", s.frameP99); else wcscpy_s(kv[1], L"—");
    if (!d.effSeries.empty()) swprintf_s(kv[2], L"%.0f MHz", s.effAvg); else wcscpy_s(kv[2], L"—");
    if (!d.tempSeries.empty()) swprintf_s(kv[3], L"%.1f °C", tMx); else wcscpy_s(kv[3], L"—");
    const wchar_t* kt[4] = { L"平均 IPC", L"帧时间 p99", L"平均有效频率", L"最高温度" };
    int kw = (rp.right - rp.left - 36 - 3 * 8) / 4;
    for (int i = 0; i < 4; ++i) {
        RECT k{ rp.left + 18 + i * (kw + 8), rp.top + 66, rp.left + 18 + i * (kw + 8) + kw, rp.top + 128 };
        FillRound(dc, k, C_BG, C_BORDER, 10);
        TextAt(dc, k.left + 12, k.top + 8, kt[i], C_MUTED, g_fTiny);
        TextAt(dc, k.left + 12, k.top + 26, kv[i], C_TEXT, g_fH1);
    }

    struct MC { const wchar_t* name; const std::vector<float>* ser; int dec; COLORREF col; const wchar_t* unit; };
    MC mc[9] = {
        { L"IPC", &d.ipcSeries, 3, C_ACCENT, L"" },
        { L"L3 缺失率", &d.l3Series, 2, C_ORANGE, L" %" },
        { L"帧时间", &d.frameSeries, 2, C_GREEN, L" ms" },
        { L"CPU 有效频率", &d.effSeries, 0, C_CYAN, L" MHz" },
        { L"功耗", &d.powerSeries, 1, C_PURPLE, L" W" },
        { L"温度", &d.tempSeries, 1, C_RED, L" °C" },
        { L"VID 电压", &d.vidSeries, 3, C_YELLOW, L" V" },
        { L"分核占用", nullptr, 1, C_CYAN, L" %" },
        { L"内存使用率", nullptr, 1, C_MUTED, L" %" },
    };
    std::vector<float> coreAvg;
    if (!d.coreSeries.empty()) {
        size_t nn = 0; for (auto& cs : d.coreSeries) if (cs.size() > nn) nn = cs.size();
        coreAvg.assign(nn, 0.0f);
        for (size_t i = 0; i < nn; ++i) { float sum = 0; int cnt = 0; for (auto& cs : d.coreSeries) if (i < cs.size()) { sum += cs[i]; ++cnt; } coreAvg[i] = cnt ? sum / cnt : 0.0f; }
        mc[7].ser = &coreAvg;
    }
    if (!d.memSeries.empty()) mc[8].ser = &d.memSeries;
    int mw = (rp.right - rp.left - 36 - 20) / 3;
    int mh = 108, gx = 10, gy = 10;
    int mtop = rp.top + 140;
    int mleft = rp.left + 18;
    for (int i = 0; i < 9; ++i) {
        int cx = i % 3, cy = i / 3;
        RECT r{ mleft + cx * (mw + gx), mtop + cy * (mh + gy), mleft + cx * (mw + gx) + mw, mtop + cy * (mh + gy) + mh };
        if (r.bottom > rp.bottom - 12) break;
        g_repCardRects[i] = r;
        FillRound(dc, r, C_BG, C_BORDER, 10);
        TextAt(dc, r.left + 12, r.top + 8, mc[i].name, C_MUTED, g_fTiny);
        const std::vector<float>* ser = mc[i].ser;
        double avg = 0, p99 = 0, mx = 0;
        if (ser && !ser->empty()) VecStats(*ser, avg, p99, mx);
        wchar_t vb[48], sb[128];
        if (ser && !ser->empty()) swprintf_s(vb, L"%.*f%s", mc[i].dec, (double)ser->back(), mc[i].unit);
        else wcscpy_s(vb, L"—");
        TextAt(dc, r.left + 12, r.top + 26, vb, C_TEXT, g_fH1);
        if (ser && !ser->empty()) swprintf_s(sb, L"avg %.*f   p99 %.*f   max %.*f", mc[i].dec, avg, mc[i].dec, p99, mc[i].dec, mx);
        else wcscpy_s(sb, L"无数据");
        TextAt(dc, r.left + 12, r.top + 56, sb, C_MUTED, g_fTiny);
        RECT sp{ r.left + 12, r.top + 74, r.right - 12, r.bottom - 8 };
        if (ser && ser->size() >= 2) {
            double sp0 = now - g_resT0 - 0.12 - (i % 3) * 0.07;
            double spP = sp0 <= 0 ? 0.0 : (sp0 >= 0.86 ? 1.0 : sp0 / 0.86);
            double se = spP <= 0 ? 0.0 : (spP >= 1.0 ? 1.0 : 1.0 - pow(2.0, -10.0 * spP));
            DrawRepSpark(dc, sp, *ser, mc[i].col, se);
        }
    }

    int ay = mtop + 3 * mh + 2 * gy + 10;
    RECT bot{ rp.left + 18, ay, rp.right - 18, rp.bottom - 12 };
    if (bot.bottom > bot.top + 60) {
        FillRound(dc, bot, C_BG, C_BORDER, 12);
        struct AC { int lvl; std::wstring title, body, ev; double ratio; };
        std::vector<AC> cards;
        if (s.hasFrame && s.frameAvg > 0) {
            wchar_t ev[128];
            swprintf_s(ev, L"1%% Low %.1f FPS · p99 %.1f ms", s.fps1Low, s.frameP99);
            double lowRatio = s.fpsAvg > 0 ? 1.0 - s.fps1Low / s.fpsAvg : 0.0;
            double ratio = lowRatio * 1.8; if (ratio > 0.95) ratio = 0.95; if (ratio < 0.2) ratio = 0.2;
            if (s.frameP99 > 1.5 * s.frameAvg || lowRatio > 0.35) cards.push_back({ 0, L"帧时间尾部偏长", L"关闭录制预览、浏览器硬件加速与后台叠加层后重新采集，优先观察 1% Low 是否回升。", ev, ratio });
            else cards.push_back({ 2, L"帧时间较稳", L"1% Low 与平均帧接近，保持当前设置即可。", ev, 0.3 });
        }
        if (d.coreSeries.size() >= 2) {
            int hi = 0, lo = 0; double hiV = -1, loV = 1e9;
            for (size_t ci = 0; ci < d.coreSeries.size(); ++ci) { double sum = 0; for (float f : d.coreSeries[ci]) sum += f; double m = d.coreSeries[ci].empty() ? 0.0 : sum / (double)d.coreSeries[ci].size(); if (m > hiV) { hiV = m; hi = (int)ci; } if (m < loV) { loV = m; lo = (int)ci; } }
            wchar_t ev[128]; swprintf_s(ev, L"C%d 均值 %.1f%% · C%d 均值 %.1f%%", hi, hiV, lo, loV);
            double gap = hiV - loV; double gr = gap / 100.0; if (gr > 0.95) gr = 0.95; if (gr < 0.2) gr = 0.2;
            if (gap >= 15.0) cards.push_back({ 1, L"核心负载分布不均", L"检查线程亲和性与后台进程，将重负载线程分散到空闲核心，避免单核先触顶。", ev, gr });
            else cards.push_back({ 2, L"核心负载较均衡", L"各核心平均占用接近，暂无调整必要。", ev, 0.3 });
        }
        if (s.hasTemp && s.hasVid) {
            wchar_t ev[128]; swprintf_s(ev, L"VID 均值 %.3f V · 温度均值 %.1f °C", s.vidAvg, s.tempAvg);
            if (s.tempAvg > 72.0 && s.vidAvg > 1.36) cards.push_back({ 0, L"温度与电压同时偏高", L"平均温度高于 72 °C 且平均电压高于 1.36 V：优先降低电压（BIOS 负偏移，自行验证稳定性）。", ev, 0.9 });
            else if (s.tempAvg > 72.0) cards.push_back({ 1, L"平均温度偏高", L"平均温度高于 72 °C 而电压低于 1.36 V：建议检查散热器安装、硅脂与风扇曲线。", ev, 0.62 });
            else cards.push_back({ 2, L"小幅降压空间", L"核心电压从 -30 mV 起步，每次只改一档并用压力测试确认稳定，再尝试 -50 mV。", ev, 0.46 });
        } else if (s.hasTemp) {
            wchar_t ev[100]; swprintf_s(ev, L"温度均值 %.1f °C", s.tempAvg);
            if (s.tempAvg > 72.0) cards.push_back({ 1, L"平均温度偏高", L"平均温度高于 72 °C：建议检查散热器安装、硅脂与风扇曲线。", ev, 0.62 });
        }
        if (!d.memSeries.empty()) {
            double peak = 0, sum = 0; for (float f : d.memSeries) { if (f > peak) peak = f; sum += f; }
            wchar_t ev[100]; swprintf_s(ev, L"内存峰值 %.1f%% · 均值 %.1f%%", peak, sum / (double)d.memSeries.size());
            double ratio = peak / 100.0; if (ratio > 0.95) ratio = 0.95; if (ratio < 0.2) ratio = 0.2;
            if (peak < 80.0) cards.push_back({ 2, L"内存余量充足", L"当前无需扩容；同时运行更多应用前复核峰值占用，再决定是否升级。", ev, ratio });
            else cards.push_back({ 1, L"内存占用偏高", L"关闭多余后台程序，或考虑增加内存容量。", ev, ratio });
        }
        if (s.effAvg > 0) {
            double mxEff = 0; for (float f : d.effSeries) if (f > mxEff) mxEff = f;
            if (mxEff <= 0) mxEff = s.effAvg;
            int sbv = AmdSpecBoostMHz(CpuNameString());
            wchar_t ev[128], body[240];
            swprintf_s(ev, L"平均有效频率 %.0f MHz · 最高 %.0f MHz", s.effAvg, mxEff);
            if (sbv > 0) swprintf_s(body, L"AMD 规格最高加速 %.0f MHz；可尝试 PBO +0.2 GHz（目标约 %.0f MHz）。", (double)sbv, (double)sbv + 200.0);
            else swprintf_s(body, L"可尝试 PBO +0.2 GHz（目标约 %.0f MHz）。", mxEff + 200.0);
            cards.push_back({ 2, L"PBO +0.2 GHz", body, ev, 0.4 });
        }
        if (s.l3Avg > 0) {
            wchar_t ev[100]; swprintf_s(ev, L"L3 缺失率 %.1f%%", s.l3Avg);
            if (s.l3Avg >= 25.0) { double r = s.l3Avg / 100.0; if (r > 0.9) r = 0.9; cards.push_back({ 2, L"降低 L3 缺失率", L"提升内存频率或收紧时序，可减少 L3 缺失带来的停顿。", ev, r }); }
        }
        std::stable_sort(cards.begin(), cards.end(), [](const AC& x, const AC& y) { return x.lvl < y.lvl; });
        if (cards.size() > 4) cards.resize(4);
        int nCard = (int)cards.size();
        int lx = bot.left + 18;
        TextAt(dc, lx, bot.top + 12, L"规则先行", C_TEXT, g_fH1);
        TextAt(dc, lx, bot.top + 36, L"建议随后", C_TEXT, g_fH1);
        RECT st1{ lx, bot.top + 64, lx + 252, bot.top + 102 };
        TextBox(dc, st1, L"报告根据当前采集的统计值计算结论，按影响程度分为警告、注意与建议三级。", C_MUTED, g_fTiny, DT_LEFT | DT_WORDBREAK);
        int ty = bot.top + 108;
        struct TL { const wchar_t* name; const wchar_t* desc; COLORREF col; };
        TL tl[3] = { { L"警告", L"越过参考线且影响明显，优先处理。", RGB(185, 83, 93) }, { L"注意", L"偏离正常区间，建议复核与复测。", RGB(168, 116, 42) }, { L"建议", L"保留优化余量，可小步验证。", RGB(94, 106, 210) } };
        for (int i = 0; i < 3; ++i) {
            if (ty + 20 > bot.bottom - 22) break;
            FillRound(dc, RECT{ lx, ty + 4, lx + 8, ty + 12 }, tl[i].col, tl[i].col, 4);
            TextAt(dc, lx + 16, ty, tl[i].name, C_TEXT, g_fTiny);
            TextAt(dc, lx + 50, ty, tl[i].desc, C_MUTED, g_fTiny);
            ty += 20;
        }
        wchar_t cb2[64]; swprintf_s(cb2, L"%d 条结论 · 附数据依据", nCard);
        TextAt(dc, lx, bot.bottom - 24, cb2, C_MUTED, g_fTiny);
        int gx0 = lx + 286;
        int availW = bot.right - 10 - gx0;
        int availH = bot.bottom - bot.top - 14;
        if (nCard > 0 && availW > 200 && availH > 60) {
            int cgap = 8, cols = 2, rows = (nCard + 1) / 2;
            int cw = (availW - cgap) / 2;
            int chh = (availH - (rows - 1) * cgap) / rows;
            for (int i = 0; i < nCard; ++i) {
                int cx = gx0 + (i % cols) * (cw + cgap), cy = bot.top + 6 + (i / cols) * (chh + cgap);
                RECT cr{ cx, cy, cx + cw, cy + chh };
                const AC& c = cards[i];
                COLORREF tone = c.lvl == 0 ? RGB(185, 83, 93) : (c.lvl == 1 ? RGB(168, 116, 42) : RGB(94, 106, 210));
                COLORREF bgc = c.lvl == 0 ? RGB(253, 238, 239) : (c.lvl == 1 ? RGB(253, 245, 228) : RGB(236, 238, 252));
                FillRound(dc, cr, C_CARD, C_BORDER, 10);
                RECT bd{ cr.left + 10, cr.top + 7, cr.left + 52, cr.top + 24 };
                FillRound(dc, bd, bgc, bgc, 8);
                TextBox(dc, bd, c.lvl == 0 ? L"警告" : (c.lvl == 1 ? L"注意" : L"建议"), tone, g_fTiny, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                TextAt(dc, cr.left + 58, cr.top + 7, c.title.c_str(), C_TEXT, g_fBody);
                RECT br{ cr.left + 10, cr.top + 25, cr.right - 10, cr.top + 52 };
                TextBox(dc, br, c.body.c_str(), C_MUTED, g_fTiny, DT_LEFT | DT_WORDBREAK);
                int bw = cr.right - cr.left - 24; int bxx = cr.left + 12; int byy = cr.top + 58;
                int fillw = (int)(bw * (c.ratio < 0.05 ? 0.05 : (c.ratio > 1.0 ? 1.0 : c.ratio)));
                FillRound(dc, RECT{ bxx, byy, bxx + bw, byy + 4 }, RGB(232, 234, 240), RGB(232, 234, 240), 2);
                FillRound(dc, RECT{ bxx, byy, bxx + fillw, byy + 4 }, tone, tone, 2);
                int eyy = byy + 9;
                if (eyy + 16 <= cr.bottom) {
                    TextAt(dc, bxx, eyy, L"数据依据", RGB(150, 155, 165), g_fTiny);
                    TextBox(dc, RECT{ bxx + 56, eyy, cr.right - 8, eyy + 16 }, c.ev.c_str(), C_MUTED, g_fTiny, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                }
            }
        }
    }
}


static void BuildSuggestions(std::vector<std::wstring>& out) {
    double now = NowSec();
    if (g_st.ipc.p.size() < 2) { out.push_back(L"开始采集后，这里会根据统计数据给出建议。"); return; }
    Stats ipc = CalcStats(g_st.ipc, now, 1e9);
    Stats l3 = CalcStats(g_st.l3Pct, now, 1e9);
    Stats fr = CalcStats(g_st.frame, now, 1e9);
    Stats ef = CalcStats(g_st.effFreq, now, 1e9);
    Stats pw = CalcStats(g_st.power, now, 1e9);
    double peakUtil = 0;
    for (auto& c : g_st.util) for (auto& pt : c.p) if (pt.v > peakUtil) peakUtil = pt.v;

    bool any = false;
    if (peakUtil >= 97.0) { out.push_back(L"• 有核心接近 100% 占用：CPU 是当前瓶颈，优先降低单核压力或提升频率/核心数。"); any = true; }
    if (l3.avg >= 35.0 && ipc.avg < 1.0) { out.push_back(L"• L3 缺失率偏高且 IPC 偏低：可能受缓存/内存限制，可尝试提高内存频率或减少工作集。"); any = true; }
    else if (l3.avg >= 35.0) { out.push_back(L"• L3 缺失率偏高：内存在为你兜底，注意内存带宽与延迟。"); any = true; }
    if (ipc.avg > 0 && ipc.avg < 0.8) { out.push_back(L"• IPC 偏低（<0.8）：指令级并行差或数据依赖重，检查分支与访存模式。"); any = true; }
    if (fr.n > 10 && fr.p99 > fr.avg * 2.0) { out.push_back(L"• 帧时间抖动明显（p99 超过均值 2 倍）：存在卡顿尖峰，检查加载与 GC/阻塞调用。"); any = true; }
    if (ef.avg > 0 && g_st.sys.BaseMHz() > 0 && ef.avg < g_st.sys.BaseMHz() * 0.9) {
        wchar_t buf[200];
        swprintf_s(buf, L"• 平均有效频率 %.0f MHz 低于实测主频 %.0f MHz：可能处于节能降频或受功耗/温度限制。", ef.avg, g_st.sys.BaseMHz());
        out.push_back(buf); any = true;
    }
    if (pw.avg > 0 && pw.avg < 20.0) { out.push_back(L"• 功耗低于 20W：当前负载很轻，数据对性能判断的参考价值有限。"); any = true; }
    if (g_st.temp.Empty()) { out.push_back(L"• 温度不可用：本机没有向用户态暴露温度传感器，无法评估热限制。"); any = true; }
    if (g_st.vid.Empty()) { out.push_back(L"• VID 电压不可用：SVI2 电压需要 AMD Power Profiler 驱动，本机未提供。"); any = true; }
    if (!any) out.push_back(L"• 各项指标处于正常范围。");
}



struct Advice { std::wstring text; COLORREF col; };

static void BuildAdvice(std::vector<Advice>& out) {
    double now = NowSec();
    if (g_st.ipc.p.size() < 2) { out.push_back({ L"开始采集后，这里会按性能瓶颈给出建议。", C_MUTED }); return; }
    Stats ipc = CalcStats(g_st.ipc, now, 1e9);
    Stats l3 = CalcStats(g_st.l3Pct, now, 1e9);
    Stats fr = CalcStats(g_st.frame, now, 1e9);
    Stats ef = CalcStats(g_st.effFreq, now, 1e9);
    Stats pw = CalcStats(g_st.power, now, 1e9);
    Stats vd = CalcStats(g_st.vid, now, 1e9);
    Stats tp = CalcStats(g_st.temp, now, 1e9);
    double peakUtil = 0;
    for (auto& c : g_st.util) for (auto& pt : c.p) if (pt.v > peakUtil) peakUtil = pt.v;
    double effVar = ef.n ? (ef.p99 - ef.avg) / (ef.avg > 1 ? ef.avg : 1) : 0;
    bool vidOk = vd.n > 0;
    bool tempOk = tp.n > 0;

    // 超主频：几个核心负载集中 + 有效频率稳定（且 VID < 1.36 时更有底气）
    if (peakUtil >= 80.0 && effVar < 0.05) {
        wchar_t b[300];
        if (vidOk && vd.avg < 1.36)
            swprintf_s(b, L"超主频：核心占用 %.0f%% 且有效频率稳定在 %.0f MHz（波动 %.1f%%），VID %.3f V < 1.36 V —— 电压余量充足，可尝试提高主频/倍频。", peakUtil, ef.avg, effVar * 100, vd.avg);
        else if (vidOk)
            swprintf_s(b, L"超主频：核心占用 %.0f%%、频率稳定，但 VID %.3f V 已到 1.36 V 附近，超频前先看「降电压」。", peakUtil, vd.avg);
        else
            swprintf_s(b, L"超主频：核心占用 %.0f%% 且有效频率稳定在 %.0f MHz（波动 %.1f%%）—— 有超主频空间；本机 VID 不可用，注意电压余量。", peakUtil, ef.avg, effVar * 100);
        out.push_back({ b, C_GREEN });
    }
    // 超内存：L3 缺失率偏高
    if (l3.n && l3.avg >= 25.0) {
        wchar_t b[260];
        swprintf_s(b, L"超内存：L3 缺失率平均 %.1f%% 偏高 —— 提升内存频率或收紧时序可减少缺失（IPC %.3f）。", l3.avg, ipc.avg);
        out.push_back({ b, C_ORANGE });
    }
    // 加内存：内存占用 > 90%
    if (!g_st.memPct.Empty()) {
        double mp = g_st.memPct.Last();
        if (mp >= 90.0) {
            wchar_t b[220];
            swprintf_s(b, L"加内存：内存占用 %.0f%% 已超过 90%% —— 建议加内存条或关闭占用大的程序。", mp);
            out.push_back({ b, C_RED });
        }
    }
    // 降电压：VID >= 1.36
    if (vidOk && vd.avg >= 1.36) {
        wchar_t b[260];
        swprintf_s(b, L"降电压：VID 平均 %.3f V ≥ 1.36 V —— 可尝试降压以降低温度与功耗。", vd.avg);
        out.push_back({ b, C_ORANGE });
    }
    // 其它
    if (fr.n > 10 && fr.p99 > fr.avg * 2.0) {
        wchar_t b[220];
        swprintf_s(b, L"帧时间抖动：p99 %.2f ms 超过均值 %.2f ms 的 2 倍 —— 检查卡顿尖峰。", fr.p99, fr.avg);
        out.push_back({ b, C_ORANGE });
    }
    if (pw.n && pw.mx >= 60.0) {
        wchar_t b[200];
        swprintf_s(b, L"功耗：峰值 %.1f W —— 接近功耗墙时频率会被限制。", pw.mx);
        out.push_back({ b, C_PURPLE });
    }
    if (!tempOk) out.push_back({ L"温度不可用：本机没有向用户态暴露温度传感器，无法评估热限制。", C_MUTED });
    if (!vidOk) out.push_back({ L"VID 不可用：本机没有 SVI2 电压传感器接口，无法判断电压余量。", C_MUTED });
    if (out.empty()) out.push_back({ L"各项指标处于正常范围。", C_MUTED });
}

static void DrawSparkReveal(HDC dc, RECT r, const Curve& c, COLORREF col, double reveal) {
    if (c.p.size() < 2 || reveal <= 0) return;
    double mn = c.p[0].v, mx = c.p[0].v;
    for (auto& pt : c.p) { if (pt.v < mn) mn = pt.v; if (pt.v > mx) mx = pt.v; }
    if (mx - mn < 1e-9) mx = mn + 1;
    int w = (int)((r.right - r.left) * reveal);
    if (w < 2) return;
    HRGN clip = CreateRectRgn(r.left, r.top, r.left + w, r.bottom);
    int saved = SaveDC(dc); SelectClipRgn(dc, clip);
    HPEN pen = CreatePen(PS_SOLID, 2, col);
    HGDIOBJ op = SelectObject(dc, pen);
    POINT prev{};
    for (size_t i = 0; i < c.p.size(); ++i) {
        int x = r.left + (int)((double)i / (c.p.size() - 1) * (r.right - r.left));
        int y = r.bottom - (int)((c.p[i].v - mn) / (mx - mn) * (r.bottom - r.top));
        if (i == 0) prev = POINT{ x, y };
        else { MoveToEx(dc, prev.x, prev.y, nullptr); LineTo(dc, x, y); prev = POINT{ x, y }; }
    }
    SelectObject(dc, op); DeleteObject(pen);
    RestoreDC(dc, saved); DeleteObject(clip);
}

static void DrawAnalysis(HDC dc, RECT body, double now) {
    double elapsed = now - g_resT0;

    struct RowDef { const wchar_t* name; const Curve* c; int dec; COLORREF col; };
    RowDef rows[] = {
        { L"IPC", &g_st.ipc, 3, C_ACCENT },
        { L"L3 缺失率", &g_st.l3Pct, 2, C_ORANGE },
        { L"有效频率", &g_st.effFreq, 0, C_CYAN },
        { L"功耗", &g_st.power, 1, C_PURPLE },
        { L"帧时间", &g_st.frame, 2, C_GREEN },
        { L"温度", &g_st.temp, 1, C_RED },
        { L"VID 电压", &g_st.vid, 3, C_YELLOW },
        { L"内存占用", &g_st.memPct, 0, C_ACCENT },
    };
    const int n = 8;
    int top = body.top;
    int rowH = 50, gap = 6;
    for (int i = 0; i < n; ++i) {
        double t = elapsed - 0.12 - i * 0.045;
        double p = t <= 0 ? 0.0 : (t >= 0.42 ? 1.0 : t / 0.42);
        if (p <= 0) continue;
        double ease = 1.0 - pow(1.0 - p, 5);
        int dy = (int)((1.0 - ease) * 8);
        RECT r{ body.left, top + i * (rowH + gap) + dy,
                body.right, top + i * (rowH + gap) + dy + rowH };
        FillRound(dc, r, C_CARD, C_BORDER, 12);

        RowDef& d = rows[i];
        Stats s = CalcStats(*d.c, now, 1e9);
        HBRUSH b = CreateSolidBrush(d.col);
        RECT dot{ r.left + 14, r.top + 20, r.left + 24, r.top + 30 };
        HGDIOBJ ob = SelectObject(dc, b); HGDIOBJ onp = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, dot.left, dot.top, dot.right, dot.bottom);
        SelectObject(dc, onp); SelectObject(dc, ob); DeleteObject(b);

        TextAt(dc, r.left + 34, r.top + 16, d.name, C_TEXT, g_fBody);
        wchar_t v[64];
        if (s.n) swprintf_s(v, L"%.*f", d.dec, d.c->Last());
        else wcscpy_s(v, L"—");
        TextAt(dc, r.left + 150, r.top + 13, v, C_TEXT, g_fH1);

        wchar_t sub[160];
        if (s.n) swprintf_s(sub, L"avg %.*f   p99 %.*f   max %.*f", d.dec, s.avg, d.dec, s.p99, d.dec, s.mx);
        else wcscpy_s(sub, L"暂无样本");
        TextAt(dc, r.left + 270, r.top + 20, sub, C_MUTED, g_fSmall);

        RECT sp{ r.right - 360, r.top + 8, r.right - 16, r.bottom - 8 };
        double st = elapsed - 0.12 - i * 0.070; double spP = st <= 0 ? 0.0 : (st >= 0.86 ? 1.0 : st / 0.86); double se = spP <= 0 ? 0.0 : (spP >= 1.0 ? 1.0 : 1.0 - pow(2.0, -10.0 * spP)); DrawSparkReveal(dc, sp, *d.c, d.col, se);
    }

    // advice panel, revealed after the rows land
    int ay = top + n * (rowH + gap) + 8;
    RECT bot{ body.left, ay, body.right, body.bottom };
    double at = elapsed - 0.12 - n * 0.045 - 0.05;
    double ap = at <= 0 ? 0.0 : (at >= 0.42 ? 1.0 : at / 0.42);
    if (ap > 0 && bot.bottom > bot.top + 40) {
        double ease = 1.0 - pow(1.0 - ap, 3);
        RECT rb{ bot.left, (int)(bot.top + (1.0 - ease) * 20), bot.right, bot.bottom };
        FillRound(dc, rb, C_CARD, C_BORDER, 14);
        TextAt(dc, rb.left + 18, rb.top + 12, L"结论与建议", C_TEXT, g_fBody);
        std::vector<Advice> adv;
        BuildAdvice(adv);
        int sy = rb.top + 44;
        for (auto& a : adv) {
            HBRUSH ab = CreateSolidBrush(a.col);
            RECT di{ rb.left + 20, sy + 6, rb.left + 28, sy + 14 };
            HGDIOBJ o1 = SelectObject(dc, ab); HGDIOBJ o2 = SelectObject(dc, GetStockObject(NULL_PEN));
            Ellipse(dc, di.left, di.top, di.right, di.bottom);
            SelectObject(dc, o2); SelectObject(dc, o1); DeleteObject(ab);
            RECT tr{ rb.left + 38, sy, rb.right - 18, sy + 24 };
            TextBox(dc, tr, a.text.c_str(), C_TEXT, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            sy += 28;
            if (sy > rb.bottom - 20) break;
        }
    }
}

// ---------------- status ----------------
static void DrawStatus(HDC dc, RECT body, double now) {
    (void)now;
    const int gap = 12;
    int cw = (body.right - body.left - 2 * gap) / 3;
    int ch = (body.bottom - body.top - gap) / 2;
    auto cell = [&](int col, int row) -> RECT {
        int x = body.left + col * (cw + gap);
        int y = body.top + row * (ch + gap);
        return RECT{ x, y, x + cw, y + ch };
    };
    struct Card { const wchar_t* title; wchar_t val[64]; wchar_t sub[128]; COLORREF col; };
    Card cards[6];
    swprintf_s(cards[0].val, g_st.effFreq.Empty() ? L"—" : L"%.0f MHz", g_st.effFreq.Last());
    swprintf_s(cards[0].sub, L"实测主频 %.0f MHz · 标称 %.0f MHz", g_st.sys.BaseMHz(), g_st.sys.NominalMHz());
    cards[0].title = L"CPU 有效频率"; cards[0].col = C_CYAN;

    swprintf_s(cards[1].val, L"%.1f W", g_st.power.Last());
    cards[1].title = L"功耗 (RAPL)"; cards[1].col = C_PURPLE;
    swprintf_s(cards[1].sub, L"avg %.1f W", CalcStats(g_st.power, NowSec(), 1e9).avg);

    bool hasTemp = !g_st.temp.Empty();
    swprintf_s(cards[2].val, hasTemp ? L"%.1f °C" : L"不可用");
    wcscpy_s(cards[2].sub, hasTemp ? L"Thermal Zone" : L"本机无温度传感器接口");
    cards[2].title = L"温度"; cards[2].col = C_RED;

    bool hasVid = !g_st.vid.Empty();
    swprintf_s(cards[3].val, hasVid ? L"%.3f V" : L"不可用");
    wcscpy_s(cards[3].sub, hasVid ? L"SVI2" : L"需要 SVI2 传感器驱动");
    cards[3].title = L"VID 电压"; cards[3].col = C_YELLOW;

    Stats fr = CalcStats(g_st.frame, NowSec(), 1e9);
    if (fr.n) swprintf_s(cards[4].val, L"%.2f ms", fr.avg); else wcscpy_s(cards[4].val, L"—");
    swprintf_s(cards[4].sub, L"p99 %.2f · 最大 %.2f ms", fr.p99, fr.mx);
    cards[4].title = L"帧时间"; cards[4].col = C_GREEN;

    Stats ipc = CalcStats(g_st.ipc, NowSec(), 1e9);
    swprintf_s(cards[5].val, ipc.n ? L"%.3f" : L"—", ipc.avg);
    swprintf_s(cards[5].sub, L"L3 缺失率 %.1f%%", CalcStats(g_st.l3Pct, NowSec(), 1e9).avg);
    cards[5].title = L"IPC"; cards[5].col = C_ACCENT;

    for (int i = 0; i < 6; ++i) {
        RECT r = cell(i % 3, i / 3);
        DrawCardFrame(dc, r, cards[i].title, cards[i].val, nullptr, cards[i].col);
        RECT sr{ r.left + 14, r.top + 66, r.right - 14, r.bottom - 8 };
        TextBox(dc, sr, cards[i].sub, C_MUTED, g_fSmall, DT_LEFT | DT_WORDBREAK);
    }

    // info strip
    wchar_t info[400];
    swprintf_s(info, L"目标进程: %s     采样: %d     运行: %.0f s     轮询: %d ms",
               g_st.targetLabel.empty() ? L"全系统" : g_st.targetLabel.c_str(),
               (int)g_st.ipc.p.size(), g_st.ipc.Empty() ? 0.0 : (NowSec() - g_st.ipc.p.front().t), g_st.intervalMs);
    TextAt(dc, body.left + 6, body.bottom - 22, info, C_MUTED, g_fSmall);
}

static void DrawTopControls(HDC dc, const RECT& rc) {
    bool upOk = GetFileAttributesW(GetUProfExePath().c_str()) != INVALID_FILE_ATTRIBUTES;
    g_tourBtn = RECT{ rc.right - 850, 14, rc.right - 778, 46 };
    FillRound(dc, g_tourBtn, C_CARD, C_BORDER, 12);
    TextBox(dc, g_tourBtn, L"引导", C_TEXT, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    g_uprofChip = RECT{ rc.right - 768, 14, rc.right - 636, 46 };
    FillRound(dc, g_uprofChip, upOk ? RGB(232, 244, 236) : RGB(238, 240, 251), upOk ? C_GREEN : C_RED, 12);
    TextBox(dc, g_uprofChip, upOk ? L"uProf ✓" : L"uProf ✗", upOk ? C_GREEN : C_RED, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    g_selIntRect = RECT{ rc.right - 270, 14, rc.right - 140, 46 };
    FillRound(dc, g_selIntRect, C_CARD, C_BORDER, 12);
    wchar_t b[64];
    swprintf_s(b, L"间隔 %d ms  ▾", kEff[g_selInterval]);
    TextBox(dc, g_selIntRect, b, C_TEXT, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    g_selProcRect = RECT{ rc.right - 620, 14, rc.right - 278, 46 };
    FillRound(dc, g_selProcRect, C_CARD, C_BORDER, 12);
    std::wstring label = L"目标: 全系统";
    if (g_selProc >= 0 && g_selProc < (int)g_procs.size()) label = L"目标: " + g_procs[g_selProc].name;
    label += L"  ▾";
    RECT tr = g_selProcRect; tr.left += 14; tr.right -= 10;
    TextBox(dc, tr, label.c_str(), C_TEXT, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    g_dropRects.clear();
    if (g_dropdown == 1) {
        int x0 = g_selIntRect.left;
        int y = g_selIntRect.bottom + 4;
        RECT panel{ x0, y, x0 + 200, y + 5 * 30 + 8 };
        FillRound(dc, panel, C_CARD, C_ACCENT, 12);
        for (int i = 0; i < 5; ++i) {
            RECT it{ x0 + 4, y + 4 + i * 30, panel.right - 4, y + 4 + i * 30 + 28 };
            g_dropRects.push_back(it);
            if (i == g_selInterval) FillRound(dc, it, RGB(238, 240, 251), RGB(238, 240, 251), 8);
            swprintf_s(b, L"%d ms", kEff[i]);
            TextBox(dc, it, b, C_TEXT, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    } else if (g_dropdown == 2) {
        int x0 = g_selProcRect.left, w = 330;
        int n = (int)g_procs.size() + 1;
        int shown = n < 10 ? n : 10;
        int y = g_selProcRect.bottom + 4;
        RECT panel{ x0, y, x0 + w, y + shown * 30 + 8 };
        FillRound(dc, panel, C_CARD, C_ACCENT, 12);
        for (int i = 0; i < shown; ++i) {
            RECT it{ x0 + 4, y + 4 + i * 30, panel.right - 4, y + 4 + i * 30 + 28 };
            g_dropRects.push_back(it);
            bool sel = (i == 0) ? (g_selProc < 0) : (g_selProc == i - 1);
            if (sel) FillRound(dc, it, RGB(238, 240, 251), RGB(238, 240, 251), 8);
            std::wstring t = (i == 0) ? std::wstring(L"全系统 (system-wide)")
                : (g_procs[i - 1].name + L"  (pid " + std::to_wstring(g_procs[i - 1].pid) + L")");
            RECT tx = it; tx.left += 10;
            TextBox(dc, tx, t.c_str(), C_TEXT, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    }
}

static void AlphaFill(HDC dc, const RECT& r, COLORREF col, BYTE alpha) {
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return;
    HDC m = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, w, h);
    HGDIOBJ o = SelectObject(m, bmp);
    HBRUSH br = CreateSolidBrush(col);
    RECT z{ 0, 0, w, h };
    FillRect(m, &z, br);
    DeleteObject(br);
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, alpha, 0 };
    AlphaBlend(dc, r.left, r.top, w, h, m, 0, 0, w, h, bf);
    SelectObject(m, o);
    DeleteObject(bmp);
    DeleteDC(m);
}

static double g_obT0 = 0.0;

void StartCollection(); void StopCollection(); void EnsureMonitor();

static int g_tourStep = 0;
static RECT g_tourNext{}, g_tourPrev{}, g_tourSkip{};

static const wchar_t* kTourTitles[6] = {
    L"先选择想观察的应用",
    L"决定采样的节奏",
    L"打开页面就已经在采集",
    L"三个页面，各管一件事",
    L"选择处理器与核心",
    L"报告就是这条记录的结果",
};
static const wchar_t* kTourDescs[6] = {
    L"PerfMonitor 会跟随这个进程重新采样；下拉里可以随时换一个目标。",
    L"默认每 544 毫秒采样一次，30 秒窗口连续滚动，不会几秒才跳一下。",
    L"绿色状态表示正在自动采集；需要停一下时按 Stop，之后用 Start 继续。",
    L"监控看实时曲线，处理器选择要观察的 CPU 和核心，报告把历史数据整理成结果与建议。",
    L"左侧挑选处理器，右侧勾选真正想监控的核心；监控页的曲线与统计会同步更新。",
    L"点开任意一条历史报告，右侧是逐项指标、迷你曲线和结论与建议；点任意一项能展开详情，分核占用里还能逐个核心查看。",
};

static bool TourTargetRect(const RECT& rc, int step, RECT& out) {
    RECT body{ SIDEBAR_W + 16, TOPBAR_H + 6, rc.right - 16, rc.bottom - 16 };
    switch (step) {
    case 0: out = g_selProcRect; return true;
    case 1: out = g_selIntRect; return true;
    case 2: out = RECT{ rc.right - 136, 12, rc.right - 24, 52 }; return true;
    case 3: out = RECT{ 6, 86, SIDEBAR_W - 6, 92 + 3 * 50 }; return true;
    case 4: out = RECT{ body.left, body.top, body.left + 560, body.top + 380 }; return true;
    case 5: out = RECT{ body.left, body.top, body.left + 330, body.top + 380 }; return true;
    }
    return false;
}

static void DrawOnboarding(HDC dc, const RECT& rc) {
    if (g_tourStep < 0) g_tourStep = 0;
    if (g_tourStep > 5) g_tourStep = 5;
    RECT tgt{}; TourTargetRect(rc, g_tourStep, tgt);
    double op = (NowSec() - g_obT0) / 0.22; if (op > 1) op = 1; if (op < 0) op = 0;

    RECT hole = tgt; InflateRect(&hole, 6, 6);
    int sv = SaveDC(dc);
    ExcludeClipRect(dc, hole.left, hole.top, hole.right, hole.bottom);
    AlphaFill(dc, rc, RGB(17, 19, 24), (BYTE)(120 * op));
    RestoreDC(dc, sv);

    HPEN pen = CreatePen(PS_SOLID, 2, C_ACCENT);
    HGDIOBJ op2 = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, hole.left, hole.top, hole.right, hole.bottom, 12, 12);
    SelectObject(dc, ob); SelectObject(dc, op2); DeleteObject(pen);

    int cw = 380, ch = 206;
    int cx = tgt.left, cy = tgt.bottom + 12;
    if (cx + cw > rc.right - 12) cx = rc.right - 12 - cw;
    if (cx < 12) cx = 12;
    if (cy + ch > rc.bottom - 12) cy = tgt.top - 12 - ch;
    if (cy < 12) cy = 12;
    RECT card{ cx, cy, cx + cw, cy + ch };
    FillRound(dc, card, C_CARD, C_BORDER, 14);

    wchar_t cnt[32]; swprintf_s(cnt, L"%d / 6", g_tourStep + 1);
    TextAt(dc, card.left + 18, card.top + 12, cnt, C_ACCENT, g_fTiny);
    g_tourSkip = RECT{ card.right - 80, card.top + 4, card.right - 12, card.top + 32 };
    TextBox(dc, g_tourSkip, L"跳过", C_MUTED, g_fSmall, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    TextAt(dc, card.left + 18, card.top + 36, kTourTitles[g_tourStep], C_TEXT, g_fH1);
    RECT dr{ card.left + 18, card.top + 74, card.right - 18, card.top + 132 };
    TextBox(dc, dr, kTourDescs[g_tourStep], C_MUTED, g_fSmall, DT_LEFT | DT_WORDBREAK);

    for (int i = 0; i < 6; ++i) {
        RECT dt{ card.left + 18 + i * 22, card.bottom - 34, card.left + 18 + i * 22 + 16, card.bottom - 30 };
        HBRUSH b = CreateSolidBrush(i == g_tourStep ? C_ACCENT : RGB(222, 224, 232));
        FillRect(dc, &dt, b); DeleteObject(b);
    }

    g_tourPrev = RECT{ card.right - 262, card.bottom - 48, card.right - 180, card.bottom - 14 };
    g_tourNext = RECT{ card.right - 172, card.bottom - 48, card.right - 16, card.bottom - 14 };
    if (g_tourStep > 0) {
        FillRound(dc, g_tourPrev, C_BG, C_BORDER, 10);
        TextBox(dc, g_tourPrev, L"上一步", C_TEXT, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    FillRound(dc, g_tourNext, C_ACCENT, C_ACCENT, 10);
    TextBox(dc, g_tourNext, g_tourStep >= 5 ? L"开始使用" : L"下一步", RGB(255, 255, 255), g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void EnterTourStep(HWND hwnd) {
    if (g_tourStep == 4) g_st.page = 1;
    else if (g_tourStep == 5) { g_st.page = 2; LoadReports(); if (g_st.selReport < 0 && !g_st.reports.empty()) { g_st.selReport = 0; LoadReportDetail(0); } }
    else g_st.page = 0;
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void EndTour(HWND hwnd) {
    g_showOnboarding = false;
    wchar_t appdata[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"LOCALAPPDATA", appdata, MAX_PATH);
    std::wstring dir = std::wstring(appdata) + L"\\PerfMonitor";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring flag = dir + L"\\onboarded.flag";
    FILE* f = nullptr; if (_wfopen_s(&f, flag.c_str(), L"w") == 0 && f) fclose(f);
    KillTimer(hwnd, 5);
    g_st.page = 0;
    g_resT0 = NowSec();
    EnsureMonitor();
    g_st.statusDetail = L"监控持续运行中；点 Start 开始记录一份报告。";
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void DrawProcessor(HDC dc, RECT body, double now) {
    (void)now;
    static wchar_t cpuName[128] = L"";
    if (!cpuName[0]) {
        HKEY k;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &k) == ERROR_SUCCESS) {
            DWORD sz = sizeof(cpuName), type = 0;
            RegQueryValueExW(k, L"ProcessorNameString", nullptr, &type, (LPBYTE)cpuName, &sz);
            RegCloseKey(k);
        }
    }
    RECT card{ body.left, body.top, body.left + 560, body.bottom };
    FillRound(dc, card, C_CARD, C_BORDER, 14);
    TextAt(dc, card.left + 20, card.top + 16, L"处理器", C_TEXT, g_fH1);
    TextAt(dc, card.left + 20, card.top + 56, cpuName[0] ? cpuName : L"(未知处理器)", C_TEXT, g_fBody);
    wchar_t info[220];
    swprintf_s(info, L"逻辑核心 %d · 实测主频 %.0f MHz · 标称 %.0f MHz", g_st.coresKnown, g_st.sys.BaseMHz(), g_st.sys.NominalMHz());
    { int ff = 0, mm = 0; if (CpuidFamModel(ff, mm)) { wchar_t ai[240]; int sb = AmdSpecBoostMHz(cpuName[0] ? cpuName : L""); if (sb > 0) swprintf_s(ai, L"%s · 架构 %s · 最高加速 %.0f MHz（AMD 规格）", info, AmdArchName(ff, mm), (double)sb); else swprintf_s(ai, L"%s · 架构 %s", info, AmdArchName(ff, mm)); wcscpy_s(info, ai); } }
    TextAt(dc, card.left + 20, card.top + 82, info, C_MUTED, g_fSmall);

    TextAt(dc, card.left + 20, card.top + 122, L"核心显示选择（点击切换）", C_MUTED, g_fSmall);
    int x = card.left + 20, y = card.top + 152;
    int nC = g_st.coresKnown; if (nC > kMaxCores) nC = kMaxCores; if (nC < 1) nC = 1;
    int cols = (nC > 16) ? 8 : 4;
    int gridW = card.right - 24 - x;
    int cellW = gridW / cols;
    int cellH = 42; int gapY = 50;
    for (int i = 0; i < nC; ++i) {
        int col = i % cols, row = i / cols;
        RECT r{ x + col * cellW, y + row * gapY, x + col * cellW + cellW - 8, y + row * gapY + cellH };
        g_coreRects[i] = r;
        bool on = g_coreOn[i];
        FillRound(dc, r, on ? RGB(238, 240, 251) : C_BG, on ? C_ACCENT : C_BORDER, 10);
        wchar_t lbl[32];
        if (cols > 4) swprintf_s(lbl, L"C%d", i); else swprintf_s(lbl, L"C%d  %s", i, on ? L"ON" : L"OFF");
        TextBox(dc, r, lbl, on ? C_TEXT : C_MUTED, (cols > 4) ? g_fTiny : g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    { int rows = (nC + cols - 1) / cols; TextAt(dc, card.left + 20, y + rows * gapY + 10, L"关闭某些核心可只看关心的曲线；不影响实际采集。", C_MUTED, g_fTiny); }

    RECT rc2{ card.right + 12, body.top, body.right, body.bottom };
    FillRound(dc, rc2, C_CARD, C_BORDER, 14);
    TextAt(dc, rc2.left + 20, rc2.top + 16, L"平台信息", C_TEXT, g_fH1);
    const wchar_t* notes[6] = {
        L"· PMU 采集：AMD uProf (AMDuProfPcm.exe)",
        L"· 帧时间：DXGI ETW (Microsoft-Windows-DXGI)",
        L"· 频率：TSC 实测主频 × PDH % Processor Performance",
        L"· 功耗：PDH Energy Meter (RAPL Package)",
        L"· 温度 / VID：直接读 AMD SMN 寄存器（内置 inpoutx64 内核驱动）",
        L"· 单实例运行；开始采集需点 Start",
    };
    int ny = rc2.top + 60;
    for (int i = 0; i < 6; ++i) {
        RECT tr{ rc2.left + 20, ny, rc2.right - 20, ny + 26 };
        TextBox(dc, tr, notes[i], C_MUTED, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        ny += 32;
    }

    bool uprofOk = GetFileAttributesW(GetUProfExePath().c_str()) != INVALID_FILE_ATTRIBUTES;
    TextAt(dc, rc2.left + 20, ny + 6, uprofOk ? L"uProf 引擎: 已检测到 ✓" : L"uProf 引擎: 未找到 ✗（需安装 AMD uProf）",
           uprofOk ? C_GREEN : C_RED, g_fSmall);
    std::wstring pathLine = GetUProfExePath();
    RECT pr{ rc2.left + 20, ny + 28, rc2.right - 20, ny + 48 };
    TextBox(dc, pr, pathLine.c_str(), C_MUTED, g_fTiny, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    { static std::vector<std::wstring> cfgs; static unsigned long long lastScan = 0; unsigned long long nowMs = GetTickCount64(); if (nowMs - lastScan > 3000) { cfgs.clear(); EnumUProfConfigs(cfgs); lastScan = nowMs; }
      if (!cfgs.empty()) { TextAt(dc, rc2.left + 20, ny + 56, L"uProf 配置（当前 CPU 家族，点选覆盖自动选择）", C_MUTED, g_fSmall); int cy = ny + 82; int shown = 0;
        for (size_t i = 0; i < cfgs.size() && shown < 6; ++i) { size_t sl = cfgs[i].find_last_of(L"\\/"); std::wstring nm = sl == std::wstring::npos ? cfgs[i] : cfgs[i].substr(sl + 1); RECT r{ rc2.left + 20, cy, rc2.left + 300, cy + 28 }; if (r.bottom > rc2.bottom - 70) break; g_confRects.push_back(r); g_confPaths.push_back(cfgs[i]); FillRound(dc, r, C_BG, C_BORDER, 8); TextBox(dc, r, nm.c_str(), C_TEXT, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE); cy += 34; ++shown; } } }
    g_uprofBtn = RECT{ rc2.left + 20, rc2.bottom - 62, rc2.left + 220, rc2.bottom - 20 };
    FillRound(dc, g_uprofBtn, RGB(238, 240, 251), C_ACCENT, 12);
    TextBox(dc, g_uprofBtn, L"选择 AMDuProfPcm.exe…", C_TEXT, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void SaveCardPrefs() {
    wchar_t ad[MAX_PATH] = { 0 }; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH);
    std::wstring dir = std::wstring(ad) + L"\\PerfMonitor"; CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring p = dir + L"\\cards.txt";
    FILE* f = nullptr; if (_wfopen_s(&f, p.c_str(), L"w, ccs=UTF-8") == 0 && f) {
        for (int i = 0; i < 10; ++i) fwprintf(f, i == 9 ? L"%d" : L"%d,", g_cardOn[i] ? 1 : 0);
        fclose(f);
    }
}
static void LoadCardPrefs() {
    wchar_t ad[MAX_PATH] = { 0 }; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH);
    std::wstring p = std::wstring(ad) + L"\\PerfMonitor\\cards.txt";
    FILE* f = nullptr; if (_wfopen_s(&f, p.c_str(), L"r, ccs=UTF-8") != 0 || !f) return;
    wchar_t buf[256] = { 0 };
    if (fgetws(buf, 256, f)) { int idx = 0; wchar_t* ctx = nullptr; wchar_t* tok = wcstok(buf, L",\r\n", &ctx); while (tok && idx < 10) { g_cardOn[idx++] = (_wtoi(tok) != 0); tok = wcstok(nullptr, L",\r\n", &ctx); } }
    fclose(f);
}

static void SaveCorePrefs() {
    wchar_t ad[MAX_PATH] = { 0 }; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH);
    std::wstring dir = std::wstring(ad) + L"\\PerfMonitor"; CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring p = dir + L"\\cores.txt";
    FILE* f = nullptr; if (_wfopen_s(&f, p.c_str(), L"w, ccs=UTF-8") == 0 && f) {
        for (int i = 0; i < kMaxCores; ++i) fwprintf(f, i == kMaxCores - 1 ? L"%d" : L"%d,", g_coreOn[i] ? 1 : 0);
        fclose(f);
    }
}
static void LoadCorePrefs() {
    wchar_t ad[MAX_PATH] = { 0 }; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH);
    std::wstring p = std::wstring(ad) + L"\\PerfMonitor\\cores.txt";
    FILE* f = nullptr; if (_wfopen_s(&f, p.c_str(), L"r, ccs=UTF-8") != 0 || !f) return;
    wchar_t buf[256] = { 0 };
    if (fgetws(buf, 256, f)) {
        int idx = 0; wchar_t* ctx = nullptr; wchar_t* tok = wcstok(buf, L",\r\n", &ctx);
        while (tok && idx < kMaxCores) { g_coreOn[idx++] = (_wtoi(tok) != 0); tok = wcstok(nullptr, L",\r\n", &ctx); }
    }
    fclose(f);
}
static void HandleClick(HWND hwnd, int x, int y) {
    { POINT cp{ x, y };
      if (!PtInRect(&g_repSearchBox, cp) && g_repSearchFocus) { g_repSearchFocus = false; InvalidateRect(hwnd, nullptr, FALSE); }
      if (g_cardPanel) {
          for (int i = 0; i < 10; ++i) if (PtInRect(&g_cardRows[i], cp)) { g_cardOn[i] = !g_cardOn[i]; SaveCardPrefs(); InvalidateRect(hwnd, nullptr, FALSE); return; }
          g_cardPanel = false; InvalidateRect(hwnd, nullptr, FALSE); return;
      }
      if (g_st.page == 0 && PtInRect(&g_cardBtn, cp)) { g_cardPanel = true; InvalidateRect(hwnd, nullptr, FALSE); return; }
    }
    POINT pt{ x, y };
    if (g_showOnboarding) {
        if (PtInRect(&g_tourSkip, pt)) { EndTour(hwnd); return; }
        if (g_tourStep > 0 && PtInRect(&g_tourPrev, pt)) { --g_tourStep; EnterTourStep(hwnd); return; }
        if (PtInRect(&g_tourNext, pt)) {
            if (g_tourStep >= 5) EndTour(hwnd);
            else { ++g_tourStep; EnterTourStep(hwnd); }
            return;
        }
        return;
    }    if (g_dropdown) {
        for (size_t i = 0; i < g_dropRects.size(); ++i) {
            if (PtInRect(&g_dropRects[i], pt)) {
                if (g_dropdown == 1) g_selInterval = (int)i;
                else g_selProc = (i == 0) ? -1 : (int)i - 1;
                g_dropdown = 0;
                { if (g_st.running) { g_st.collector.Stop(); g_st.frames.Stop(); KillTimer(hwnd, 1); g_st.running = false; } g_recording = false; SetWindowTextW(g_btn, L"Start"); EnsureMonitor(); g_st.statusDetail = L"已应用新的选择，正在按新设置采集…"; }
                InvalidateRect(hwnd, nullptr, FALSE);
                return;
            }
        }
        g_dropdown = 0;
        InvalidateRect(hwnd, nullptr, FALSE);
    }
    if (PtInRect(&g_tourBtn, pt)) { g_tourStep = 0; g_obT0 = NowSec(); g_showOnboarding = true; g_st.page = 0; SetTimer(hwnd, 5, 30, nullptr); InvalidateRect(hwnd, nullptr, FALSE); return; }
    if (PtInRect(&g_uprofChip, pt)) { g_dropdown = 0; g_st.page = 1; InvalidateRect(hwnd, nullptr, FALSE); return; }
    if (PtInRect(&g_selIntRect, pt)) { g_dropdown = (g_dropdown == 1) ? 0 : 1; InvalidateRect(hwnd, nullptr, FALSE); return; }
    if (PtInRect(&g_selProcRect, pt)) {
        if (g_dropdown != 2) RefreshProcessList();
        g_dropdown = (g_dropdown == 2) ? 0 : 2;
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    for (int i = 0; i < 3; ++i) {
        if (PtInRect(&g_navRects[i], pt)) {
            if (g_st.page != i) {
                g_repDetail = -1; g_repCoreSel = -1; g_st.page = i;
                if (i == 2) { LoadReports(); if (g_st.selReport < 0 && !g_st.reports.empty()) { g_st.selReport = 0; LoadReportDetail(0); } g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
    }
    if (g_st.page == 2) {
        if (PtInRect(&g_repReplay, pt)) { g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (PtInRect(&g_repBulkBtn, pt)) {
            if (!g_bulkMode) { g_bulkMode = true; g_bulkSel.assign(g_st.reports.size(), 0); }
            else { int cnt = 0; for (auto c : g_bulkSel) cnt += c;
                if (cnt > 0 && MessageBoxW(hwnd, (L"确定删除所选的 " + std::to_wstring(cnt) + L" 份报告吗？此操作不可恢复。").c_str(), L"批量删除", MB_YESNO | MB_ICONWARNING) == IDYES) {
                    for (size_t i = 0; i < g_bulkSel.size() && i < g_st.reports.size(); ++i) if (g_bulkSel[i]) { std::wstring fp = g_st.reports[i].file; if (GetFileAttributesW(fp.c_str()) == INVALID_FILE_ATTRIBUTES) fp = ReportDir() + L"\\" + g_st.reports[i].file; DeleteFileW(fp.c_str()); }
                    g_bulkMode = false; LoadReports(); g_st.selReport = g_st.reports.empty() ? -1 : 0; g_repDetail = -1; g_repCoreSel = -1; g_repCompare = 0; if (!g_st.reports.empty()) LoadReportDetail(0); }
                else g_bulkMode = false; }
            InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (PtInRect(&g_repCmpBtn, pt)) {
            if (!g_repCompare) { g_cmpA = g_st.detail; g_repCompare = 1; g_repCmpB = -1; g_repDetail = -1; }
            else { g_repCompare = 0; g_repCmpB = -1; if (g_cmpA.loaded) g_st.detail = g_cmpA; g_cmpA = ReportDetail{}; }
            g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (g_repCompare && PtInRect(&g_repSwapBtn, pt)) { std::swap(g_cmpA, g_st.detail); std::swap(g_st.selReport, g_repCmpB); InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (g_repCompare && PtInRect(&g_repMdBtn, pt)) {
            const ReportSummary& a = g_cmpA.loaded ? g_cmpA.s : g_st.detail.s;
            const ReportSummary& b = g_st.detail.s;
            std::wstring base = a.name; for (auto& ch : base) if (ch == L' ' || ch == L':') ch = L'-';
            std::wstring outp = ReportDir() + L"\\export_" + base + L".md";
            FILE* mf = nullptr; if (_wfopen_s(&mf, outp.c_str(), L"w, ccs=UTF-8") == 0 && mf) {
                fwprintf(mf, L"# PerfMonitor A/B 对比\n\n- A：%s\n- B：%s\n\n", a.name.c_str(), b.name.c_str());
                fwprintf(mf, L"| 指标 | A | B | Δ (B−A) |\n|---|---|---|---|\n");
                fwprintf(mf, L"| 平均 IPC | %.3f | %.3f | %+.3f |\n", a.ipcAvg, b.ipcAvg, b.ipcAvg - a.ipcAvg);
                fwprintf(mf, L"| L3 缺失率 (%%) | %.2f | %.2f | %+.2f |\n", a.l3Avg, b.l3Avg, b.l3Avg - a.l3Avg);
                fwprintf(mf, L"| 平均有效频率 (MHz) | %.0f | %.0f | %+.0f |\n", a.effAvg, b.effAvg, b.effAvg - a.effAvg);
                fwprintf(mf, L"| 平均功耗 (W) | %.1f | %.1f | %+.1f |\n", a.powerAvg, b.powerAvg, b.powerAvg - a.powerAvg);
                fwprintf(mf, L"| 平均温度 (°C) | %.1f | %.1f | %+.1f |\n", a.tempAvg, b.tempAvg, b.tempAvg - a.tempAvg);
                fwprintf(mf, L"| 平均 VID (V) | %.3f | %.3f | %+.3f |\n", a.vidAvg, b.vidAvg, b.vidAvg - a.vidAvg);
                fwprintf(mf, L"| 帧时间 平均 (ms) | %.2f | %.2f | %+.2f |\n", a.frameAvg, b.frameAvg, b.frameAvg - a.frameAvg);
                fwprintf(mf, L"| 帧时间 p99 (ms) | %.2f | %.2f | %+.2f |\n", a.frameP99, b.frameP99, b.frameP99 - a.frameP99);
                fwprintf(mf, L"| 1%% Low (FPS) | %.1f | %.1f | %+.1f |\n", a.fps1Low, b.fps1Low, b.fps1Low - a.fps1Low);
                fwprintf(mf, L"| 样本数 | %d | %d | %+d |\n", a.samples, b.samples, b.samples - a.samples);
                fclose(mf);
            }
            g_st.statusDetail = L"已导出 Markdown：" + outp; InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (g_repCompare && PtInRect(&g_repPdfBtn, pt)) { g_st.statusDetail = L"PDF 打印未实现：已提供 Markdown 与 CSV 导出。"; InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (PtInRect(&g_repAllBtn, pt)) { g_repFilter = 0; g_repScroll = 0; InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (PtInRect(&g_repFavBtn, pt)) { g_repFilter = 1 - g_repFilter; g_repScroll = 0; InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (PtInRect(&g_repSearchBox, pt)) { g_repSearchFocus = true; InvalidateRect(hwnd, nullptr, FALSE); return; }
        for (size_t si = 0; si < g_repStarRects.size() && si < g_repVis.size(); ++si) { if (PtInRect(&g_repStarRects[si], pt)) { const std::wstring& ff = g_st.reports[g_repVis[si]].file; if (IsFav(ff)) { for (size_t z = 0; z < g_favs.size(); ++z) if (g_favs[z] == ff) { g_favs.erase(g_favs.begin() + z); break; } } else g_favs.push_back(ff); SaveFavs(); InvalidateRect(hwnd, nullptr, FALSE); return; } }
        if (PtInRect(&g_repExportBtn, pt) && g_st.detail.loaded) {
            const ReportDetail& d = g_st.detail; std::wstring base = d.s.name; for (auto& ch : base) if (ch == L' ' || ch == L':') ch = L'-';
            std::wstring outp = ReportDir() + L"\\export_" + base + L".csv";
            FILE* cf = nullptr; if (_wfopen_s(&cf, outp.c_str(), L"w, ccs=UTF-8") == 0 && cf) {
                fwprintf(cf, L"metric,t_rel_s,value\n");
                auto dumpCsv = [&](const wchar_t* nm, const std::vector<float>& v) { if (v.size() < 2) return; for (size_t i = 0; i < v.size(); ++i) { double tt = -(double)(v.size() - 1 - i) * (d.s.duration / (double)(v.size() - 1)); fwprintf(cf, L"%s,%.3f,%.5f\n", nm, tt, (double)v[i]); } };
                dumpCsv(L"ipc", d.ipcSeries); dumpCsv(L"l3_miss_pct", d.l3Series); dumpCsv(L"eff_mhz", d.effSeries); dumpCsv(L"power_w", d.powerSeries); dumpCsv(L"temp_c", d.tempSeries); dumpCsv(L"vid_v", d.vidSeries); dumpCsv(L"frame_ms", d.frameSeries);
                fclose(cf);
            }
            g_st.statusDetail = L"已导出 CSV：" + outp; InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (PtInRect(&g_repDelBtn, pt) && g_st.detail.loaded) {
            if (MessageBoxW(hwnd, (L"确定删除报告 " + g_st.detail.s.name + L" 吗？此操作不可恢复。").c_str(), L"删除报告", MB_YESNO | MB_ICONWARNING) != IDYES) return;
            std::wstring fpath = g_st.detail.s.file; if (GetFileAttributesW(fpath.c_str()) == INVALID_FILE_ATTRIBUTES) fpath = ReportDir() + L"\\" + g_st.detail.s.file;
            DeleteFileW(fpath.c_str()); LoadReports(); g_st.selReport = 0; g_repDetail = -1; g_repCoreSel = -1; if (!g_st.reports.empty()) LoadReportDetail(0); g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); InvalidateRect(hwnd, nullptr, FALSE); return; }
        for (size_t i = 0; i < g_repRects.size(); ++i) {
            if (PtInRect(&g_repRects[i], pt)) { int ri = (i < g_repVis.size()) ? g_repVis[i] : (g_repScroll + (int)i); if (g_bulkMode) { if (ri < (int)g_bulkSel.size()) g_bulkSel[ri] = !g_bulkSel[ri]; InvalidateRect(hwnd, nullptr, FALSE); break; } if (g_repCompare) { if (!g_cmpA.loaded) g_cmpA = g_st.detail; g_repCmpB = ri; LoadReportDetail(ri); InvalidateRect(hwnd, nullptr, FALSE); break; } g_st.selReport = ri; LoadReportDetail(ri); g_repDetail = -1; g_repCoreSel = -1; g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); InvalidateRect(hwnd, nullptr, FALSE); break; }
        }
        if (g_repCompare && PtInRect(&g_repBackRect, pt)) { g_repCompare = 0; g_repCmpB = -1; if (g_cmpA.loaded) g_st.detail = g_cmpA; g_cmpA = ReportDetail{}; g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (g_repDetail >= 0) {
            if (PtInRect(&g_repBackRect, pt)) {
                if (g_repDetail == 7 && g_repCoreSel >= 0) g_repCoreSel = -1;
                else { g_repDetail = -1; g_repCoreSel = -1; }
                g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); InvalidateRect(hwnd, nullptr, FALSE);
            } else if (g_repDetail == 7 && g_repCoreSel < 0) {
                for (int i = 0; i < 64; ++i) if (PtInRect(&g_repCoreRects[i], pt)) { g_repCoreSel = i; g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); InvalidateRect(hwnd, nullptr, FALSE); break; }
            }
            return;
        }
        for (int i = 0; i < 9; ++i) {
            if (PtInRect(&g_repCardRects[i], pt)) { g_repDetail = i; g_repCoreSel = -1; g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); InvalidateRect(hwnd, nullptr, FALSE); break; }
        }
    } else if (g_st.page == 1) {
        for (size_t i = 0; i < g_confRects.size(); ++i) { if (PtInRect(&g_confRects[i], pt)) { wchar_t ad[MAX_PATH] = { 0 }; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH); std::wstring cd = std::wstring(ad) + L"\\PerfMonitor"; CreateDirectoryW(cd.c_str(), nullptr); FILE* cf = nullptr; if (_wfopen_s(&cf, (cd + L"\\uprof_conf.txt").c_str(), L"w, ccs=UTF-8") == 0 && cf) { fwprintf(cf, L"%s", g_confPaths[i].c_str()); fclose(cf); } g_st.statusDetail = L"已切换 uProf 配置，将在下一轮采集生效。"; InvalidateRect(hwnd, nullptr, FALSE); return; } }
        if (PtInRect(&g_uprofBtn, pt)) {
            wchar_t file[MAX_PATH] = { 0 };
            OPENFILENAMEW ofn{};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hwnd;
            ofn.lpstrFilter = L"AMDuProfPcm.exe\0AMDuProfPcm.exe\0*.*\0*.*\0";
            ofn.lpstrFile = file;
            ofn.nMaxFile = MAX_PATH;
            ofn.lpstrTitle = L"选择 AMDuProfPcm.exe";
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
            if (GetOpenFileNameW(&ofn)) {
                g_uprofPath = file;
                SetUProfExePath(g_uprofPath);
                wchar_t appdata[MAX_PATH] = { 0 };
                GetEnvironmentVariableW(L"LOCALAPPDATA", appdata, MAX_PATH);
                std::wstring p = std::wstring(appdata) + L"\\PerfMonitor\\uprof_path.txt";
                FILE* fp = nullptr;
                if (_wfopen_s(&fp, p.c_str(), L"w, ccs=UTF-8") == 0 && fp) { fwprintf(fp, L"%s", g_uprofPath.c_str()); fclose(fp); }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return;
        }
        for (int i = 0; i < kMaxCores; ++i) {
            if (PtInRect(&g_coreRects[i], pt)) { g_coreOn[i] = !g_coreOn[i]; SaveCorePrefs(); InvalidateRect(hwnd, nullptr, FALSE); break; }
        }
    }
}

void DrawAll(HDC dc, const RECT& rc, AppState& st) {
    double now = NowSec();
    FillRect(dc, &rc, g_bgBrush);
    DrawSidebar(dc, rc);

    RECT body{ SIDEBAR_W + 16, TOPBAR_H + 6, rc.right - 16, rc.bottom - 16 };
    if (body.bottom <= body.top + 40) return;

    switch (st.page) {
    case 0: DrawMonitor(dc, body, now); break;
    case 1: DrawProcessor(dc, body, now); break;
    case 2: DrawReports(dc, body, now); break;
    }

    // page title in top bar
    const wchar_t* titles[3] = { L"监控", L"处理器", L"报告" };
    TextAt(dc, SIDEBAR_W + 16, 12, titles[st.page], C_TEXT, g_fTitle);
    { RECT sr{ SIDEBAR_W + 16, 46, rc.right - 860, 64 };
      const wchar_t* stxt = (st.page == 0) ? st.statusDetail.c_str() : (st.page == 1 ? L"先选处理器，再决定观察哪些核心" : L"历史采集整理成报告，可按指标查看详情");
      if (stxt && *stxt) TextBox(dc, sr, stxt, C_MUTED, g_fTiny, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX); }

    DrawTopControls(dc, rc);
    if (g_showOnboarding) DrawOnboarding(dc, rc);
}

// ---------------- data pumping ----------------
static void RefreshPoll() {
    std::vector<Sample> rows;
    if (g_st.collector.Poll(rows)) {
        g_st.emptyRounds = 0;
        double now = NowSec();
        int n = (int)rows.size();
        double dt = g_st.intervalMs / 1000.0;
        for (int i = 0; i < n; ++i) {
            double t = now - (n - 1 - i) * dt;
            Sample& s = rows[i];
            g_st.ipc.Push(t, s.ipc);
            g_st.l3Pct.Push(t, s.l3MissPct);
            g_st.l3Lat.Push(t, s.l3Latency);
            g_st.memBw.Push(t, s.memBw);
            g_st.brMiss.Push(t, s.branchMiss);
            if (s.effFreq > 0) g_st.effFreq.Push(t, s.effFreq);
            if (g_st.util.size() < s.util.size()) g_st.util.resize(s.util.size());
            for (size_t c = 0; c < s.util.size(); ++c) g_st.util[c].Push(t, s.util[c]);
        }
        g_st.coresKnown = (int)g_st.util.size();
        if (g_st.ipc.Last() > 0 && g_st.status == L"NO DATA") g_st.status = L"Collecting";
    } else if (g_st.running && g_st.ipc.Empty() && ++g_st.emptyRounds >= 3 &&
               (GetTickCount64() - (unsigned long long)g_st.tStart * 1000) > (unsigned long long)g_st.roundSec * 2000) {
        g_st.emptyRounds = 0;
        g_st.status = L"NO DATA";
        const std::wstring& why = g_st.collector.LastError();
        g_st.statusDetail = L"uProf 未产出数据：配置路径不可读或 PMU 被占用（详见 app.log）。";
    }
    if (g_st.running && g_st.collector.TargetExited()) {
        extern void StopCollection();
        StopCollection();
        g_st.running = false; g_st.frames.Stop(); KillTimer(g_hwnd, 1);
        g_st.statusDetail = L"目标进程已退出，采集停止。";
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// Fallback when uProf is not delivering: derive per-core utilisation from
// NtQuerySystemInformation(SystemProcessorPerformanceInformation).
static void CoreUtilFallback(double now) {
    if (!g_st.ipc.Empty()) return;
    typedef LONG (WINAPI* NtQSI)(ULONG, PVOID, ULONG, PULONG);
    static NtQSI fn = nullptr; static bool tried = false;
    if (!tried) { tried = true; fn = (NtQSI)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation"); }
    if (!fn) return;
    struct SPI { LARGE_INTEGER Idle, Kernel, User, Dpc, Interrupt; ULONG InterruptCount; };
    SPI buf[64]; ULONG need = 0;
    if (fn(8, buf, sizeof(buf), &need) != 0) return;
    int n = (int)(need / sizeof(SPI)); if (n > 64) n = 64; if (n <= 0) return;
    static unsigned long long prevIdle[64], prevBusy[64]; static bool has = false; static int prevN = 0;
    if (g_st.util.size() < (size_t)n) g_st.util.resize(n);
    for (int i = 0; i < n; ++i) {
        unsigned long long idle = (unsigned long long)buf[i].Idle.QuadPart;
        unsigned long long busy = (unsigned long long)(buf[i].Kernel.QuadPart + buf[i].User.QuadPart - buf[i].Idle.QuadPart);
        if (has && i < prevN) {
            unsigned long long di = idle - prevIdle[i], db = busy - prevBusy[i];
            double tot = (double)(di + db);
            if (tot > 0) g_st.util[i].Push(now, 100.0 * (double)db / tot);
        }
        prevIdle[i] = idle; prevBusy[i] = busy;
    }
    prevN = n; has = true; g_st.coresKnown = n;
}

static void SysTick() {
    { MEMORYSTATUSEX ms{ sizeof(MEMORYSTATUSEX) }; if (GlobalMemoryStatusEx(&ms)) g_st.memPct.Push(NowSec(), (double)ms.dwMemoryLoad); }
    SysMetrics m;
    if (g_st.sys.Sample(m)) {
        g_st.sysOk = true;
        g_st.sysLast = m;
        double now = NowSec();
        if (g_st.running) {
            if (m.powerW > 0) g_st.power.Push(now, m.powerW);
            if (m.hasTemp) g_st.temp.Push(now, m.tempC);
            if (m.hasVid) g_st.vid.Push(now, m.vidV);
            CoreUtilFallback(now);
        }
        if (m.effMHz > 0 && g_st.ipc.Empty() && g_st.running) g_st.effFreq.Push(now, m.effMHz);
    }
}

void FeedFrames(AppState& st) {
    if (!st.frames.Active()) { st.frame.Clear(); return; }
    std::vector<double> vals;
    st.frames.Snapshot(vals);
    if (vals.empty()) return;
    double total = 0;
    for (double v : vals) total += v;
    double t = NowSec() - total / 1000.0;
    st.frame.p.clear();
    st.frame.p.reserve(vals.size());
    for (double v : vals) { t += v / 1000.0; st.frame.p.push_back({ t, v }); }
    double cut = t - 120.0;
    if (!st.frame.p.empty() && st.frame.p.front().t < cut) { size_t k = 0; while (k < st.frame.p.size() && st.frame.p[k].t < cut) ++k; st.frame.p.erase(st.frame.p.begin(), st.frame.p.begin() + k); }
}

static void FrameTick() {
    FeedFrames(g_st);
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// ---------------- controls ----------------
static void RefreshProcessList() {
    g_procs.clear();
    EnumWindows([](HWND h, LPARAM) -> BOOL {
        if (!IsWindowVisible(h)) return TRUE;
        if (GetWindowTextLengthW(h) <= 0) return TRUE;
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid == 0 || pid == GetCurrentProcessId()) return TRUE;
        if (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
        wchar_t title[256];
        GetWindowTextW(h, title, 256);
        wchar_t path[MAX_PATH]; DWORD sz = MAX_PATH;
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
        for (auto& e : g_procs) if (e.pid == (int)pid) return TRUE;
        g_procs.push_back({ (int)pid, name, title });
        return TRUE;
    }, 0);
    std::sort(g_procs.begin(), g_procs.end(), [](const ProcEntry& a, const ProcEntry& b) { return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; });
}

void StartCollection();
void StopCollection();

void StopCollection() {
    if (g_recording) SaveReport(g_recStart);
    g_recording = false;
    SetWindowTextW(g_btn, L"Start");
    g_st.statusDetail = L"监控持续运行中；点 Start 开始记录一份报告。";
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// Starts the always-on live monitor (idempotent).
void EnsureMonitor() {
    if (!g_st.running) {
        int idx = g_selInterval;
        if (idx < 0) idx = 1;
        if (idx > 4) idx = 4;
        int pid = 0;
        if (g_selProc < 0 || g_selProc >= (int)g_procs.size()) {
            g_selProc = -1;
            g_st.targetLabel = L"全系统";
        } else {
            int pos = g_selProc;
            HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)g_procs[pos].pid);
            if (!hp) { g_st.statusDetail = L"所选进程已退出，请重新选择目标。"; InvalidateRect(g_hwnd, nullptr, FALSE); return; }
            CloseHandle(hp);
            pid = g_procs[pos].pid;
            g_st.targetLabel = g_procs[pos].name + L" (pid " + std::to_wstring(pid) + L")";
        }
        int roundSec = 2;
        if (!g_st.collector.Start(kEff[idx], roundSec, pid)) {
            g_st.statusDetail = L"uProf 启动失败：请到「处理器」页确认引擎路径（详见 app.log）。";
            InvalidateRect(g_hwnd, nullptr, FALSE);
            return;
        }
        g_st.targetPid = pid;
        g_st.intervalMs = kEff[idx];
        g_st.roundSec = roundSec;
        g_st.tStart = NowSec();
        g_st.running = true;
        g_st.status = L"Collecting";
        if (pid) g_st.frames.Start(pid);
        SetTimer(g_hwnd, 1, 400, nullptr);
    }
}

// Start button: begin recording a report (monitor keeps running).
void StartCollection() {
    EnsureMonitor();
    if (!g_st.running) return;
    g_recStart = NowSec();
    g_recording = true;
    g_st.statusDetail = L"正在记录报告…（点 Stop 结束并保存到「报告」）";
    SetWindowTextW(g_btn, L"Stop");
    InvalidateRect(g_hwnd, nullptr, FALSE);
}
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_fTitle = CreateFontW(-22, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_fH1 = CreateFontW(-20, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_fBody = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_fSmall = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_fTiny = CreateFontW(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

        g_btn = CreateWindowW(L"BUTTON", L"Start", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 90, 30, hwnd, (HMENU)1001, nullptr, nullptr);

        for (int i = 0; i < kMaxCores; ++i) g_coreOn[i] = true;
        { SYSTEM_INFO si{}; GetSystemInfo(&si); g_st.coresKnown = (int)si.dwNumberOfProcessors; if (g_st.coresKnown < 1) g_st.coresKnown = 1; if (g_st.coresKnown > kMaxCores) g_st.coresKnown = kMaxCores; }
        LoadCorePrefs();
        LoadCardPrefs();
        g_selProc = -1;

        wchar_t appdata[MAX_PATH] = { 0 };
        GetEnvironmentVariableW(L"LOCALAPPDATA", appdata, MAX_PATH);
        std::wstring flag = std::wstring(appdata) + L"\\PerfMonitor\\onboarded.flag";
        g_showOnboarding = (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES);
        g_obT0 = NowSec();
        if (g_showOnboarding) SetTimer(hwnd, 5, 30, nullptr); else SetTimer(hwnd, 6, 900, nullptr);


        g_st.status = L"Idle";
        g_st.statusDetail = L"实时记录，窗口长度可切换";
        { wchar_t mp2[MAX_PATH] = { 0 }; GetModuleFileNameW(nullptr, mp2, MAX_PATH); bool na = false; for (const wchar_t* pp = mp2; *pp; ++pp) if (*pp >= 128) { na = true; break; } if (na) g_st.statusDetail = L"⚠ 程序在含中文的路径下：uProf 无法生成报告。请把整个文件夹移到纯英文路径（如 C:\\PerfMonitor）再运行。"; }
        SetTimer(hwnd, 2, 1000, nullptr);
        SetTimer(hwnd, 3, 500, nullptr);
        return 0;
    }
    case WM_SIZE: {
        int w = LOWORD(lp), h = HIWORD(lp);
        (void)h;
        if (g_btn) MoveWindow(g_btn, w - 130, 18, 100, 32, TRUE);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT di = (LPDRAWITEMSTRUCT)lp;
        if (di->CtlID == 1001) {
            RECT r = di->rcItem;
            bool down = (di->itemState & ODS_SELECTED) != 0;
            FillRect(di->hDC, &r, g_bgBrush);   // owner-draw leaves the default white face behind the rounded corners
            FillRound(di->hDC, r, down ? RGB(66, 78, 178) : C_ACCENT, C_ACCENT, 12);
            wchar_t txt[32]; GetWindowTextW(di->hwndItem, txt, 32);
            HGDIOBJ of = SelectObject(di->hDC, g_fBody);
            SetBkMode(di->hDC, TRANSPARENT);
            SetTextColor(di->hDC, RGB(238, 240, 251));
            DrawTextW(di->hDC, txt, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(di->hDC, of);
            return TRUE;
        }
        break;
    }
    case WM_COMMAND: {
        if (g_showOnboarding) return 0;
        if (LOWORD(wp) == 1001) { if (g_recording) StopCollection(); else StartCollection(); }
        return 0;
    }
    case WM_KEYDOWN: {
        if (g_showOnboarding) { if (wp == VK_ESCAPE) EndTour(hwnd); return 0; }
        if (wp == '1') { g_st.page = 0; g_repDetail = -1; g_repCoreSel = -1; g_cardPanel = false; InvalidateRect(hwnd, nullptr, FALSE); }
        else if (wp == '2') { g_st.page = 1; g_repDetail = -1; g_cardPanel = false; InvalidateRect(hwnd, nullptr, FALSE); }
        else if (wp == '3') { g_st.page = 2; g_repDetail = -1; g_repCoreSel = -1; g_cardPanel = false; LoadReports(); if (g_st.selReport < 0 && !g_st.reports.empty()) { g_st.selReport = 0; LoadReportDetail(0); } g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); InvalidateRect(hwnd, nullptr, FALSE); }
        else if (wp == 'S') { if (g_recording) StopCollection(); else StartCollection(); }
        else if (wp == 'R') { g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); InvalidateRect(hwnd, nullptr, FALSE); }
        else if (wp == VK_ESCAPE) { if (g_cardPanel) g_cardPanel = false; else if (g_repDetail >= 0) { if (g_repDetail == 7 && g_repCoreSel >= 0) g_repCoreSel = -1; else { g_repDetail = -1; g_repCoreSel = -1; } g_resT0 = NowSec(); SetTimer(hwnd, 4, 30, nullptr); } InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    case WM_CHAR: {
        if (g_repSearchFocus && g_st.page == 2) {
            if (wp == 8) { size_t l = wcslen(g_repSearch); if (l > 0) g_repSearch[l - 1] = 0; }
            else if (wp >= 32 && wp < 127) { size_t l = wcslen(g_repSearch); if (l < 30) { g_repSearch[l] = (wchar_t)wp; g_repSearch[l + 1] = 0; } }
            g_repScroll = 0; InvalidateRect(hwnd, nullptr, FALSE); return 0;
        }
        break;
    }
    case WM_MOUSEWHEEL: {
        if (g_st.page == 2 && g_repDetail < 0) { short dlt = (short)HIWORD(wp); g_repScroll -= (dlt > 0 ? 1 : -1) * 2; if (g_repScroll < 0) g_repScroll = 0; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    case WM_MOUSEMOVE: {
        g_mousePos.x = GET_X_LPARAM(lp); g_mousePos.y = GET_Y_LPARAM(lp);
        if (g_detSer && !IsIconic(hwnd)) InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        HandleClick(hwnd, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    }
    case WM_TIMER:
        if (wp == 1) RefreshPoll();
        else if (wp == 2) { SysTick(); if (!IsIconic(hwnd) && g_st.page == 0) InvalidateRect(hwnd, nullptr, FALSE); }
        else if (wp == 3) FrameTick();
        else if (wp == 4) { if (NowSec() - g_resT0 > 1.8) KillTimer(hwnd, 4); if (!IsIconic(hwnd)) InvalidateRect(hwnd, nullptr, FALSE); }
        else if (wp == 5) { if (NowSec() - g_obT0 > 0.5) KillTimer(hwnd, 5); InvalidateRect(hwnd, nullptr, FALSE); }
        else if (wp == 6) { KillTimer(hwnd, 6); if (!g_st.running) EnsureMonitor(); }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        static HDC mem = nullptr; static HBITMAP bmp = nullptr; static HGDIOBJ old = nullptr; static int bw = 0, bh = 0;
        if (!mem) mem = CreateCompatibleDC(hdc);
        if (!bmp || bw != rc.right || bh != rc.bottom) {
            if (bmp) { SelectObject(mem, old); DeleteObject(bmp); }
            bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
            old = SelectObject(mem, bmp); bw = rc.right; bh = rc.bottom;
        }
        DrawAll(mem, rc, g_st);
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, 1); KillTimer(hwnd, 2); KillTimer(hwnd, 3);
        StopCollection();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR lpCmdLine, int) {
    HANDLE onceMutex = CreateMutexW(nullptr, TRUE, L"PerfMonitor.uProf.single");
    if (onceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"CPU Performance Monitor is already running.\nClose the other window and try again.", L"Already running", MB_ICONINFORMATION | MB_OK);
        CloseHandle(onceMutex);
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    g_bgBrush = CreateSolidBrush(C_BG);
    g_sideBrush = CreateSolidBrush(C_SIDE);

    g_st.sys.Init();
    {
        wchar_t ad[MAX_PATH] = { 0 };
        GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH);
        CreateDirectoryW((std::wstring(ad) + L"\\PerfMonitor").c_str(), nullptr);
        std::wstring pf = std::wstring(ad) + L"\\PerfMonitor\\uprof_path.txt";
        FILE* fp = nullptr;
        if (_wfopen_s(&fp, pf.c_str(), L"r, ccs=UTF-8") == 0 && fp) {
            wchar_t buf[512] = { 0 };
            if (fgetws(buf, 512, fp)) g_uprofPath = buf;
            fclose(fp);
            while (!g_uprofPath.empty() && (g_uprofPath.back() == L'\n' || g_uprofPath.back() == L'\r' || g_uprofPath.back() == L' ')) g_uprofPath.pop_back();
        }
        if (!g_uprofPath.empty()) SetUProfExePath(g_uprofPath);
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"PerfMonWnd";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = g_bgBrush;
    wc.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
    RegisterClassW(&wc);

    g_hwnd = CreateWindowW(L"PerfMonWnd", L"PerfMonitor", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 1360, 860, nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd) {
        wchar_t msg[160]; swprintf_s(msg, L"Could not create the main window (error %lu).", GetLastError());
        MessageBoxW(nullptr, msg, L"Startup failed", MB_ICONERROR | MB_OK);
        CloseHandle(onceMutex);
        return 1;
    }
    ShowWindow(g_hwnd, SW_SHOW);

    // Rounded window corners + dark title bar (Windows 11).
    {
        BOOL dark = FALSE;
        DwmSetWindowAttribute(g_hwnd, 20, &dark, sizeof(dark));
        DWORD pref = 2;  // DWMWCP_ROUND
        DwmSetWindowAttribute(g_hwnd, 33, &pref, sizeof(pref));
    }

    if (lpCmdLine && wcsstr(lpCmdLine, L"--autostart")) PostMessageW(g_hwnd, WM_COMMAND, 1001, 0);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) { TranslateMessage(&m); DispatchMessageW(&m); }
    g_st.sys.Close();
    CoUninitialize();
    return 0;
}
