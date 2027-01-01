#pragma once
#include <windows.h>
#undef min
#undef max
#include <vector>
#include <string>
#include <algorithm>
#include "uprof.h"
#include "frames.h"
#include "sysmon.h"

struct Pt { double t; double v; };

struct Curve {
    std::vector<Pt> p;
    void Push(double t, double v, double keepSec = 900.0) {
        p.push_back({ t, v });
        if (p.size() > 32 && p.front().t < t - keepSec) {
            size_t i = 0;
            while (i < p.size() && p[i].t < t - keepSec) ++i;
            p.erase(p.begin(), p.begin() + i);
        }
    }
    void Clear() { p.clear(); }
    bool Empty() const { return p.empty(); }
    double Last() const { return p.empty() ? 0.0 : p.back().v; }
};

struct Stats {
    int n = 0;
    double avg = 0, p50 = 0, p95 = 0, p99 = 0, mx = 0, mn = 0;
};

struct ReportSummary {
    std::wstring file;
    std::wstring name;
    std::wstring time;
    int samples = 0;
    double duration = 0;
    double ipcAvg = 0, l3Avg = 0, l3LatAvg = 0;
    double frameAvg = 0, frameP99 = 0, frameMax = 0;
    double effAvg = 0, powerAvg = 0, tempAvg = 0, vidAvg = 0;
    bool hasFrame = false, hasTemp = false, hasVid = false;
    double fpsAvg = 0, fps1Low = 0, fps01Low = 0, frameP50 = 0, frameP999 = 0; int stutterN = 0; double stutterThr = 0;
};

struct ReportDetail {
    ReportSummary s;
    std::vector<float> ipcSeries, frameSeries, l3Series, effSeries, powerSeries, tempSeries, vidSeries;
    std::vector<std::vector<float>> coreSeries;
    std::vector<float> memSeries;
    std::vector<float> memBwSeries;
    bool loaded = false;
};

struct AppState {
    UProfCollector collector;
    FrameCapture frames;
    SysMon sys;

    bool running = false;
    int page = 0;                 // 0 监控 1 报告 2 分析 3 当前状态
    int intervalMs = 544;
    int roundSec = 3;
    int targetPid = 0;            // 0 = whole system
    std::wstring targetLabel;
    std::wstring status;
    std::wstring statusDetail;

    Curve ipc, l3Pct, l3Lat, effFreq, power, temp, vid, memPct, memBw, brMiss;
    std::vector<Curve> util;
    Curve frame;

    double tStart = 0;
    int emptyRounds = 0;
    int coresKnown = 6;

    bool frameLoaded = false;
    double frameAvg = 0, frameP99 = 0, frameMax = 0;

    SysMetrics sysLast;
    bool sysOk = false;
    double lastSysTick = 0;

    // reports
    std::vector<ReportSummary> reports;
    int selReport = -1;
    ReportDetail detail;
    double lastReportScan = 0;

    size_t capacity = 1200;
};

void DrawAll(HDC hdc, const RECT& rc, AppState& st);
void FeedFrames(AppState& st);
