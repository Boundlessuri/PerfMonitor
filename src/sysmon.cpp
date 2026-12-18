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

    out.effMHz = out.baseMHz * (out.perfPct / 100.0);
    return true;
}
