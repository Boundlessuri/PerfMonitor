#pragma once
#include <string>
#include <vector>

// One sample row from uProf's report-timeseries.csv.
struct Sample {
    double ipc;
    double l3Miss;
    double l3MissPct;
    double l3Latency;
    double effFreq = 0;        // mean of per-core "Eff Freq (MHz)"
    double memBw = 0;          // Total Mem Bw (GB/s)
    double branchMiss = 0;     // Retired Branches Mispredicted (pti)
    std::vector<double> util;  // per-core utilization, index = core id
};

// Parses one uProf report-timeseries.csv into samples. Exposed so parsing can be
// exercised independently of a live collection run.
bool ParseTimeseriesCsv(const std::wstring& csvPath, std::vector<Sample>& out,
                        int& cores, std::string& diag);

// uProf's `collect` only writes report-timeseries.csv when a run finishes, so
// live plotting is achieved by running short collections back to back and
// draining each finished report. Per-core data is only available from
// `collect -A core`; `top` streams live but is limited to system aggregates.
// Overrides the AMDuProfPcm.exe path used for collection.
void SetUProfExePath(const std::wstring& path);
const std::wstring& GetUProfExePath();
int EnumUProfConfigs(std::vector<std::wstring>& out);

class UProfCollector {
public:
    // targetPid: 0 = system-wide. uProf only binds collection lifetime to the
    // process (counts stay system-wide); it cannot attribute PMCs per process.
    bool Start(int intervalMs, int roundSec, int targetPid);
    void Stop();
    bool Poll(std::vector<Sample>& out);
    bool Running() const { return proc_ != nullptr || !pendingDir_.empty(); }

    const std::wstring& LastError() const { return error_; }
    const std::wstring& OutputDir() const { return outputDir_; }
    int Cores() const { return cores_; }
    bool TargetExited() const { return targetExited_; }
    int TargetPid() const { return targetPid_; }

private:
    bool LaunchRound();
    void DrainFinishedRound(std::vector<Sample>& out);

    void* proc_ = nullptr;
    std::wstring outputDir_;
    std::wstring pendingDir_;
    std::wstring error_;
    bool stopRequested_ = false;
    bool targetExited_ = false;
    int targetPid_ = 0;
    int intervalMs_ = 544;
    int roundSec_ = 3;
    int cores_ = 6;
    unsigned roundCounter_ = 0;
    unsigned long roundStartedTick_ = 0;
    unsigned long backoffUntilTick_ = 0;
    int emptyStreak_ = 0;
};
