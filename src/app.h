#pragma once
#include <windows.h>
// windows.h defines min/max as macros, which breaks std::min/std::max/std::clamp.
#undef min
#undef max
#include <vector>
#include <string>
#include <algorithm>
#include "uprof.h"
#include "frames.h"

// Simple ring buffer used by every plot panel.
struct Series {
    std::vector<double> v;
    void Push(double x, size_t cap) {
        v.push_back(x);
        if (v.size() > cap) v.erase(v.begin(), v.begin() + (v.size() - cap));
    }
    void Clear() { v.clear(); }
};

struct AppState {
    UProfCollector collector;
    bool running = false;
    int intervalMs = 544;
    int roundSec = 3;
    int durationSec = 600;
    int targetPid = 0;              // 0 = whole system
    std::wstring targetLabel;
    FrameCapture frames;

    Series ipc;
    Series l3Pct;
    Series l3Lat;
    std::vector<Series> util;   // one per core
    Series frame;               // frame time ms (single series)

    size_t capacity = 1200;
    int emptyRounds = 0;
    unsigned long startTick = 0;
    bool frameLoaded = false;
    double frameAvg = 0, frameP99 = 0, frameMax = 0;
    std::wstring status;
    std::wstring statusDetail;
    int coresKnown = 6;
};

void DrawAll(HDC hdc, const RECT& rc, AppState& st);
void FeedFrames(AppState& st);
