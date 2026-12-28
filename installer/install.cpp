// Copies, checks and removes the plugin's two files.
#include "setup.h"
#include <shlobj.h>
#include <cstring>
#include <set>

#ifndef REFORGED_VERSION
    #define REFORGED_VERSION L"0.1.0"
#endif

namespace {

const wchar_t* const LibraryName = L"UIReforged.dll";
const wchar_t* const ResourcesName = L"UIReforged.zip";
const wchar_t* const AppKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\UIReforged";

bool MakeFolders(const std::wstring& folder)
{
    if (Exists(folder))
        return true;
    const size_t slash = folder.find_last_of(L'\\');
    if (slash != std::wstring::npos && slash > 2)
        MakeFolders(folder.substr(0, slash));
    return CreateDirectoryW(folder.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

/// Writes next to the target first, so an interrupted copy never leaves half a file.
bool WriteWhole(const std::wstring& path, const std::string& content, std::wstring& error)
{
    const std::wstring part = path + L".new";
    HANDLE file = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    bool ok = file != INVALID_HANDLE_VALUE && WriteFile(file, content.data(), static_cast<DWORD>(content.size()), &written, nullptr) && written == content.size();
    DWORD code = GetLastError();
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    if (ok && !MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        ok = false;
        code = GetLastError();
    }
    if (!ok) {
        DeleteFileW(part.c_str());
        error = path + L"\n" + WindowsMessage(code);
    }
    return ok;
}

std::string ReadWhole(const std::wstring& path)
{
    std::string content;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return content;
    content.resize(GetFileSize(file, nullptr));
    DWORD read = 0;
    if (!content.empty())
        ReadFile(file, &content[0], static_cast<DWORD>(content.size()), &read, nullptr);
    content.resize(read);
    CloseHandle(file);
    return content;
}

/// Read-only view of a 64-bit library as it lies on disk.
class Image {
public:
    explicit Image(std::string bytes) : m_bytes(std::move(bytes))
    {
        if (m_bytes.size() < sizeof(IMAGE_DOS_HEADER))
            return;
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(m_bytes.data());
        if (dos->e_magic == IMAGE_DOS_SIGNATURE && dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) <= m_bytes.size())
            m_headers = reinterpret_cast<const IMAGE_NT_HEADERS64*>(m_bytes.data() + dos->e_lfanew);
        if (m_headers && m_headers->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
            m_headers = nullptr;
    }
    bool IsOk() const { return m_headers != nullptr; }
    template <class T> const T* At(DWORD address) const
    {
        const auto* section = IMAGE_FIRST_SECTION(m_headers);
        for (WORD i = 0; i < m_headers->FileHeader.NumberOfSections; ++i, ++section)
            if (address >= section->VirtualAddress && address < section->VirtualAddress + section->SizeOfRawData) {
                const size_t offset = address - section->VirtualAddress + section->PointerToRawData;
                return offset + sizeof(T) <= m_bytes.size() ? reinterpret_cast<const T*>(m_bytes.data() + offset) : nullptr;
            }
        return nullptr;
    }
    DWORD Directory(int index) const { return m_headers->OptionalHeader.DataDirectory[index].VirtualAddress; }

    std::set<std::string> Exports() const
    {
        std::set<std::string> names;
        const auto* table = m_headers ? At<IMAGE_EXPORT_DIRECTORY>(Directory(IMAGE_DIRECTORY_ENTRY_EXPORT)) : nullptr;
        for (DWORD i = 0; table && i < table->NumberOfNames; ++i)
            if (const DWORD* name = At<DWORD>(table->AddressOfNames + i * sizeof(DWORD)))
                if (const char* text = At<char>(*name))
                    names.insert(text);
        return names;
    }
private:
    std::string m_bytes;
    const IMAGE_NT_HEADERS64* m_headers = nullptr;
};

void SetValue(HKEY key, const wchar_t* name, const std::wstring& value)
{
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

std::wstring SetupCopy() { return Join(Environment(L"LOCALAPPDATA"), L"UIReforged\\Setup.exe"); }

/// Adds an entry to Windows' list of installed apps, with its own copy of this program.
void Register(const Request& request)
{
    const std::wstring copy = SetupCopy();
    MakeFolders(copy.substr(0, copy.find_last_of(L'\\')));
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    if (_wcsicmp(self, copy.c_str()) != 0)
        CopyFileW(self, copy.c_str(), FALSE);
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, AppKey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return;
    SetValue(key, L"DisplayName", L"UI Reforged for Code::Blocks");
    SetValue(key, L"DisplayVersion", REFORGED_VERSION);
    SetValue(key, L"DisplayIcon", copy);
    SetValue(key, L"Publisher", L"UI Reforged contributors");
    SetValue(key, L"URLInfoAbout", L"https://github.com/S-L-A-K-E-R/codeblocks-ui-reforged");
    SetValue(key, L"InstallLocation", request.folder);
    SetValue(key, L"UninstallString", L"\"" + copy + L"\" /uninstall /dir=\"" + request.folder + L"\"" + (request.scope == Scope::Everyone ? L" /all" : L""));
    const DWORD yes = 1;
    RegSetValueExW(key, L"NoModify", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&yes), sizeof yes);
    RegCloseKey(key);
}

std::wstring SettingsFolder() { return Join(Environment(L"APPDATA"), L"CodeBlocks"); }

} // namespace

std::wstring Join(const std::wstring& a, const std::wstring& b) { return a.empty() || a.back() == L'\\' ? a + b : a + L"\\" + b; }
bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::wstring Environment(const wchar_t* name)
{
    wchar_t buffer[MAX_PATH];
    const DWORD length = GetEnvironmentVariableW(name, buffer, MAX_PATH);
    return length && length < MAX_PATH ? std::wstring(buffer) : std::wstring();
}

std::wstring WindowsMessage(DWORD error)
{
    wchar_t buffer[512] = L"";
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, 0, buffer, 512, nullptr);
    return buffer;
}

bool French()
{
    static const bool french = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH;
    return french;
}

std::string Resource(int id)
{
    const HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    if (!found)
        return "";
    return std::string(static_cast<const char*>(LockResource(LoadResource(nullptr, found))), SizeofResource(nullptr, found));
}

Files TargetFiles(const std::wstring& folder, Scope scope)
{
    const std::wstring data = scope == Scope::JustMe ? Join(SettingsFolder(), L"share\\codeblocks") : Join(folder, L"share\\CodeBlocks");
    return {Join(data, std::wstring(L"plugins\\") + LibraryName), Join(data, ResourcesName)};
}

bool IsInstalled(const std::wstring& folder, Scope scope) { return Exists(TargetFiles(folder, scope).library); }

bool CanWrite(const std::wstring& folder)
{
    const std::wstring probe = Join(folder, L"reforged-write-test.tmp");
    HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(file);
    return true;
}

std::wstring MissingSymbol(const std::wstring& folder)
{
    static const Image plugin(Resource(IDR_LIBRARY));
    if (!plugin.IsOk())
        return L"UIReforged.dll";
    const auto* import = plugin.At<IMAGE_IMPORT_DESCRIPTOR>(plugin.Directory(IMAGE_DIRECTORY_ENTRY_IMPORT));
    for (; import && import->Name; ++import) {
        const std::string library = plugin.At<char>(import->Name);
        if (_stricmp(library.c_str(), "codeblocks.dll") != 0 && _strnicmp(library.c_str(), "wxmsw", 5) != 0)
            continue;   // part of Windows
        const std::wstring path = Join(folder, std::wstring(library.begin(), library.end()));
        if (!Exists(path))
            return std::wstring(library.begin(), library.end());
        const std::set<std::string> offered = Image(ReadWhole(path)).Exports();
        for (const auto* thunk = plugin.At<IMAGE_THUNK_DATA64>(import->OriginalFirstThunk); thunk && thunk->u1.AddressOfData; ++thunk) {
            if (IMAGE_SNAP_BY_ORDINAL64(thunk->u1.Ordinal))
                continue;
            const std::string name = plugin.At<char>(static_cast<DWORD>(thunk->u1.AddressOfData) + 2);
            if (!offered.count(name))
                return std::wstring(name.begin(), name.end());
        }
    }
    return L"";
}

bool InstallFiles(const Request& request, std::wstring& error)
{
    const Files files = TargetFiles(request.folder, request.scope);
    if (!MakeFolders(files.library.substr(0, files.library.find_last_of(L'\\')))) {
        error = files.library + L"\n" + WindowsMessage(GetLastError());
        return false;
    }
    return WriteWhole(files.resources, Resource(IDR_RESOURCES), error) && WriteWhole(files.library, Resource(IDR_LIBRARY), error);
}

void FinishInstall(const Request& request)
{
    // One keepsake of the settings from before the first installation.
    const std::wstring settings = Join(SettingsFolder(), L"default.conf");
    if (Exists(settings))
        CopyFileW(settings.c_str(), (settings + L".before-reforged").c_str(), TRUE);

    // The same plugin in both places would be confusing to update; a copy for everyone replaces the personal one.
    if (request.scope == Scope::Everyone) {
        const Files own = TargetFiles(request.folder, Scope::JustMe);
        DeleteFileW(own.library.c_str());
        DeleteFileW(own.resources.c_str());
    }
    const std::wstring folder = Join(SettingsFolder(), L"reforged");
    MakeFolders(folder);
    DeleteFileW(Join(folder, L"starting").c_str());
    if (!request.theme.empty()) {
        std::wstring ignored;
        WriteWhole(Join(folder, L"first-theme"), std::string(request.theme.begin(), request.theme.end()), ignored);
    }
    Register(request);
}

bool RemoveFiles(const std::wstring& folder, Scope scope, std::wstring& error)
{
    const Files files = TargetFiles(folder, scope);
    for (const std::wstring& path : {files.library, files.resources})
        if (Exists(path) && !DeleteFileW(path.c_str())) {
            error = path + L"\n" + WindowsMessage(GetLastError());
            return false;
        }
    return true;
}

void FinishRemove()
{
    // Themes people wrote themselves stay; the folder only goes when it is empty.
    DeleteFileW(Join(SettingsFolder(), L"reforged\\starting").c_str());
    DeleteFileW(Join(SettingsFolder(), L"reforged\\first-theme").c_str());
    RemoveDirectoryW(Join(SettingsFolder(), L"reforged").c_str());
    RegDeleteKeyW(HKEY_CURRENT_USER, AppKey);
    const std::wstring copy = SetupCopy();
    if (!DeleteFileW(copy.c_str()))
        MoveFileExW(copy.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
}
