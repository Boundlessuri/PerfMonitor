#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <string>
#include <cstdio>

#define IDR_EXE 101
#define IDR_CONF 102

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
    sl->SetDescription(L"PerfMonitor 性能监视器");
    IPersistFile* pf = nullptr;
    if (SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf))) {
        pf->Save(lnk.c_str(), TRUE);
        pf->Release();
    }
    sl->Release();
}

static std::wstring RegStr(HKEY k, const wchar_t* name) {
    wchar_t buf[MAX_PATH] = { 0 }; DWORD sz = sizeof(buf), type = 0;
    if (RegQueryValueExW(k, name, nullptr, &type, (LPBYTE)buf, &sz) == ERROR_SUCCESS && type == REG_SZ) return buf;
    return L"";
}

static bool DoInstall(bool silent, std::wstring& outExe) {
    wchar_t ad[MAX_PATH] = { 0 }; GetEnvironmentVariableW(L"LOCALAPPDATA", ad, MAX_PATH);
    if (!ad[0]) return false;
    std::wstring base = std::wstring(ad) + L"\\Programs";
    std::wstring dir = base + L"\\PerfMonitor";
    CreateDirectoryW(base.c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring resdir = dir + L"\\res";
    CreateDirectoryW(resdir.c_str(), nullptr);

    std::wstring exePath = dir + L"\\PerfMonitor.exe";
    std::wstring confPath = resdir + L"\\uprof_zen2_0x71.conf";
    if (!ExtractRes(IDR_EXE, exePath)) return false;
    if (!ExtractRes(IDR_CONF, confPath)) return false;

    wchar_t desktop[MAX_PATH] = { 0 }, programs[MAX_PATH] = { 0 };
    SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop);
    SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, programs);
    std::wstring lnkDesktop = std::wstring(desktop) + L"\\PerfMonitor.lnk";
    std::wstring lnkMenu = std::wstring(programs) + L"\\PerfMonitor.lnk";
    MakeShortcut(lnkDesktop, exePath, dir);
    MakeShortcut(lnkMenu, exePath, dir);

    // uninstall registration (HKCU)
    HKEY hk = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PerfMonitor", 0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) == ERROR_SUCCESS) {
        wchar_t me[MAX_PATH] = { 0 }; GetModuleFileNameW(nullptr, me, MAX_PATH);
        std::wstring un = std::wstring(L"\"") + me + L"\" /uninstall";
        std::wstring disp = L"PerfMonitor 性能监视器";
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
    std::wstring dir = std::wstring(ad) + L"\\Programs\\PerfMonitor";
    wchar_t desktop[MAX_PATH] = { 0 }, programs[MAX_PATH] = { 0 };
    SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop);
    SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, programs);
    DeleteFileW((std::wstring(desktop) + L"\\PerfMonitor.lnk").c_str());
    DeleteFileW((std::wstring(programs) + L"\\PerfMonitor.lnk").c_str());
    DeleteFileW((dir + L"\\PerfMonitor.exe").c_str());
    DeleteFileW((dir + L"\\res\\uprof_zen2_0x71.conf").c_str());
    RemoveDirectoryW((dir + L"\\res").c_str());
    RemoveDirectoryW(dir.c_str());
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PerfMonitor");
    return true;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR lpCmdLine, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool silent = lpCmdLine && wcsstr(lpCmdLine, L"/S");
    bool uninstall = lpCmdLine && wcsstr(lpCmdLine, L"/uninstall");
    if (uninstall) {
        DoUninstall();
        if (!silent) MessageBoxW(nullptr, L"PerfMonitor 已卸载。", L"PerfMonitor", MB_ICONINFORMATION);
        return 0;
    }
    std::wstring exePath;
    if (!DoInstall(silent, exePath)) {
        MessageBoxW(nullptr, L"安装失败：无法写入安装目录。", L"PerfMonitor Setup", MB_ICONERROR);
        return 1;
    }
    if (!silent) {
        int r = MessageBoxW(nullptr, L"PerfMonitor 安装完成！\n\n已创建桌面与开始菜单快捷方式。\n是否现在启动 PerfMonitor？", L"PerfMonitor Setup", MB_YESNO | MB_ICONINFORMATION);
        if (r == IDYES) ShellExecuteW(nullptr, L"open", exePath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    return 0;
}
