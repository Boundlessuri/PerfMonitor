#include "uprof.h"
#include <windows.h>
#include <shlobj.h>
#include <userenv.h>
#undef min
#undef max
#include <shlwapi.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <map>
#include <cstdarg>
#include <intrin.h>
#include <cstdio>

#pragma comment(lib, "shlwapi.lib")

static std::wstring g_uprofExe =
    L"C:\\Program Files\\AMD\\AMDuProf\\bin\\AMDuProfPcm.exe";

void SetUProfExePath(const std::wstring& path) { if (!path.empty()) g_uprofExe = path; }
const std::wstring& GetUProfExePath() { return g_uprofExe; }

// uProf mangles non-ASCII paths into OEM bytes and then cannot open them, so
// every path handed to it stays pure ASCII.
// uProf cannot open paths with non-ASCII characters, so its working directory
// must be plain ASCII. %LOCALAPPDATA% is the conventional per-user location and
// keeps the app out of system directories.
static std::wstring ExeDir();

static bool DirWritable(const std::wstring& d) {
    std::wstring probe = d + L"\\w.tmp";
    FILE* f = nullptr;
    if (_wfopen_s(&f, probe.c_str(), L"wb") != 0 || !f) return false;
    fclose(f);
    DeleteFileW(probe.c_str());
    return true;
}
static std::wstring WorkRoot() {
    static std::wstring cached;
    if (!cached.empty()) return cached;

    std::vector<std::wstring> cand;
    wchar_t buf[MAX_PATH] = { 0 };
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH) && buf[0])
        cand.push_back(std::wstring(buf) + L"\\PerfMonitor");
    if (GetEnvironmentVariableW(L"USERPROFILE", buf, MAX_PATH) && buf[0])
        cand.push_back(std::wstring(buf) + L"\\AppData\\Local\\PerfMonitor");
    if (GetEnvironmentVariableW(L"USERPROFILE", buf, MAX_PATH) && buf[0]) {
        cand.push_back(std::wstring(buf) + L"\\Desktop\\PerfMonitor");
        cand.push_back(std::wstring(buf) + L"\\PerfMonitor");
        cand.push_back(std::wstring(buf) + L"\\Downloads\\PerfMonitor");
    }

    {
        HANDLE hTok = nullptr;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hTok)) {
            wchar_t prof[MAX_PATH] = { 0 };
            DWORD psz = MAX_PATH;
            if (GetUserProfileDirectoryW(hTok, prof, &psz) && prof[0])
                cand.push_back(std::wstring(prof) + L"\\AppData\\Local\\PerfMonitor");
            CloseHandle(hTok);
        }
    }    PWSTR kf = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &kf)) && kf && kf[0]) {
        cand.push_back(std::wstring(kf) + L"\\PerfMonitor");
        CoTaskMemFree(kf);
    }
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, buf)) && buf[0])
        cand.push_back(std::wstring(buf) + L"\\PerfMonitor");
    {
        HKEY hk = nullptr;
        wchar_t reg[MAX_PATH] = { 0 };
        DWORD sz = sizeof(reg), type = 0;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders", 0, KEY_READ, &hk) == ERROR_SUCCESS) {
            if (RegQueryValueExW(hk, L"Local AppData", nullptr, &type, (LPBYTE)reg, &sz) == ERROR_SUCCESS && reg[0])
                cand.push_back(std::wstring(reg) + L"\\PerfMonitor");
            RegCloseKey(hk);
        }
    }
    cand.push_back(L"C:\\Users\\Public\\Documents\\PerfMonitor");
    cand.push_back(ExeDir() + L"\\work");
    cand.push_back(L"C:\\Users\\Public\\Documents\\PerfMonitor");
    cand.push_back(ExeDir() + L"\\work");
    wchar_t tmp[MAX_PATH] = { 0 };
    if (GetTempPathW(MAX_PATH, tmp) > 0 && tmp[0]) cand.push_back(std::wstring(tmp) + L"PerfMonitor");
    cand.push_back(L"C:\\ProgramData\\PerfMonitor");

    for (auto& c : cand) {
        CreateDirectoryW(c.c_str(), nullptr);
        if (DirWritable(c)) { cached = c; break; }
    }
    if (cached.empty()) cached = cand.back();

    // uProf cannot open non-ASCII paths: expose the work root through an ASCII junction under %TEMP%.
    {
        bool ascii = true;
        for (wchar_t ch : cached) if (ch >= 128) { ascii = false; break; }
        FILE* df = nullptr;
        if (!ascii) {
            wchar_t tmp[MAX_PATH] = { 0 };
            DWORD r = GetEnvironmentVariableW(L"TEMP", tmp, MAX_PATH);
            if (r && tmp[0]) {
                std::wstring alias = std::wstring(tmp) + L"\\PerfMonitorWork";
                if (GetFileAttributesW(alias.c_str()) == INVALID_FILE_ATTRIBUTES) {
                    wchar_t sysd[MAX_PATH] = { 0 };
                    GetSystemDirectoryW(sysd, MAX_PATH);
                    std::wstring cmd = std::wstring(sysd) + L"\\cmd.exe /c mklink /J \"" + alias + L"\" \"" + cached + L"\"";
                    STARTUPINFOW si{ sizeof(si) };
                    si.dwFlags = STARTF_USESHOWWINDOW;
                    si.wShowWindow = SW_HIDE;
                    PROCESS_INFORMATION pi{};
                    std::wstring mut(cmd);
                    BOOL ok = CreateProcessW(nullptr, mut.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, WorkRoot().c_str(), &si, &pi);
                    DWORD le = GetLastError();
                    if (ok) { WaitForSingleObject(pi.hProcess, 3000); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); }
                }
                if (GetFileAttributesW(alias.c_str()) != INVALID_FILE_ATTRIBUTES) cached = alias;
            }
        }
    }
    // If the work root still has non-ASCII characters, map it to a free drive letter
    // (DefineDosDevice, no admin needed) so uProf sees an all-ASCII path and does not
    // crash while writing the report.
    {
        bool ascii = true;
        for (wchar_t ch : cached) if (ch >= 128) { ascii = false; break; }
        if (!ascii) {
            for (wchar_t L = L'Z'; L >= L'N'; --L) {
                wchar_t dev[3] = { L, L':', 0 };
                DWORD dt = GetDriveTypeW(dev); if (dt != DRIVE_NO_ROOT_DIR && dt != DRIVE_UNKNOWN) continue;
                std::wstring tgt = L"\\??\\" + cached;
                BOOL dok = DefineDosDeviceW(DDD_RAW_TARGET_PATH, dev, tgt.c_str());
                DWORD derr = GetLastError();
                if (dok) {
                    cached = std::wstring(dev) + L"\\";
                    break;
                }
            }
        }
    }    return cached;
}
static std::wstring WorkFile(const wchar_t* name) {
    return WorkRoot() + L"\\" + name;
}

// Pulls the most relevant error line out of the newest round's captured output.
static std::string ReadUProfError() {
    std::wstring newest;
    FILETIME best{};
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(WorkFile(L"uprof_round_*.log").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return "";
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (CompareFileTime(&fd.ftLastWriteTime, &best) > 0) {
            best = fd.ftLastWriteTime;
            newest = WorkRoot() + L"\\" + fd.cFileName;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (newest.empty()) return "";

    std::ifstream f(newest);
    if (!f) return "";
    std::string line, errLine;
    while (std::getline(f, line)) {
        if (line.find("FATAL") != std::string::npos ||
            line.find("[ERROR]") != std::string::npos) {
            // Strip ANSI colour escapes that uProf emits.
            std::string clean;
            for (size_t i = 0; i < line.size(); ++i) {
                if (line[i] == 0x1B) {
                    while (i < line.size() && line[i] != 'm') ++i;
                    continue;
                }
                clean.push_back(line[i]);
            }
            errLine = clean;
        }
    }
    return errLine;
}

static void LogLine(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
    va_end(ap);

    static std::string logPath;
    if (logPath.empty()) {
        std::wstring w = WorkFile(L"app.log");
        logPath.assign(w.begin(), w.end());
    }
    FILE* fp = nullptr;
    if (fopen_s(&fp, logPath.c_str(), "a") == 0 && fp) {
        fprintf(fp, "%s\n", buf);
        fclose(fp);
    }
}

static std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::vector<std::string> SplitCsv(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    std::stringstream ss(line);
    while (std::getline(ss, cur, ',')) out.push_back(Trim(cur));
    if (!line.empty() && line.back() == ',') out.push_back("");
    return out;
}

static std::wstring ExeDir() {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    PathRemoveFileSpecW(buf);
    return buf;
}

static void CpuFamilyModel(int& fam, int& model) {
    int r[4] = { 0 };
    __cpuid(r, 1);
    int baseFam = (r[0] >> 8) & 0xF;
    int extFam = (r[0] >> 20) & 0xFF;
    fam = (baseFam == 0xF) ? (baseFam + extFam) : baseFam;
    int baseModel = (r[0] >> 4) & 0xF;
    int extModel = (r[0] >> 16) & 0xF;
    model = (fam >= 0x17) ? ((extModel << 4) | baseModel) : baseModel;
}

// Picks the uProf metric config that matches THIS CPU: an exact model match if
// present, otherwise the most complete config of the same family with its
// model window widened. Falls back to the shipped Zen2 config.
static bool ReadConfRange(const std::wstring& path, int& fam, int& lo, int& hi) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return false;
    char buf[4096]; size_t got = fread(buf, 1, sizeof(buf) - 1, f); fclose(f); buf[got] = 0;
    std::string h(buf, got);
    auto attr = [&](const char* key) -> int {
        size_t p = h.find(std::string(key) + "="); if (p == std::string::npos) return -1;
        size_t q1 = h.find('"', p); if (q1 == std::string::npos) return -1;
        size_t q2 = h.find('"', q1 + 1); if (q2 == std::string::npos) return -1;
        return (int)strtol(h.substr(q1 + 1, q2 - q1 - 1).c_str(), nullptr, 16);
    };
    fam = attr("family"); lo = attr("modellow"); hi = attr("modelhigh");
    return fam >= 0 && lo >= 0 && hi >= 0;
}

// Pick the uProf config whose family/model range contains this CPU. If no range
// matches, widen the nearest same-family range below the model. Never apply a
// different family's config.
int EnumUProfConfigs(std::vector<std::wstring>& out) {
    out.clear();
    std::wstring cfgDir = L"C:\\Program Files\\AMD\\AMDuProf\\bin\\Data\\Config";
    {
        std::wstring exe = GetUProfExePath();
        size_t sl = exe.find_last_of(L"\\/");
        if (sl != std::wstring::npos) {
            std::wstring cand = exe.substr(0, sl) + L"\\Data\\Config";
            if (GetFileAttributesW(cand.c_str()) != INVALID_FILE_ATTRIBUTES) cfgDir = cand;
            else { std::wstring up = exe.substr(0, sl); size_t s2 = up.find_last_of(L"\\/"); if (s2 != std::wstring::npos) { cand = up.substr(0, s2) + L"\\Data\\Config"; if (GetFileAttributesW(cand.c_str()) != INVALID_FILE_ATTRIBUTES) cfgDir = cand; } }
        }
    }
    int fam = 0, model = 0; CpuFamilyModel(fam, model);
    wchar_t pat[400]; swprintf_s(pat, L"%s\\0x%x_0x*.conf", cfgDir.c_str(), fam);
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) out.push_back(cfgDir + L"\\" + fd.cFileName); } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return (int)out.size();
}

static bool StageConfig(std::wstring& outConf, std::wstring& err) {
    int fam = 0, model = 0;
    CpuFamilyModel(fam, model);
    wchar_t name[64];
    swprintf_s(name, L"uprof_auto_%x_%x.conf", fam, model);
    std::wstring dst = WorkFile(name);
    { wchar_t ad[MAX_PATH] = { 0 }; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH); FILE* of = nullptr; if (_wfopen_s(&of, (std::wstring(ad) + L"\\PerfMonitor\\uprof_conf.txt").c_str(), L"r, ccs=UTF-8") == 0 && of) { wchar_t line[512] = { 0 }; fgetws(line, 512, of); fclose(of); std::wstring op = line; while (!op.empty() && (op.back() == L'\n' || op.back() == L'\r')) op.pop_back(); if (!op.empty() && GetFileAttributesW(op.c_str()) != INVALID_FILE_ATTRIBUTES) { { FILE* fi = nullptr; if (_wfopen_s(&fi, op.c_str(), L"rb") == 0 && fi) { fseek(fi, 0, SEEK_END); long sz = ftell(fi); fseek(fi, 0, SEEK_SET); std::string cs((size_t)sz, '\0'); fread(&cs[0], 1, (size_t)sz, fi); fclose(fi); auto repl = [&](const char* key, const char* val) { size_t pp = cs.find(std::string(key) + "="); if (pp == std::string::npos) return; size_t q1 = cs.find('"', pp), q2 = cs.find('"', q1 + 1); if (q1 != std::string::npos && q2 != std::string::npos) cs.replace(q1 + 1, q2 - q1 - 1, val); }; repl("modellow", "00"); repl("modelhigh", "ff"); FILE* fo = nullptr; if (_wfopen_s(&fo, dst.c_str(), L"wb") == 0 && fo) { fwrite(cs.data(), 1, cs.size(), fo); fclose(fo); } if (GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES) { outConf = dst; return true; } } } } } }
    static int cFam = -1, cModel = -1; static std::wstring cOut;
    if (fam == cFam && model == cModel && !cOut.empty() && GetFileAttributesW(cOut.c_str()) != INVALID_FILE_ATTRIBUTES) { outConf = cOut; return true; }

    std::wstring cfgDir = L"C:\\Program Files\\AMD\\AMDuProf\\bin\\Data\\Config";
    {
        std::wstring exe = GetUProfExePath();
        size_t sl = exe.find_last_of(L"\\/");
        if (sl != std::wstring::npos) {
            std::wstring dir = exe.substr(0, sl);
            std::wstring cand = dir + L"\\Data\\Config";
            if (GetFileAttributesW(cand.c_str()) != INVALID_FILE_ATTRIBUTES) cfgDir = cand;
            else {
                size_t s2 = dir.find_last_of(L"\\/");
                if (s2 != std::wstring::npos) { cand = dir.substr(0, s2) + L"\\Data\\Config"; if (GetFileAttributesW(cand.c_str()) != INVALID_FILE_ATTRIBUTES) cfgDir = cand; }
            }
        }
    }
    wchar_t pat[400]; swprintf_s(pat, L"%s\\0x%x_0x*.conf", cfgDir.c_str(), fam);
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
    std::wstring exactMatch, nearMatch; int nearHi = -1;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::wstring p = cfgDir + L"\\" + fd.cFileName;
            int cf = -1, cl = -1, ch = -1;
            if (!ReadConfRange(p, cf, cl, ch)) continue;
            if (cf != fam) continue;
            if (model >= cl && model <= ch) { exactMatch = p; break; }
            if (ch < model && ch > nearHi) { nearHi = ch; nearMatch = p; }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    auto stageCopy = [&](const std::wstring& src, bool widen) -> bool {
        FILE* f = nullptr; if (_wfopen_s(&f, src.c_str(), L"rb") != 0 || !f) return false;
        fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
        std::string s((size_t)sz, '\0'); fread(&s[0], 1, (size_t)sz, f); fclose(f);
        if (widen) {
            auto repl = [&](const char* key, const char* val) {
                size_t p = s.find(std::string(key) + "="); if (p == std::string::npos) return;
                size_t q1 = s.find('"', p), q2 = s.find('"', q1 + 1);
                if (q1 != std::string::npos && q2 != std::string::npos) s.replace(q1 + 1, q2 - q1 - 1, val);
            };
            repl("modellow", "00"); repl("modelhigh", "ff");
        }
        FILE* g = nullptr; if (_wfopen_s(&g, dst.c_str(), L"wb") == 0 && g) { fwrite(s.data(), 1, s.size(), g); fclose(g); }
        return GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES;
    };
    if (!exactMatch.empty() && stageCopy(exactMatch, false)) { cFam = fam; cModel = model; cOut = dst; outConf = dst; return true; }
    if (!nearMatch.empty() && stageCopy(nearMatch, true)) { cFam = fam; cModel = model; cOut = dst; outConf = dst; return true; }
    if (fam == 0x17) {
        std::wstring src = ExeDir() + L"\\res\\uprof_zen2_0x71.conf";
        if (GetFileAttributesW(src.c_str()) != INVALID_FILE_ATTRIBUTES) {
            if (CopyFileW(src.c_str(), dst.c_str(), FALSE) || GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES) { cFam = fam; cModel = model; cOut = dst; outConf = dst; return true; }
        }
    }
    { wchar_t dbg[700]; swprintf_s(dbg, L"找不到适用于 family %x model %x 的 uProf 配置（%s）", fam, model, cfgDir.c_str()); err = dbg; }
    return false;
}

// uProf emits a preamble, then a LEVEL row naming the aggregation blocks
// ("Core-0".."Core-5", "System (Aggregated)"), then a METRIC row naming columns.
// Metric names repeat once per block, so columns are resolved as
// [block start, next block start) ranges. L3 metrics exist only in the system
// block (L3 is CCX-granular); IPC and utilization are per-core only.
bool ParseTimeseriesCsv(const std::wstring& csvPath, std::vector<Sample>& out,
                        int& cores, std::string& diag) {
    out.clear();
    diag.clear();

    std::ifstream f(csvPath);
    if (!f) { diag = "cannot open csv"; return false; }

    std::vector<std::string> lines;
    std::string line;
    while (std::getline(f, line)) lines.push_back(line);
    if (lines.empty()) { diag = "empty csv"; return false; }

    // uProf labels the per-core blocks "Core-N" when -c selects cores, and
    // "cpu:N" when only -A core is used. Both layouts are accepted.
    int levelRow = -1;
    for (size_t i = 0; i < lines.size(); ++i) {
        bool hasCore = lines[i].find("Core-0") != std::string::npos ||
                       lines[i].find("cpu:0") != std::string::npos;
        if (hasCore && lines[i].find("System (Aggregated)") != std::string::npos) {
            levelRow = (int)i;
            break;
        }
    }
    if (levelRow < 0) { diag = "no level row"; return false; }

    auto level = SplitCsv(lines[levelRow]);
    std::vector<std::pair<std::string, int>> blocks;
    for (size_t i = 0; i < level.size(); ++i)
        if (!level[i].empty()) blocks.push_back({ level[i], (int)i });
    if (blocks.empty()) { diag = "no blocks"; return false; }

    int metricRow = -1;
    for (size_t i = levelRow + 1; i < lines.size(); ++i) {
        if (lines[i].find("IPC (Sys + User)") != std::string::npos) {
            metricRow = (int)i;
            break;
        }
    }
    if (metricRow < 0) { diag = "no metric row"; return false; }

    auto metric = SplitCsv(lines[metricRow]);

    auto blockEnd = [&](size_t bi) -> int {
        return (bi + 1 < blocks.size()) ? blocks[bi + 1].second : (int)metric.size();
    };
    auto findIn = [&](int s, int e, const char* name) -> int {
        for (int i = s; i < e && i < (int)metric.size(); ++i)
            if (metric[i] == name) return i;
        return -1;
    };

    int sysStart = -1, sysEnd = -1;
    std::map<int, std::pair<int, int>> coreRanges;
    for (size_t bi = 0; bi < blocks.size(); ++bi) {
        const std::string& nm = blocks[bi].first;
        int s = blocks[bi].second, e = blockEnd(bi);
        if (nm.rfind("System", 0) == 0) {
            if (sysStart < 0) { sysStart = s; sysEnd = e; }
        } else if (nm.rfind("Core-", 0) == 0) {
            try { coreRanges[std::stoi(nm.substr(5))] = { s, e }; } catch (...) {}
        } else if (nm.rfind("cpu:", 0) == 0) {
            try { coreRanges[std::stoi(nm.substr(4))] = { s, e }; } catch (...) {}
        }
    }
    if (sysStart < 0) { diag = "no system block"; return false; }
    if (coreRanges.empty()) { diag = "no core blocks"; return false; }

    int cL3M = findIn(sysStart, sysEnd, "L3 Miss");
    int cL3P = findIn(sysStart, sysEnd, "L3 Miss %");
    int cL3L = findIn(sysStart, sysEnd, "Ave L3 Miss Latency");
    if (cL3L < 0) cL3L = findIn(sysStart, sysEnd, "Ave L3 Miss Latency (ns)");
    if (cL3L < 0) { for (int i = sysStart; i < sysEnd; ++i) if (metric[i].rfind("Ave L3 Miss Latency", 0) == 0) { cL3L = i; break; } }
    int cMemBw = -1; for (int i = 0; i < (int)metric.size(); ++i) if (metric[i] == "Total Mem Bw (GB/s)") { cMemBw = i; break; }

    std::map<int, int> coreUtilCol, coreIpcCol, coreFreqCol, coreBrCol;
    for (auto& kv : coreRanges) {
        int cu = findIn(kv.second.first, kv.second.second, "Utilization (%)");
        int ci = findIn(kv.second.first, kv.second.second, "IPC (Sys + User)");
        int cf = findIn(kv.second.first, kv.second.second, "Eff Freq (MHz)");
        int cb = findIn(kv.second.first, kv.second.second, "Retired Branches Mispredicted (pti)");
        if (cu >= 0) coreUtilCol[kv.first] = cu;
        if (ci >= 0) coreIpcCol[kv.first] = ci;
        if (cf >= 0) coreFreqCol[kv.first] = cf;
        if (cb >= 0) coreBrCol[kv.first] = cb;
    }
    if (coreUtilCol.empty()) { diag = "no utilization columns"; return false; }
    if ((int)coreUtilCol.size() > cores) cores = (int)coreUtilCol.size();

    char dbg[256];
    sprintf_s(dbg, "level=%d metric=%d sys=[%d,%d) cores=%zu l3=[%d,%d,%d]",
              levelRow, metricRow, sysStart, sysEnd, coreUtilCol.size(), cL3M, cL3P, cL3L);
    diag = dbg;

    // uProf marks a metric with no data as "-". A trailing sample whose window
    // was cut short reads as "-"/0 and must not be plotted, otherwise the curve
    // drops to zero at the end of every round.
    auto cellValid = [](const std::vector<std::string>& v, int idx) -> bool {
        if (idx < 0 || idx >= (int)v.size()) return false;
        if (v[idx].empty()) return false;
        try {
            double parsed = std::stod(v[idx]);
            return parsed == parsed && parsed < 1e300 && parsed > -1e300;
        } catch (...) { return false; }
    };
    auto num = [](const std::vector<std::string>& v, int idx) -> double {
        if (idx < 0 || idx >= (int)v.size()) return 0.0;
        try { return std::stod(v[idx]); } catch (...) { return 0.0; }
    };

    for (size_t i = metricRow + 1; i < lines.size(); ++i) {
        if (lines[i].empty()) continue;
        auto v = SplitCsv(lines[i]);
        if (v.empty() || v[0].empty()) continue;
        bool numeric = std::all_of(v[0].begin(), v[0].end(), [](char c) {
            return isdigit((unsigned char)c) || c == '.' || c == '-';
        });
        if (!numeric) continue;

        // Truncated rows (fewer fields than the header) carry no usable data.
        if (v.size() < metric.size()) continue;
        // A sample is only trustworthy when its key metrics are real numbers.
        bool anyIpc = false;
        for (auto& kv : coreIpcCol) if (cellValid(v, kv.second)) { anyIpc = true; break; }
        if (!anyIpc) continue;

        Sample s{};
        s.l3Miss = num(v, cL3M);
        s.l3MissPct = num(v, cL3P);
        s.l3Latency = num(v, cL3L);
        s.util.assign(cores, 0.0);

        double ipcSum = 0.0;
        int ipcCount = 0;
        for (auto& kv : coreIpcCol) {
            if (!cellValid(v, kv.second)) continue;
            ipcSum += num(v, kv.second);
            ++ipcCount;
        }
        for (auto& kv : coreUtilCol)
            if (kv.first < (int)s.util.size()) s.util[kv.first] = num(v, kv.second);

        s.ipc = ipcCount ? ipcSum / ipcCount : 0.0;

        double freqSum = 0.0; int freqCount = 0;
        for (auto& kv : coreFreqCol) {
            if (cellValid(v, kv.second)) { freqSum += num(v, kv.second); ++freqCount; }
        }
        s.effFreq = freqCount ? freqSum / freqCount : 0.0;
        s.memBw = cMemBw >= 0 ? num(v, cMemBw) : 0.0;
        { double brSum = 0; int brCount = 0; for (auto& kv : coreBrCol) if (cellValid(v, kv.second)) { brSum += num(v, kv.second); ++brCount; } s.branchMiss = brCount ? brSum / brCount : 0.0; }

        // Belt-and-braces: an all-zero row is a dropped sample, never real data.
        bool allZero = (s.ipc == 0.0 && s.l3MissPct == 0.0 && s.l3Miss == 0.0);
        for (double u : s.util) if (u != 0.0) { allZero = false; break; }
        if (allZero) continue;

        out.push_back(s);
    }
    return !out.empty();
}

bool UProfCollector::LaunchRound() {
    pendingDir_.clear();

    std::wstring conf;
    if (!StageConfig(conf, error_)) return false;

    wchar_t name[200];
    swprintf_s(name, L"%s\\round_%u", outputDir_.c_str(), ++roundCounter_);
    std::wstring dir = name;
    // uProf mangles non-ASCII absolute paths, so hand it RELATIVE ASCII names and
    // set its working directory to the (possibly non-ASCII) work root instead.
    std::wstring relBase = outputDir_;
    {
        std::wstring wr = WorkRoot();
        if (relBase.size() > wr.size() && relBase.compare(0, wr.size(), wr) == 0 && (relBase[wr.size()] == L'\\' || relBase[wr.size()] == L'/'))
            relBase = relBase.substr(wr.size() + 1);
    }
    std::wstring rel = relBase + L"\\round_" + std::to_wstring(roundCounter_);
    const wchar_t* confName = wcsrchr(conf.c_str(), L'\\'); confName = confName ? confName + 1 : conf.c_str();

    // -A core yields the per-core blocks; -c must NOT be combined with -p
    // (uProf rejects "--pid with -c"), and -A core alone already reports every
    // core, so -c is omitted. -r reclaims PMCs held by a competing client.
    // -p only ties the collection lifetime to that process; counts stay
    // system-wide because the driver cannot attribute PMCs per process.
    wchar_t cmd[1300];
    if (targetPid_ > 0) {
        swprintf_s(cmd,
            L"\"%s\" -i \"%s\" -A core -d %d -I %d -r -p %d -O \"%s\"",
            g_uprofExe.c_str(), confName, roundSec_, intervalMs_, targetPid_, rel.c_str());
    } else {
        swprintf_s(cmd,
            L"\"%s\" -i \"%s\" -A core -d %d -I %d -r -O \"%s\"",
            g_uprofExe.c_str(), confName, roundSec_, intervalMs_, rel.c_str());
    }

    // uProf explains failures only on stderr; keep it so the UI can report the
    // real cause instead of a generic "no data". One file per round, because a
    // shared file would be truncated by the next round before the failing
    // round's message could be read.
    wchar_t logName[220];
    swprintf_s(logName, L"%s\\uprof_round_%u.log", WorkRoot().c_str(), roundCounter_);
    std::wstring logPath = logName;
    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
    HANDLE hLog = CreateFileW(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                              &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hLog;
    si.hStdError = hLog;
    si.hStdInput = nullptr;

    // uProf writes its own temp/debug files under %TEMP%; give it a writable temp
    // inside the work root (the only place this process is allowed to write).
    std::vector<wchar_t> envblk;
    {
        std::wstring tdir = WorkRoot() + L"\\tmp";
        CreateDirectoryW(tdir.c_str(), nullptr);
        LPWCH es = GetEnvironmentStringsW();
        if (es) {
            for (LPWCH p = es; *p; p += wcslen(p) + 1) {
                std::wstring s(p);
                if (s.compare(0, 5, L"TEMP=") == 0) continue;
                if (s.compare(0, 4, L"TMP=") == 0) continue;
                envblk.insert(envblk.end(), s.begin(), s.end());
                envblk.push_back(0);
            }
            FreeEnvironmentStringsW(es);
        }
        std::wstring ea = L"TEMP=" + tdir, eb = L"TMP=" + tdir;
        envblk.insert(envblk.end(), ea.begin(), ea.end()); envblk.push_back(0);
        envblk.insert(envblk.end(), eb.begin(), eb.end()); envblk.push_back(0);
        envblk.push_back(0);
    }
    PROCESS_INFORMATION pi{};
    std::wstring mut(cmd);
    BOOL ok = CreateProcessW(nullptr, mut.data(), nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, envblk.data(), WorkRoot().c_str(), &si, &pi);
    if (hLog != INVALID_HANDLE_VALUE && hLog) CloseHandle(hLog);
    if (!ok) {
        error_ = L"Cannot launch AMDuProfPcm.exe (err " +
                 std::to_wstring(GetLastError()) + L")";
        LogLine("launch failed err=%lu", GetLastError());
        return false;
    }
    CloseHandle(pi.hThread);
    if (proc_) CloseHandle((HANDLE)proc_);
    proc_ = pi.hProcess;
    pendingDir_ = dir;
    roundStartedTick_ = GetTickCount();
    return true;
}

bool UProfCollector::Start(int intervalMs, int roundSec, int targetPid) {
    error_.clear();
    stopRequested_ = false;
    targetExited_ = false;
    targetPid_ = targetPid;
    intervalMs_ = intervalMs;
    roundSec_ = roundSec;
    roundCounter_ = 0;
    backoffUntilTick_ = 0;

    WorkRoot();

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t name[200];
    swprintf_s(name, L"%s\\session_%04d%02d%02d_%02d%02d%02d", WorkRoot().c_str(),
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    outputDir_ = name;
    CreateDirectoryW(outputDir_.c_str(), nullptr);
    LogLine("start interval=%d round=%d pid=%d dir=%ls", intervalMs, roundSec, targetPid, outputDir_.c_str());

    return LaunchRound();
}

void UProfCollector::Stop() {
    stopRequested_ = true;

    // Let the running round finish on its own: uProf holds the PMU driver and
    // releases it cleanly on exit. Terminating mid-round is what leaves the
    // driver busy and makes the next run report "no report".
    if (proc_) {
        HANDLE hp = (HANDLE)proc_;
        // Bounded so the UI cannot look hung; a round normally exits within
        // its configured duration.
        DWORD waitMs = 2000;
        if (WaitForSingleObject(hp, waitMs) != WAIT_OBJECT_0) {
            LogLine("stop: round did not finish in %lu ms, terminating", waitMs);
            TerminateProcess(hp, 0);
            WaitForSingleObject(hp, 3000);
        }
        CloseHandle(hp);
        proc_ = nullptr;
    }
    pendingDir_.clear();
}

void UProfCollector::DrainFinishedRound(std::vector<Sample>& out) {
    out.clear();
    if (pendingDir_.empty()) return;

    // FindFirstFileW only accepts wildcards in the final path component, so the
    // timestamped subdirectory uProf creates is enumerated explicitly.
    WIN32_FIND_DATAW fd;
    std::wstring csvPath;
    HANDLE h = FindFirstFileW((pendingDir_ + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (fd.cFileName[0] == L'.') continue;
            std::wstring cand = pendingDir_ + L"\\" + fd.cFileName + L"\\report-timeseries.csv";
            if (GetFileAttributesW(cand.c_str()) != INVALID_FILE_ATTRIBUTES) {
                csvPath = cand;
                break;
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (csvPath.empty()) {
        std::string why = ReadUProfError();
        if (!why.empty()) {
            std::wstring w(why.begin(), why.end());
            error_ = w;
        } else {
            error_ = L"uProf produced no report (another collector may hold the PMU driver)";
        }
        LogLine("drain: no csv under %ls | %s", pendingDir_.c_str(), why.c_str());
        return;
    }

    std::string diag;
    if (!ParseTimeseriesCsv(csvPath, out, cores_, diag))
        LogLine("drain: parse failed (%s)", diag.c_str());
    else
        LogLine("drain: %zu samples (%s)", out.size(), diag.c_str());
}

bool UProfCollector::Poll(std::vector<Sample>& out) {
    out.clear();
    if (stopRequested_) return false;

    if (proc_) {
        DWORD w = WaitForSingleObject((HANDLE)proc_, 0);
        if (w != WAIT_OBJECT_0) return false;
        CloseHandle((HANDLE)proc_);
        proc_ = nullptr;
    }

    if (pendingDir_.empty()) return false;

    DrainFinishedRound(out);
    pendingDir_.clear();

    // Stop chaining once the monitored process is gone; continuing would record
    // data that has nothing to do with the game session.
    if (targetPid_ > 0) {
        HANDLE hp = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                                FALSE, (DWORD)targetPid_);
        if (!hp) {
            targetExited_ = true;
        } else {
            if (WaitForSingleObject(hp, 0) == WAIT_OBJECT_0) targetExited_ = true;
            CloseHandle(hp);
        }
        if (targetExited_) {
            LogLine("poll: target pid %d exited, stopping", targetPid_);
            stopRequested_ = true;
            return !out.empty();
        }
    }

    // A round that exits well before its configured duration means uProf could
    // not acquire the PMU collector (typically another client holds it). Back
    // off instead of respawning in a tight loop, and on the first miss drop the
    // -p binding: if the target process is in a state uProf cannot attach to,
    // the round is lost even though system-wide counters would have worked.
    ULONGLONG elapsed = GetTickCount() - roundStartedTick_;
    if (out.empty()) {
        ++emptyStreak_;
        if (emptyStreak_ == 1 && targetPid_ > 0) {
            targetPid_ = 0;
            LogLine("poll: empty round, retrying without -p (target binding dropped)");
        }
        if (elapsed < (ULONGLONG)roundSec_ * 500) {
            backoffUntilTick_ = GetTickCount() + 1500;
            LogLine("poll: round ended early (%llu ms), backing off", elapsed);
        }
    } else {
        emptyStreak_ = 0;
        error_.clear();
    }

    if (GetTickCount() >= backoffUntilTick_) LaunchRound();
    return !out.empty();
}