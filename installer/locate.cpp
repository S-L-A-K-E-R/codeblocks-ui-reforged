// Finds Code::Blocks and checks that the plugin will really load there.
#include "setup.h"
#include <shlwapi.h>
#include <tlhelp32.h>
#include <algorithm>

namespace {

std::wstring ReadRegistry(HKEY root, const std::wstring& key, const wchar_t* value, REGSAM view)
{
    HKEY handle;
    if (RegOpenKeyExW(root, key.c_str(), 0, KEY_READ | view, &handle) != ERROR_SUCCESS)
        return L"";
    wchar_t buffer[1024];
    DWORD bytes = sizeof buffer - sizeof(wchar_t), type = 0;
    std::wstring result;
    if (RegQueryValueExW(handle, value, nullptr, &type, reinterpret_cast<BYTE*>(buffer), &bytes) == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
        buffer[bytes / sizeof(wchar_t)] = 0;
        result = buffer;
    }
    RegCloseKey(handle);
    return result;
}

/// Folder part of a registry value such as "\"C:\\...\\codeblocks.exe\" \"%1\"".
std::wstring FolderOf(std::wstring value)
{
    if (value.empty())
        return L"";
    if (value[0] == L'"') {
        const size_t end = value.find(L'"', 1);
        value = value.substr(1, end == std::wstring::npos ? end : end - 1);
    } else {
        const size_t exe = value.find(L".exe");
        if (exe != std::wstring::npos)
            value.resize(exe + 4);
    }
    if (value.size() > 4 && _wcsicmp(value.c_str() + value.size() - 4, L".exe") == 0)
        value = value.substr(0, value.find_last_of(L"\\/"));
    while (!value.empty() && (value.back() == L'\\' || value.back() == L'/'))
        value.pop_back();
    return value;
}

template <class Visitor> void ForEachProcess(const Visitor& visit)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof entry;
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        if (_wcsicmp(entry.szExeFile, L"codeblocks.exe") != 0)
            continue;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, entry.th32ProcessID);
        wchar_t path[MAX_PATH] = L"";
        DWORD length = MAX_PATH;
        if (process)
            QueryFullProcessImageNameW(process, 0, path, &length);
        visit(entry.th32ProcessID, process, FolderOf(path));
        if (process)
            CloseHandle(process);
    }
    CloseHandle(snapshot);
}

std::wstring FileVersion(const std::wstring& file)
{
    DWORD ignored;
    const DWORD size = GetFileVersionInfoSizeW(file.c_str(), &ignored);
    if (!size)
        return L"";
    std::vector<BYTE> data(size);
    VS_FIXEDFILEINFO* info = nullptr;
    UINT length = 0;
    if (!GetFileVersionInfoW(file.c_str(), 0, size, data.data()) || !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length) || !info)
        return L"";
    wchar_t text[64];
    wsprintfW(text, L"%02u.%02u", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS));
    return text;
}

WORD MachineOf(const std::wstring& file)
{
    HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return 0;
    BYTE head[4096] = {};
    DWORD read = 0;
    ReadFile(handle, head, sizeof head, &read, nullptr);
    CloseHandle(handle);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(head);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) > read)
        return 0;
    return reinterpret_cast<const IMAGE_NT_HEADERS*>(head + dos->e_lfanew)->FileHeader.Machine;
}

} // namespace

std::vector<std::wstring> FindCodeBlocks()
{
    std::vector<std::wstring> folders;
    const auto add = [&](const std::wstring& value) {
        const std::wstring folder = FolderOf(value);
        if (folder.empty() || !Exists(Join(folder, L"codeblocks.exe")))
            return;
        for (const std::wstring& known : folders)
            if (_wcsicmp(known.c_str(), folder.c_str()) == 0)
                return;
        folders.push_back(folder);
    };

    // Next to this file, for portable copies on a stick.
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    add(self);
    ForEachProcess([&](DWORD, HANDLE, const std::wstring& folder) { add(folder); });

    const std::wstring uninstall = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\CodeBlocks";
    for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
        for (REGSAM view : {KEY_WOW64_64KEY, KEY_WOW64_32KEY}) {
            for (const wchar_t* value : {L"InstallLocation", L"DisplayIcon", L"UninstallString"})
                add(ReadRegistry(root, uninstall, value, view));
            add(ReadRegistry(root, L"Software\\CodeBlocks", L"Path", view));
            add(ReadRegistry(root, L"Software\\CodeBlocks\\Components", L"Path", view));
            add(ReadRegistry(root, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\codeblocks.exe", nullptr, view));
        }
    add(ReadRegistry(HKEY_CLASSES_ROOT, L"CodeBlocks.cbp\\shell\\open\\command", nullptr, 0));
    add(ReadRegistry(HKEY_CLASSES_ROOT, L"CodeBlocks.c\\shell\\open\\command", nullptr, 0));

    for (const wchar_t* base : {L"ProgramW6432", L"ProgramFiles", L"ProgramFiles(x86)", L"LOCALAPPDATA", L"SystemDrive", L"USERPROFILE"}) {
        const std::wstring root = Environment(base);
        if (root.empty())
            continue;
        for (const wchar_t* name : {L"CodeBlocks", L"Programs\\CodeBlocks", L"CodeBlocks-25.03", L"scoop\\apps\\codeblocks\\current"})
            add(Join(root, name));
    }
    wchar_t found[MAX_PATH];
    if (SearchPathW(nullptr, L"codeblocks.exe", nullptr, MAX_PATH, found, nullptr))
        add(found);

    std::stable_sort(folders.begin(), folders.end(), [](const std::wstring& a, const std::wstring& b) {
        return Inspect(a).state > Inspect(b).state;
    });
    return folders;
}

Candidate Inspect(const std::wstring& path)
{
    Candidate result;
    result.folder = FolderOf(path);
    const std::wstring program = Join(result.folder, L"codeblocks.exe");
    if (!Exists(program))
        return result;
    result.version = FileVersion(program);
    if (MachineOf(program) != IMAGE_FILE_MACHINE_AMD64) {
        result.state = Candidate::WrongBits;
        return result;
    }
    // Trust the libraries more than the version number: they decide whether the plugin loads.
    result.detail = MissingSymbol(result.folder);
    if (result.detail.empty())
        result.state = Candidate::Ready;
    else
        result.state = result.version == L"25.03" || result.version.empty() ? Candidate::Incompatible : Candidate::WrongVersion;
    return result;
}

bool IsRunning(const std::wstring& folder)
{
    bool running = false;
    ForEachProcess([&](DWORD, HANDLE, const std::wstring& where) {
        running = running || where.empty() || _wcsicmp(where.c_str(), folder.c_str()) == 0;
    });
    return running;
}

bool CloseCodeBlocks(const std::wstring& folder, DWORD timeout)
{
    struct Search { DWORD process; std::vector<HWND> windows; };
    ForEachProcess([&](DWORD id, HANDLE process, const std::wstring& where) {
        if (!process || (!where.empty() && _wcsicmp(where.c_str(), folder.c_str()) != 0))
            return;
        Search search{id, {}};
        EnumWindows([](HWND window, LPARAM data) -> BOOL {
            auto* found = reinterpret_cast<Search*>(data);
            DWORD owner = 0;
            GetWindowThreadProcessId(window, &owner);
            if (owner == found->process && IsWindowVisible(window) && !GetWindow(window, GW_OWNER))
                found->windows.push_back(window);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&search));
        for (HWND window : search.windows)
            PostMessageW(window, WM_CLOSE, 0, 0);
        // It may ask to save something first; keep that question in front of everything else.
        HWND asked = nullptr;
        for (DWORD waited = 0; waited < timeout && WaitForSingleObject(process, 250) == WAIT_TIMEOUT; waited += 250)
            for (HWND window : search.windows) {
                const HWND popup = GetLastActivePopup(window);
                if (popup != window && popup != asked && IsWindowVisible(popup)) {
                    asked = popup;
                    SetForegroundWindow(popup);
                }
            }
    });
    return !IsRunning(folder);
}
