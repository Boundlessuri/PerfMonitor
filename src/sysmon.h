#pragma once
#include <windows.h>
#include <string>

struct SysMetrics {
    double perfPct = 0;   // % Processor Performance from PDH
    double baseMHz = 0;   // TSC-measured base clock (scales with BCLK)
    double effMHz = 0;    // baseMHz * perfPct / 100
    double powerW = 0;    // RAPL package power
    double tempC = 0;     // 0 when unavailable
    bool hasTemp = false;
    double vidV = 0;      // 0 when unavailable
    bool hasVid = false;
    double ccd[8] = { 0 };   // per-CCD die temperatures (Tccd)
    int ccdCount = 0;
};

// Reads CPU frequency / power / (optional) temperature and voltage.
// Frequency is derived from a measured TSC rate rather than the firmware
// nominal, so an overclocked base clock still reports the real value.
class SysMon {
public:
    bool Init();
    void Close();
    bool Sample(SysMetrics& out);
    double BaseMHz() const { return baseMHz_; }
    double NominalMHz() const { return nominalMHz_; }
private:
    void MeasureTsc();
    void* query_ = nullptr;
    void* cPerf_ = nullptr;
    void* cPower_ = nullptr;
    void* cTemp_ = nullptr;
    double baseMHz_ = 0;
    double nominalMHz_ = 0;
};
