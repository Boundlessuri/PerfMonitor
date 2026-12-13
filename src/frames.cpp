#include "frames.h"
#include <windows.h>
#include <evntrace.h>
#include <evntcons.h>
#include <thread>
#include <mutex>
#include <cstdio>

#pragma comment(lib, "advapi32.lib")

// Microsoft-Windows-DXGI: emits a Present Start (42) / Stop (43) pair per
// presented frame. One Start event per frame gives the frame interval directly.
static const GUID kDxgiProvider =
    { 0xCA11C036, 0x0102, 0x4A2D, { 0xA6, 0xAD, 0xF0, 0x3C, 0xFE, 0xD5, 0xD3, 0xC9 } };

static const USHORT kEvtPresentStart = 42;

static TRACEHANDLE g_session = 0;
static TRACEHANDLE g_trace = 0;
static std::thread g_thread;
static std::mutex g_mu;
static std::vector<double> g_ts;     // present timestamps, 100 ns units
static int g_targetPid = 0;
static bool g_stopping = false;
static wchar_t g_sessionName[96] = L"";
static wchar_t g_errBuf[160] = L"";

static void WINAPI OnEvent(PEVENT_RECORD ev) {
    if (!ev || g_stopping) return;
    if (ev->EventHeader.EventDescriptor.Id != kEvtPresentStart) return;
    if (!IsEqualGUID(ev->EventHeader.ProviderId, kDxgiProvider)) return;
    if ((int)ev->EventHeader.ProcessId != g_targetPid) return;

    double t = (double)ev->EventHeader.TimeStamp.QuadPart;
    std::lock_guard<std::mutex> lk(g_mu);
    g_ts.push_back(t);
    if (g_ts.size() > 60000)
        g_ts.erase(g_ts.begin(), g_ts.begin() + 30000);
}

bool FrameCapture::Start(int pid) {
    Stop();
    err_ = L"";
    if (pid <= 0) { err_ = L"no target process selected"; return false; }

    g_targetPid = pid;
    g_stopping = false;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_ts.clear();
    }

    // A per-process name can never collide with a session left behind by an
    // earlier run under a different security context, which would otherwise
    // make both stop and start fail with ERROR_ACCESS_DENIED.
    swprintf_s(g_sessionName, L"PerfMonitorFrame-%u", GetCurrentProcessId());

    // ClientContext 2 = system time in 100 ns units, so intervals convert with
    // a single divide by 10000.
    const size_t nameBytes = (wcslen(g_sessionName) + 1) * sizeof(wchar_t);
    const size_t propsSize = sizeof(EVENT_TRACE_PROPERTIES) + nameBytes;
    std::vector<BYTE> buf(propsSize, 0);
    auto* props = (EVENT_TRACE_PROPERTIES*)buf.data();
    props->Wnode.BufferSize = (ULONG)propsSize;
    props->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    props->Wnode.ClientContext = 2;
    props->LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
    props->FlushTimer = 1;
    props->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
    props->BufferSize = 64;
    props->MinimumBuffers = 8;
    props->MaximumBuffers = 32;
    wcscpy_s((wchar_t*)(buf.data() + sizeof(EVENT_TRACE_PROPERTIES)),
             nameBytes / sizeof(wchar_t), g_sessionName);

    // A previous instance killed by the user leaves its session registered and
    // would make every later Start fail. Stop it, then retry a few times so a
    // session still winding down does not block a fresh start.
    ULONG rc = ERROR_SUCCESS;
    for (int attempt = 0; attempt < 4; ++attempt) {
        ControlTraceW(0, g_sessionName, props, EVENT_TRACE_CONTROL_STOP);
        rc = StartTraceW(&g_session, g_sessionName, props);
        if (rc == ERROR_SUCCESS) break;
        Sleep(150);
    }
    if (rc != ERROR_SUCCESS) {
        swprintf_s(g_errBuf, L"StartTrace failed (err %lu)", rc);
        err_ = g_errBuf;
        return false;
    }

    rc = EnableTraceEx2(g_session, &kDxgiProvider, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                        TRACE_LEVEL_VERBOSE, 0xFFFFFFFFFFFFFFFFull, 0, 0, nullptr);
    if (rc != ERROR_SUCCESS) {
        ControlTraceW(g_session, g_sessionName, props, EVENT_TRACE_CONTROL_STOP);
        g_session = 0;
        swprintf_s(g_errBuf, L"EnableTraceEx2 failed (err %lu)", rc); err_ = g_errBuf;
        return false;
    }

    EVENT_TRACE_LOGFILEW lf{};
    lf.LoggerName = g_sessionName;
    lf.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
    lf.EventRecordCallback = OnEvent;

    g_trace = OpenTraceW(&lf);
    if (g_trace == INVALID_PROCESSTRACE_HANDLE) {
        ControlTraceW(g_session, g_sessionName, props, EVENT_TRACE_CONTROL_STOP);
        g_session = 0;
        err_ = L"OpenTrace failed";
        return false;
    }

    g_thread = std::thread([] {
        TRACEHANDLE h = g_trace;
        ProcessTrace(&h, 1, nullptr, nullptr);
    });

    active_ = true;
    pid_ = pid;
    return true;
}

void FrameCapture::Stop() {
    if (!active_ && g_session == 0) return;
    g_stopping = true;

    if (g_trace && g_trace != INVALID_PROCESSTRACE_HANDLE) {
        CloseTrace(g_trace);          // unblocks ProcessTrace
        g_trace = 0;
    }
    if (g_thread.joinable()) g_thread.join();

    if (g_session) {
        const size_t nameBytes = (wcslen(g_sessionName) + 1) * sizeof(wchar_t);
        const size_t propsSize = sizeof(EVENT_TRACE_PROPERTIES) + nameBytes;
        std::vector<BYTE> buf(propsSize, 0);
        auto* props = (EVENT_TRACE_PROPERTIES*)buf.data();
        props->Wnode.BufferSize = (ULONG)propsSize;
        props->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
        ControlTraceW(g_session, g_sessionName, props, EVENT_TRACE_CONTROL_STOP);
        g_session = 0;
    }
    active_ = false;
    pid_ = 0;
}

void FrameCapture::Snapshot(std::vector<double>& outMs) {
    outMs.clear();
    std::vector<double> ts;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        ts = g_ts;
    }
    if (ts.size() < 2) return;
    outMs.reserve(ts.size() - 1);
    for (size_t i = 1; i < ts.size(); ++i) {
        double ms = (ts[i] - ts[i - 1]) / 10000.0;
        // Guard against clock jumps and pathological gaps.
        if (ms > 0.0 && ms < 5000.0) outMs.push_back(ms);
    }
}

FrameCapture::~FrameCapture() { Stop(); }
