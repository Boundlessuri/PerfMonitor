#include "sysmon.h"
#include <pdh.h>
#include <pdhmsg.h>
#include <intrin.h>
#include <vector>

#pragma comment(lib, "pdh.lib")

static double QpcFreq() {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return (double)f.QuadPart;
}

void SysMon::MeasureTsc() {
    // TSC on Zen scales with BCLK, so the measured rate is the true base clock,
    // not the firmware nominal. Take the best of a few passes.
    double best = 0;
    for (int pass = 0; pass < 3; ++pass) {
        LARGE_INTEGER q0, q1;
        QueryPerformanceCounter(&q0);
        unsigned long long t0 = __rdtsc();
        Sleep(120);
        unsigned long long t1 = __rdtsc();
        QueryPerformanceCounter(&q1);
        double sec = (double)(q1.QuadPart - q0.QuadPart) / QpcFreq();
        if (sec <= 0) continue;
        double mhz = (double)(t1 - t0) / sec / 1e6;
        if (mhz > best) best = mhz;
    }
    baseMHz_ = best;

    HKEY k;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                      L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                      0, KEY_READ, &k) == ERROR_SUCCESS) {
        DWORD v = 0, sz = sizeof(v), type = 0;
        if (RegQueryValueExW(k, L"~MHz", nullptr, &type, (LPBYTE)&v, &sz) == ERROR_SUCCESS)
            nominalMHz_ = (double)v;
        RegCloseKey(k);
    }
}

// ---------------- AMD CPU temperature via SMN (inpoutx64 + MMCONFIG) ----------------
// SMN index/data live in PCI config space of D0F0 (bus 0, dev 0, fn 0): 0x60/0x64.
// Register 0x00059800 = THM_TCON_CUR_TMP, same formula as Linux k10temp:
//   temp = ((v >> 21) & 0x7FF) * 0.125  ; if (bit19 set || TJ_SEL==3) temp -= 49
typedef LPVOID(__stdcall* MapPhysToLinFn)(LPVOID, DWORD, PHANDLE);
typedef BOOL(__stdcall* UnmapPhysToMemFn)(HANDLE, LPVOID);

static BYTE* g_ecfg = nullptr;
static HANDLE g_inpHandle = nullptr;
static UnmapPhysToMemFn g_unmap = nullptr;

static void AmdSmnClose() {
    if (g_ecfg && g_unmap && g_inpHandle) g_unmap(g_inpHandle, g_ecfg);
    g_ecfg = nullptr; g_inpHandle = nullptr;
}

static ULONGLONG AmdMcfgBase() {
    DWORD sz = GetSystemFirmwareTable('ACPI', 'GFCM', nullptr, 0);
    if (!sz) return 0;
    std::vector<BYTE> buf(sz);
    if (!GetSystemFirmwareTable('ACPI', 'GFCM', buf.data(), sz)) return 0;
    for (DWORD i = 0; i + 48 <= sz; ++i) {
        if (buf[i] == 'M' && buf[i + 1] == 'C' && buf[i + 2] == 'F' && buf[i + 3] == 'G') {
            ULONGLONG base = *(ULONGLONG*)(buf.data() + i + 44);
            if (base >= 0x10000000ULL && base < 0x100000000ULL) return base;
        }
    }
    return 0;
}

static bool AmdSmnOpen() {
    if (g_ecfg) return true;
    const wchar_t* cands[] = {
        L"inpoutx64.dll",
        L"C:\\Program Files\\OpenRGB Windows 64-bit\\inpoutx64.dll",
        L"C:\\Program Files (x86)\\OpenRGB Windows 64-bit\\inpoutx64.dll",
    };
    HMODULE h = nullptr;
    for (auto c : cands) { h = LoadLibraryW(c); if (h) break; }
    if (!h) return false;
    MapPhysToLinFn map = (MapPhysToLinFn)GetProcAddress(h, "MapPhysToLin");
    g_unmap = (UnmapPhysToMemFn)GetProcAddress(h, "UnmapPhysicalMemory");
    if (!map || !g_unmap) return false;
    ULONGLONG base = AmdMcfgBase();
    if (!base) base = 0xF0000000ULL;
    HANDLE hm = nullptr;
    g_ecfg = (BYTE*)map((LPVOID)base, 0x1000000, &hm);
    if (!g_ecfg) return false;
    g_inpHandle = hm;
    return true;
}

static ULONG AmdEcRead(ULONG dev, ULONG fn, ULONG reg) {
    return *(volatile ULONG*)(g_ecfg + ((dev << 15) | (fn << 12) | (reg & 0xFFC)));
}
static void AmdEcWrite(ULONG dev, ULONG fn, ULONG reg, ULONG v) {
    *(volatile ULONG*)(g_ecfg + ((dev << 15) | (fn << 12) | (reg & 0xFFC))) = v;
}
static ULONG AmdSmnRead(ULONG addr) {
    AmdEcWrite(0, 0, 0x60, addr);
    return AmdEcRead(0, 0, 0x64);
}

static bool AmdVid(double& out) {
    { int r4[4]; __cpuid(r4, 1); int eax = r4[0]; int bf = (eax >> 8) & 0xF, ef = (eax >> 20) & 0xFF; int fam = (bf == 0xF) ? bf + ef : bf; int bm = (eax >> 4) & 0xF, em = (eax >> 16) & 0xF; int mod = (bf == 0xF) ? (bm | (em << 4)) : bm; if (fam == 0x1A) return false; if (fam == 0x19 && (mod & 0xFF) >= 0x40) return false; }
    if (!AmdSmnOpen()) return false;
    ULONG tfn = AmdSmnRead(0x0005A008u);
    ULONG core = AmdSmnRead(0x0005A010u);
    if (core == 0 || core == 0xFFFFFFFF) return false;
    if ((tfn & 1u) != 0) return false;
    unsigned code = (core >> 16) & 0xFFu;
    double v = 1.550 - 0.00625 * (double)code;
    if (v >= 0.5 && v <= 1.55) { out = v; return true; }
    return false;
}

static int AmdCcdOffset(int fam, int model, int& maxCcd) {
    int m = model & 0xFF;
    if (fam == 0x17) {
        if (m == 0x01 || m == 0x08 || m == 0x11 || m == 0x18 || m == 0x31 || m == 0x47 || m == 0x60 || m == 0x68 || m == 0x71) { maxCcd = 4; return 0x154; }
        if (m >= 0xA0 && m <= 0xAF) { maxCcd = 8; return 0x300; }
        return 0;
    }
    if (fam == 0x19) {
        if (m == 0x00 || m == 0x01 || m == 0x08 || m == 0x21 || (m >= 0x50 && m <= 0x5F)) { maxCcd = 8; return 0x154; }
        if ((m >= 0x40 && m <= 0x4F) || (m >= 0x10 && m <= 0x1F) || (m >= 0xA0 && m <= 0xAF)) { maxCcd = 8; return 0x300; }
        if ((m >= 0x60 && m <= 0x6F) || (m >= 0x70 && m <= 0x7F)) { maxCcd = 8; return 0x308; }
        return 0;
    }
    if (fam == 0x1A) {
        if (m <= 0x1F) { maxCcd = 8; return 0x1F0; }
        if (m >= 0x40 && m <= 0x4F) { maxCcd = 8; return 0x308; }
        return 0;
    }
    return 0;
}

static void AmdReadCcd(double* out, int& cnt) {
    cnt = 0;
    int regs[4];
    __cpuid(regs, 0);
    if (regs[0] < 1) return;
    __cpuid(regs, 1);
    int eax = regs[0];
    int baseFam = (eax >> 8) & 0xF, extFam = (eax >> 20) & 0xFF;
    int fam = (baseFam == 0xF) ? (baseFam + extFam) : baseFam;
    int baseModel = (eax >> 4) & 0xF, extModel = (eax >> 16) & 0xF;
    int model = (baseFam == 0xF) ? (baseModel | (extModel << 4)) : baseModel;
    int maxCcd = 0; int off = AmdCcdOffset(fam, model, maxCcd);
    if (!off || !AmdSmnOpen()) return;
    for (int i = 0; i < maxCcd && cnt < 8; ++i) {
        ULONG v = AmdSmnRead(0x00059800u + (ULONG)off + 4u * (ULONG)i);
        if (v == 0xFFFFFFFFu || v == 0) continue;
        if (!(v & 0x800u)) continue;
        double t = (double)(v & 0x7FFu) * 0.125 - 49.0;
        if (t > -30.0 && t < 150.0) out[cnt++] = t;
    }
}

static bool AmdCpuTemp(double& out) {
    if (!AmdSmnOpen()) return false;
    ULONG v = AmdSmnRead(0x00059800u);
    if (v == 0 || v == 0xFFFFFFFF) return false;
    double t = (double)((v >> 21) & 0x7FF) * 0.125;
    if ((v & 0x80000u) || ((v & 0x30000u) == 0x30000u)) t -= 49.0;
    if (t > -30.0 && t < 150.0) { out = t; return true; }
    return false;
}

bool SysMon::Init() {
    MeasureTsc();

    PDH_HQUERY q = nullptr;
    if (PdhOpenQueryW(nullptr, 0, &q) != ERROR_SUCCESS) return false;
    query_ = q;

    PDH_HCOUNTER c = nullptr;
    if (PdhAddEnglishCounterW(q, L"\\Processor Information(_Total)\\% Processor Performance", 0, &c) == ERROR_SUCCESS)
        cPerf_ = c;
    c = nullptr;
    if (PdhAddEnglishCounterW(q, L"\\Energy Meter(RAPL_Package0_PKG)\\Power", 0, &c) == ERROR_SUCCESS)
        cPower_ = c;
    c = nullptr;
    if (PdhAddEnglishCounterW(q, L"\\Thermal Zone Information(*)\\Temperature", 0, &c) == ERROR_SUCCESS)
        cTemp_ = c;

    PdhCollectQueryData(q);   // prime rate counters
    return baseMHz_ > 0;
}

void SysMon::Close() {
    if (query_) { PdhCloseQuery((PDH_HQUERY)query_); query_ = nullptr; }
    cPerf_ = cPower_ = cTemp_ = nullptr;
}

bool SysMon::Sample(SysMetrics& out) {
    out = SysMetrics{};
    out.baseMHz = baseMHz_;
    if (!query_) return false;
    PDH_HQUERY q = (PDH_HQUERY)query_;
    if (PdhCollectQueryData(q) != ERROR_SUCCESS) return false;

    PDH_FMT_COUNTERVALUE v{};
    if (cPerf_ && PdhGetFormattedCounterValue((PDH_HCOUNTER)cPerf_, PDH_FMT_DOUBLE, nullptr, &v) == ERROR_SUCCESS)
        out.perfPct = v.doubleValue;

    v = PDH_FMT_COUNTERVALUE{};
    if (cPower_ && PdhGetFormattedCounterValue((PDH_HCOUNTER)cPower_, PDH_FMT_DOUBLE, nullptr, &v) == ERROR_SUCCESS)
        out.powerW = v.doubleValue / 1000.0;   // counter reports milliwatts

    if (cTemp_) {
        DWORD sz = 0, cnt = 0;
        PDH_FMT_COUNTERVALUE_ITEM_W* items = nullptr;
        if (PdhGetFormattedCounterArrayW((PDH_HCOUNTER)cTemp_, PDH_FMT_DOUBLE, &sz, &cnt, nullptr) == PDH_MORE_DATA && sz > 0) {
            std::vector<BYTE> buf(sz);
            items = (PDH_FMT_COUNTERVALUE_ITEM_W*)buf.data();
            if (PdhGetFormattedCounterArrayW((PDH_HCOUNTER)cTemp_, PDH_FMT_DOUBLE, &sz, &cnt, items) == ERROR_SUCCESS) {
                for (DWORD i = 0; i < cnt; ++i) {
                    double t = items[i].FmtValue.doubleValue;
                    if (t > 1.0 && t < 150.0) { out.tempC = t; out.hasTemp = true; break; }
                }
            }
        }
    }

    if (!out.hasTemp) { double t; if (AmdCpuTemp(t)) { out.tempC = t; out.hasTemp = true; } }
    if (!out.hasVid) { double v; if (AmdVid(v)) { out.vidV = v; out.hasVid = true; } }
    AmdReadCcd(out.ccd, out.ccdCount);
    out.effMHz = out.baseMHz * (out.perfPct / 100.0);
    return true;
}
