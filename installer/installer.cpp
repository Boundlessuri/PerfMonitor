#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <string>
#include <cstdio>

#define IDR_EXE 101
#define IDR_CONF 102
#define IDR_SYS 103
#define IDR_DLL 104

static bool ExtractRes(int id, const std::wstring& outPath) {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r) return false;
    DWORD sz = SizeofResource(nullptr, r);
    HGLOBAL g = LoadResource(nullptr, r);
    void* p = g ? LockResource(g) : nullptr;
    if (!p) return false;
    HANDLE h = CreateFileW(outPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0; WriteFile(h, p, sz, &wr, nullptr); CloseHandle(h);
    return wr == sz;
}

static void MakeShortcut(const std::wstring& lnk, const std::wstring& target, const std::wstring& workdir) {
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&sl))) return;
    sl->SetPath(target.c_str());
    sl->SetWorkingDirectory(workdir.c_str());
    sl->SetDescription(L"男娘绒布球生命体征检测器");
    IPersistFile* pf = nullptr;
    if (SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf))) {
        pf->Save(lnk.c_str(), TRUE);
        pf->Release();
    }
    sl->Release();
}

// Install + start the bundled kernel driver (inpoutx64) so the app can map MMCONFIG/SMN.
static bool InstallKernelDriver(std::wstring& msg) {
    wchar_t sys[MAX_PATH] = { 0 }; GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring drvPath = std::wstring(sys) + L"\\drivers\\inpoutx64.sys";
    bool wrote = ExtractRes(IDR_SYS, drvPath);
    if (!wrote) {
        // maybe already there & locked by a running driver instance
        if (GetFileAttributesW(drvPath.c_str()) == INVALID_FILE_ATTRIBUTES) { msg = L"无法写入 inpoutx64.sys"; return false; }
    }
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
    if (!scm) { msg = L"无法打开服务管理器（需要管理员权限）"; return false; }
    SC_HANDLE svc = CreateServiceW(scm, L"inpoutx64", L"inpoutx64", SERVICE_ALL_ACCESS, SERVICE_KERNEL_DRIVER,
                                   SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, L"System32\\Drivers\\inpoutx64.sys",
                                   nullptr, nullptr, nullptr, nullptr, nullptr);
    bool created = (svc != nullptr);
    if (!svc) svc = OpenServiceW(scm, L"inpoutx64", SERVICE_ALL_ACCESS);
    bool ok = false;
    if (svc) {
        if (StartServiceW(svc, 0, nullptr)) ok = true;
        else if (GetLastError() == ERROR_SERVICE_ALREADY_RUNNING) ok = true;
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    if (!ok) msg = L"驱动服务启动失败";
    if (ok) { HKEY hk = nullptr; if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\PerfMonitor", 0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) == ERROR_SUCCESS) { DWORD dv = created ? 1 : 0; RegSetValueExW(hk, L"DriverCreated", 0, REG_DWORD, (const BYTE*)&dv, sizeof(dv)); RegCloseKey(hk); } }
    return ok;
}

static void RemoveKernelDriver() {
    { HKEY hk = nullptr; DWORD dv = 0, sz = sizeof(dv), ty = 0; bool own = false; if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\PerfMonitor", 0, KEY_READ, &hk) == ERROR_SUCCESS) { if (RegQueryValueExW(hk, L"DriverCreated", nullptr, &ty, (LPBYTE)&dv, &sz) == ERROR_SUCCESS && ty == REG_DWORD && dv == 1) own = true; RegCloseKey(hk); } if (!own) return; }
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
    if (!scm) return;
    SC_HANDLE svc = OpenServiceW(scm, L"inpoutx64", SERVICE_ALL_ACCESS);
    if (svc) {
        SERVICE_STATUS st;
        ControlService(svc, SERVICE_CONTROL_STOP, &st);
        DeleteService(svc);
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    wchar_t sys[MAX_PATH] = { 0 }; GetSystemDirectoryW(sys, MAX_PATH);
    DeleteFileW((std::wstring(sys) + L"\\drivers\\inpoutx64.sys").c_str());
}

static bool DoInstall(bool silent, std::wstring& outExe, std::wstring& drvMsg) {
    wchar_t ad[MAX_PATH] = { 0 }; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH);
    if (!ad[0]) return false;
    std::wstring base = std::wstring(ad) + L"\\Programs";
    std::wstring dir = base + L"\\男娘绒布球生命体征检测器";
    CreateDirectoryW(base.c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring resdir = dir + L"\\res";
    CreateDirectoryW(resdir.c_str(), nullptr);

    std::wstring exePath = dir + L"\\男娘绒布球生命体征检测器.exe";
    std::wstring confPath = resdir + L"\\uprof_zen2_0x71.conf";
    std::wstring dllPath = dir + L"\\inpoutx64.dll";
    if (!ExtractRes(IDR_EXE, exePath)) return false;
    ExtractRes(IDR_CONF, confPath);
    ExtractRes(IDR_DLL, dllPath);

    InstallKernelDriver(drvMsg);

    wchar_t desktop[MAX_PATH] = { 0 }, programs[MAX_PATH] = { 0 };
    SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop);
    SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, programs);
    MakeShortcut(std::wstring(desktop) + L"\\男娘绒布球生命体征检测器.lnk", exePath, dir);
    MakeShortcut(std::wstring(programs) + L"\\男娘绒布球生命体征检测器.lnk", exePath, dir);

    HKEY hk = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PerfMonitor", 0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) == ERROR_SUCCESS) {
        wchar_t me[MAX_PATH] = { 0 }; GetModuleFileNameW(nullptr, me, MAX_PATH);
        std::wstring un = std::wstring(L"\"") + me + L"\" /uninstall";
        std::wstring disp = L"男娘绒布球生命体征检测器";
        RegSetValueExW(hk, L"DisplayName", 0, REG_SZ, (const BYTE*)disp.c_str(), (DWORD)((disp.size() + 1) * sizeof(wchar_t)));
        std::wstring ver = L"1.0";
        RegSetValueExW(hk, L"DisplayVersion", 0, REG_SZ, (const BYTE*)ver.c_str(), (DWORD)((ver.size() + 1) * sizeof(wchar_t)));
        RegSetValueExW(hk, L"InstallLocation", 0, REG_SZ, (const BYTE*)dir.c_str(), (DWORD)((dir.size() + 1) * sizeof(wchar_t)));
        RegSetValueExW(hk, L"UninstallString", 0, REG_SZ, (const BYTE*)un.c_str(), (DWORD)((un.size() + 1) * sizeof(wchar_t)));
        RegSetValueExW(hk, L"DisplayIcon", 0, REG_SZ, (const BYTE*)exePath.c_str(), (DWORD)((exePath.size() + 1) * sizeof(wchar_t)));
        DWORD one = 1; RegSetValueExW(hk, L"NoModify", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));
        RegCloseKey(hk);
    }
    outExe = exePath;
    return true;
}

static bool DoUninstall() {
    wchar_t ad[MAX_PATH] = { 0 }; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH);
    std::wstring dir = std::wstring(ad) + L"\\Programs\\男娘绒布球生命体征检测器";
    wchar_t desktop[MAX_PATH] = { 0 }, programs[MAX_PATH] = { 0 };
    SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop);
    SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, programs);
    DeleteFileW((std::wstring(desktop) + L"\\男娘绒布球生命体征检测器.lnk").c_str());
    DeleteFileW((std::wstring(programs) + L"\\男娘绒布球生命体征检测器.lnk").c_str());
    DeleteFileW((dir + L"\\男娘绒布球生命体征检测器.exe").c_str());
    DeleteFileW((dir + L"\\inpoutx64.dll").c_str());
    DeleteFileW((dir + L"\\res\\uprof_zen2_0x71.conf").c_str());
    RemoveDirectoryW((dir + L"\\res").c_str());
    RemoveDirectoryW(dir.c_str());
    RemoveKernelDriver();
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PerfMonitor");
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\PerfMonitor");
    return true;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR lpCmdLine, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool silent = lpCmdLine && wcsstr(lpCmdLine, L"/S");
    bool uninstall = lpCmdLine && wcsstr(lpCmdLine, L"/uninstall");
    if (uninstall) {
        DoUninstall();
        if (!silent) MessageBoxW(nullptr, L"男娘绒布球生命体征检测器 已卸载（含内核驱动服务）。", L"男娘绒布球生命体征检测器", MB_ICONINFORMATION);
        return 0;
    }
    std::wstring exePath, drvMsg;
    if (!DoInstall(silent, exePath, drvMsg)) {
        MessageBoxW(nullptr, L"安装失败：无法写入安装目录。", L"男娘绒布球生命体征检测器 Setup", MB_ICONERROR);
        return 1;
    }
    if (!silent) {
        std::wstring body = L"男娘绒布球生命体征检测器 安装完成！\n\n已创建桌面与开始菜单快捷方式。";
        if (!drvMsg.empty()) body += L"\n\n注意：硬件传感器内核驱动未就绪：" + drvMsg + L"\n（温度/电压将显示不可用）";
        body += L"\n\n是否现在启动 男娘绒布球生命体征检测器？";
        int r = MessageBoxW(nullptr, body.c_str(), L"男娘绒布球生命体征检测器 Setup", MB_YESNO | MB_ICONINFORMATION);
        if (r == IDYES) ShellExecuteW(nullptr, L"open", exePath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    return 0;
}
