// Process-level plumbing: system colours, dark mode flags and window tracking.
#include "sdk.h"
#include "motion.h"
#include "native.h"
#include "paint.h"
#include "theme.h"
#include <psapi.h>
#include <algorithm>
#include <map>
#include <set>

namespace reforged {

namespace {

// ---------------------------------------------------------------- system colours
// wxWidgets and the plugins ask Windows for its colours. Redirecting those calls themes
// everything they draw themselves, without touching any other program.

DWORD WINAPI ThemedGetSysColor(int index) { return Rgb(SystemColour(index)); }
HBRUSH WINAPI ThemedGetSysColorBrush(int index) { return BrushFor(SystemColour(index)); }

/// Our own animation takes the place of the one Windows plays.
UINT Still(UINT flags) { return Duration(Motion::Menus) || CurrentLook().glass ? flags | TPM_NOANIMATION : flags; }
BOOL WINAPI StillTrackPopupMenu(HMENU menu, UINT flags, int x, int y, int reserved, HWND window, const RECT* area)
{
    return ::TrackPopupMenu(menu, Still(flags), x, y, reserved, window, area);
}
BOOL WINAPI StillTrackPopupMenuEx(HMENU menu, UINT flags, int x, int y, HWND window, LPTPMPARAMS limits)
{
    return ::TrackPopupMenuEx(menu, Still(flags), x, y, window, limits);
}

struct Patch { void** slot; void* original; HMODULE module; };
std::vector<Patch> g_patches;
std::set<HMODULE> g_patchedModules;

void PatchImport(HMODULE module, const char* function, void* replacement)
{
    auto* base = reinterpret_cast<BYTE*>(module);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.VirtualAddress)
        return;
    for (auto* import = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress); import->Name; ++import) {
        if (!import->OriginalFirstThunk)
            continue;
        auto* name = reinterpret_cast<IMAGE_THUNK_DATA*>(base + import->OriginalFirstThunk);
        auto* slot = reinterpret_cast<IMAGE_THUNK_DATA*>(base + import->FirstThunk);
        for (; name->u1.AddressOfData; ++name, ++slot) {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal))
                continue;
            auto* byName = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + name->u1.AddressOfData);
            if (strcmp(reinterpret_cast<const char*>(byName->Name), function) != 0)
                continue;
            void** address = reinterpret_cast<void**>(&slot->u1.Function);
            DWORD protection = 0;
            if (!VirtualProtect(address, sizeof(void*), PAGE_READWRITE, &protection))
                continue;
            g_patches.push_back({address, *address, module});
            *address = replacement;
            VirtualProtect(address, sizeof(void*), protection, &protection);
        }
    }
}

// ---------------------------------------------------------------- dark mode flags
// Undocumented but stable since Windows 10 1903; used by Explorer, Notepad++ and others.

void SetProcessAppMode(bool dark)
{
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    auto version = reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")));
    OSVERSIONINFOW info{sizeof info};
    // Wine has different functions behind these numbers.
    if (!version || version(&info) != 0 || info.dwBuildNumber < 18362 || GetProcAddress(ntdll, "wine_get_version"))
        return;
    HMODULE uxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (!uxtheme)
        return;
    enum AppMode { Default, AllowDark, ForceDark, ForceLight };
    using SetPreferredAppModeFn = AppMode(WINAPI*)(AppMode);
    using FlushMenuThemesFn = void(WINAPI*)();
    auto setMode = reinterpret_cast<SetPreferredAppModeFn>(reinterpret_cast<void*>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(135))));
    auto flush = reinterpret_cast<FlushMenuThemesFn>(reinterpret_cast<void*>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(136))));
    if (setMode)
        setMode(dark ? ForceDark : ForceLight);
    if (flush)
        flush();
}

// ---------------------------------------------------------------- new windows

HHOOK g_windowHook = nullptr;
HWND g_queue = nullptr;
std::vector<HWND> g_pending;
const wchar_t* const QueueClass = L"ReforgedQueue";

LRESULT CALLBACK QueueProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message != WM_APP)
        return DefWindowProcW(window, message, wParam, lParam);
    std::vector<HWND> ready;
    ready.swap(g_pending);
    for (HWND created : ready)
        if (IsWindow(created))
            AttachTree(created);
    return 0;
}

HWND g_awaited = nullptr;

LRESULT CALLBACK WindowHook(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HCBT_CREATEWND) {
        if (g_pending.empty())
            PostMessageW(g_queue, WM_APP, 0, 0);
        g_pending.push_back(reinterpret_cast<HWND>(wParam));
        AttachMenuWindow(reinterpret_cast<HWND>(wParam));
        GreetDialog(reinterpret_cast<HWND>(wParam));
    } else if (code == HCBT_MINMAX && reinterpret_cast<HWND>(wParam) == g_awaited) {
        // A window that is first shown maximised gets no other notice before it is on screen.
        g_awaited = nullptr;
        SendMessageW(reinterpret_cast<HWND>(wParam), WM_SHOWWINDOW, TRUE, 0);
    } else if (code == HCBT_ACTIVATE) {
        const HWND window = reinterpret_cast<HWND>(wParam);
        AttachTree(window);   // style dialogs before their first paint
        if (!GetPropW(window, L"ReforgedAdopted")) {
            SetPropW(window, L"ReforgedAdopted", reinterpret_cast<HANDLE>(1));
            AdoptDialog(window);
        }
    }
    return CallNextHookEx(g_windowHook, code, wParam, lParam);
}

HMODULE ThisModule()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&QueueProc), &module);
    return module;
}

} // namespace

FARPROC WINAPI HookedGetProcAddress(HMODULE module, LPCSTR name)
{
    if (HIWORD(reinterpret_cast<ULONG_PTR>(name)) && strcmp(name, "TaskDialogIndirect") == 0)
        return nullptr;
    return ::GetProcAddress(module, name);
}

HBRUSH BrushFor(const wxColour& colour)
{
    // A theme uses a few dozen colours at most, so brushes simply live as long as the process.
    static std::map<COLORREF, HBRUSH> brushes;
    HBRUSH& brush = brushes[Rgb(colour)];
    if (!brush)
        brush = CreateSolidBrush(Rgb(colour));
    return brush;
}

wxColour SystemColour(int index)
{
    const Theme& t = Current();
    switch (index) {
        case COLOR_WINDOW:                return t.editor;
        case COLOR_BTNFACE:
        case COLOR_MENU:
        case COLOR_SCROLLBAR:             return t.panel;
        case COLOR_WINDOWTEXT:
        case COLOR_BTNTEXT:
        case COLOR_MENUTEXT:
        case COLOR_INFOTEXT:
        case COLOR_HIGHLIGHTTEXT:         return t.text;
        case COLOR_HIGHLIGHT:
        case COLOR_MENUHILIGHT:           return t.selection;
        case COLOR_GRAYTEXT:              return Mix(t.muted, t.panel, 0.25);
        case COLOR_HOTLIGHT:              return Readable(t.accent, t.panel);
        case COLOR_BTNSHADOW:
        case COLOR_3DDKSHADOW:
        case COLOR_WINDOWFRAME:
        case COLOR_ACTIVEBORDER:
        case COLOR_INACTIVEBORDER:        return t.line;
        case COLOR_BTNHIGHLIGHT:          return Mix(t.panel, t.raised, 0.5);
        case COLOR_3DLIGHT:
        case COLOR_INFOBK:                return t.raised;
        case COLOR_ACTIVECAPTION:
        case COLOR_INACTIVECAPTION:
        case COLOR_GRADIENTACTIVECAPTION:
        case COLOR_GRADIENTINACTIVECAPTION:
        case COLOR_APPWORKSPACE:
        case COLOR_MENUBAR:               return t.chrome;
        case COLOR_CAPTIONTEXT:           return t.ChromeText();
        case COLOR_INACTIVECAPTIONTEXT:   return t.ChromeMuted();
        default: {
            const COLORREF real = ::GetSysColor(index);
            return wxColour(GetRValue(real), GetGValue(real), GetBValue(real));
        }
    }
}

void PatchModules()
{
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    const wxString home = wxString(path).BeforeLast('\\').Lower();
    const wxString user = ConfigManager::GetFolder(sdPluginsUser).Lower();
    const HMODULE self = ThisModule();

    HMODULE modules[1024];
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes))
        return;
    for (size_t i = 0; i < std::min<size_t>(bytes / sizeof(HMODULE), 1024); ++i) {
        if (modules[i] == self || g_patchedModules.count(modules[i]))
            continue;
        GetModuleFileNameW(modules[i], path, MAX_PATH);
        const wxString file = wxString(path).Lower();
        if (!file.StartsWith(home) && !file.StartsWith(user))
            continue;   // never touch Windows itself
        g_patchedModules.insert(modules[i]);
        PatchImport(modules[i], "GetSysColor", reinterpret_cast<void*>(&ThemedGetSysColor));
        PatchImport(modules[i], "GetSysColorBrush", reinterpret_cast<void*>(&ThemedGetSysColorBrush));
        PatchImport(modules[i], "TrackPopupMenu", reinterpret_cast<void*>(&StillTrackPopupMenu));
        PatchImport(modules[i], "TrackPopupMenuEx", reinterpret_cast<void*>(&StillTrackPopupMenuEx));
        if (file.AfterLast('\\').StartsWith("wxmsw"))
            PatchImport(modules[i], "GetProcAddress", reinterpret_cast<void*>(&HookedGetProcAddress));
    }
}

void InstallHooks()
{
    SetProcessAppMode(Current().dark);
    PatchModules();
    if (g_windowHook)
        return;
    WNDCLASSW description{};
    description.lpfnWndProc = QueueProc;
    description.hInstance = ThisModule();
    description.lpszClassName = QueueClass;
    RegisterClassW(&description);
    g_queue = CreateWindowExW(0, QueueClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, description.hInstance, nullptr);
    g_windowHook = SetWindowsHookExW(WH_CBT, WindowHook, nullptr, GetCurrentThreadId());
}

void AwaitFirstShow(HWND window) { g_awaited = window; }

void RemoveHooks()
{
    if (g_windowHook)
        UnhookWindowsHookEx(g_windowHook);
    g_windowHook = nullptr;
    if (g_queue)
        DestroyWindow(g_queue);
    g_queue = nullptr;
    UnregisterClassW(QueueClass, ThisModule());
    for (const Patch& patch : g_patches) {
        DWORD protection = 0;   // fails harmlessly when that plugin is already unloaded
        if (VirtualProtect(patch.slot, sizeof(void*), PAGE_READWRITE, &protection)) {
            *patch.slot = patch.original;
            VirtualProtect(patch.slot, sizeof(void*), protection, &protection);
        }
    }
    g_patches.clear();
    g_patchedModules.clear();
}

} // namespace reforged
