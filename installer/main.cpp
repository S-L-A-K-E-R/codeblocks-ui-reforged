// UI Reforged Setup: one window, one button. See docs/installer.md for the command line.
#include "setup.h"
#include <algorithm>
using std::max;
using std::min;
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h>
#include <cmath>
#include <functional>
#include <map>

#ifndef REFORGED_VERSION
    #define REFORGED_VERSION L"0.1.0"
#endif

namespace {

using Gdiplus::Color;

struct Theme {
    std::string id;
    std::wstring name, tagline;
    std::map<std::string, Color> colours;
    Color operator[](const char* key) const { return colours.at(key); }
};

Color Mix(Color a, Color b, double t)
{
    const auto mix = [t](int x, int y) { return static_cast<BYTE>(std::lround(x + (y - x) * t)); };
    return Color(mix(a.GetR(), b.GetR()), mix(a.GetG(), b.GetG()), mix(a.GetB(), b.GetB()));
}

double Luminance(Color c) { return (0.299 * c.GetR() + 0.587 * c.GetG() + 0.114 * c.GetB()) / 255; }

/// The same .theme files the plugin ships, embedded one by one.
std::vector<Theme> LoadThemes()
{
    std::vector<std::pair<int, Theme>> themes;
    for (int id = IDR_THEME;; ++id) {
        const std::string source = Resource(id);
        if (source.empty())
            break;
        Theme theme;
        int order = 0;
        size_t at = 0;
        while (at < source.size()) {
            const size_t end = min(source.find('\n', at), source.size());
            std::string line = source.substr(at, end - at);
            at = end + 1;
            const size_t equals = line.find('=');
            if (equals == std::string::npos || line[0] == '#')
                continue;
            const auto trim = [](std::string text) {
                text.erase(0, text.find_first_not_of(" \t"));
                text.erase(text.find_last_not_of(" \t\r") + 1);
                return text;
            };
            const std::string key = trim(line.substr(0, equals)), value = trim(line.substr(equals + 1));
            if (key == "id") theme.id = value;
            else if (key == "name") theme.name.assign(value.begin(), value.end());
            else if (key == "tagline") theme.tagline.assign(value.begin(), value.end());
            else if (key == "order") order = atoi(value.c_str());
            else if (value.size() == 7 && value[0] == '#') {
                const long rgb = strtol(value.c_str() + 1, nullptr, 16);
                theme.colours[key] = Color((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
            }
        }
        if (theme.id.empty()) {
            for (char c : theme.name)
                theme.id += static_cast<char>(tolower(c));
        }
        themes.push_back({order, theme});
    }
    std::sort(themes.begin(), themes.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Theme> result;
    for (auto& entry : themes)
        result.push_back(std::move(entry.second));
    return result;
}

int Elevated(const std::wstring& arguments, HWND owner)
{
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof info;
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.hwnd = owner;
    info.lpVerb = L"runas";
    info.lpFile = self;
    info.lpParameters = arguments.c_str();
    if (!ShellExecuteExW(&info) || !info.hProcess)
        return -1;
    WaitForSingleObject(info.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(info.hProcess, &code);
    CloseHandle(info.hProcess);
    return static_cast<int>(code);
}

bool NeedsElevation(const Request& request)
{
    return request.scope == Scope::Everyone && !CanWrite(Join(request.folder, L"share\\CodeBlocks"));
}

bool DoInstall(const Request& request, HWND owner, std::wstring& error)
{
    if (NeedsElevation(request)) {
        const int code = Elevated(L"/S /files /all /dir=\"" + request.folder + L"\"", owner);
        if (code != 0) {
            error = code < 0 ? Tr(L"Windows did not grant permission. Choose \"Only me\" to install without it.",
                                  L"Windows n'a pas donn\u00e9 l'autorisation. Choisissez \u00ab Moi seulement \u00bb pour installer sans elle.")
                             : Tr(L"The files could not be copied.", L"Les fichiers n'ont pas pu \u00eatre copi\u00e9s.");
            return false;
        }
    } else if (!InstallFiles(request, error)) {
        return false;
    }
    FinishInstall(request);
    return true;
}

bool DoRemove(const std::wstring& folder, HWND owner, std::wstring& error)
{
    for (Scope scope : {Scope::JustMe, Scope::Everyone}) {
        if (!IsInstalled(folder, scope))
            continue;
        Request request;
        request.folder = folder;
        request.scope = scope;
        if (NeedsElevation(request)) {
            if (Elevated(L"/S /files /uninstall /all /dir=\"" + folder + L"\"", owner) != 0) {
                error = Tr(L"Windows did not grant permission to remove the shared copy.", L"Windows n'a pas autoris\u00e9 la suppression de la copie partag\u00e9e.");
                return false;
            }
        } else if (!RemoveFiles(folder, scope, error)) {
            return false;
        }
    }
    FinishRemove();
    return true;
}

// ================================================================ window

class Window {
public:
    int Run(const Request& preset, bool removing)
    {
        m_themes = LoadThemes();
        if (m_themes.empty())
            return 1;
        for (size_t i = 0; i < m_themes.size(); ++i)
            if (std::wstring(m_themes[i].id.begin(), m_themes[i].id.end()) == preset.theme) {
                m_theme = i;
                m_picked = true;
            }
        m_scope = preset.scope;
        for (const std::wstring& folder : FindCodeBlocks())
            m_found.push_back(Inspect(folder));
        if (!preset.folder.empty())
            m_choice = Inspect(preset.folder);
        else if (!m_found.empty())
            m_choice = m_found.front();
        if (IsInstalled(m_choice.folder, Scope::Everyone) && !IsInstalled(m_choice.folder, Scope::JustMe))
            m_scope = Scope::Everyone;
        m_removing = removing;

        HDC screen = GetDC(nullptr);
        m_dpi = GetDeviceCaps(screen, LOGPIXELSX);
        ReleaseDC(nullptr, screen);
        WNDCLASSEXW description{};
        description.cbSize = sizeof description;
        description.style = CS_DROPSHADOW;
        description.lpfnWndProc = Procedure;
        description.hInstance = GetModuleHandleW(nullptr);
        description.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        description.hIcon = LoadIconW(description.hInstance, MAKEINTRESOURCEW(1));
        description.lpszClassName = L"UIReforgedSetup";
        RegisterClassExW(&description);
        const int width = D(780), height = D(500);
        RECT work;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        m_window = CreateWindowExW(WS_EX_APPWINDOW, description.lpszClassName, L"UI Reforged", WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU,
                                   (work.left + work.right - width) / 2, (work.top + work.bottom - height) / 2, width, height,
                                   nullptr, nullptr, description.hInstance, this);
        DragAcceptFiles(m_window, TRUE);
        if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll")) {
            using SetAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
            if (auto set = reinterpret_cast<SetAttributeFn>(reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute")))) {
                const DWORD round = 2;
                set(m_window, 33, &round, sizeof round);
            }
        }
        ShowWindow(m_window, SW_SHOW);
        MSG message;
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        return m_result;
    }

private:
    enum State { Choosing, Working, Done, Removed, Failed };
    struct Item { RECT place; std::function<void()> run; bool enabled; bool stop; };

    int D(int value) const { return MulDiv(value, m_dpi, 96); }
    const Theme& T() const { return m_themes[m_theme]; }

    // ------------------------------------------------ drawing

    void Box(Gdiplus::Graphics& g, const RECT& r, double radius, Color fill, const Color* border = nullptr, float pen = 1)
    {
        const float inset = border ? pen / 2 : 0, x = r.left + inset, y = r.top + inset, w = r.right - r.left - 2 * inset, h = r.bottom - r.top - 2 * inset;
        const float d = static_cast<float>(min(radius * 2, static_cast<double>(min(w, h))));
        Gdiplus::GraphicsPath path;
        if (d < 1) {
            path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        } else {
            path.AddArc(x, y, d, d, 180, 90);
            path.AddArc(x + w - d, y, d, d, 270, 90);
            path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
            path.AddArc(x, y + h - d, d, d, 90, 90);
            path.CloseFigure();
        }
        if (fill.GetA()) {
            Gdiplus::SolidBrush brush(fill);
            g.FillPath(&brush, &path);
        }
        if (border) {
            Gdiplus::Pen outline(*border, pen);
            g.DrawPath(&outline, &path);
        }
    }

    void Line(Gdiplus::Graphics& g, double x1, double y1, double x2, double y2, Color colour, double width)
    {
        Gdiplus::Pen pen(colour, static_cast<float>(width));
        pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        g.DrawLine(&pen, float(x1), float(y1), float(x2), float(y2));
    }

    HFONT Font(double points, int weight = FW_NORMAL)
    {
        HFONT& font = m_fonts[{static_cast<int>(points * 10), weight}];
        if (!font)
            font = CreateFontW(-MulDiv(static_cast<int>(points * 10), m_dpi, 720), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        return font;
    }

    void Text(Gdiplus::Graphics& g, const std::wstring& text, RECT r, HFONT font, Color colour, UINT flags = DT_SINGLELINE | DT_VCENTER)
    {
        g.Flush(Gdiplus::FlushIntentionSync);
        SelectObject(m_dc, font);
        SetBkMode(m_dc, TRANSPARENT);
        SetTextColor(m_dc, RGB(colour.GetR(), colour.GetG(), colour.GetB()));
        DrawTextW(m_dc, text.c_str(), -1, &r, flags | DT_NOPREFIX);
    }

    int Wide(const std::wstring& text, HFONT font)
    {
        SelectObject(m_dc, font);
        RECT r{0, 0, 4000, 200};
        DrawTextW(m_dc, text.c_str(), -1, &r, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        return r.right;
    }

    bool Hot() const { return static_cast<int>(m_items.size()) == m_hot; }
    bool Focused() const { return m_keyboard && static_cast<int>(m_items.size()) == m_focus; }
    void Add(const RECT& place, std::function<void()> run, bool enabled = true, bool stop = true) { m_items.push_back({place, std::move(run), enabled, stop}); }

    void FocusRing(Gdiplus::Graphics& g, const RECT& r, double radius)
    {
        if (!Focused())
            return;
        const RECT ring{r.left - D(3), r.top - D(3), r.right + D(3), r.bottom + D(3)};
        const Color accent = T()["accent"];
        Box(g, ring, radius + D(3), Color(0, 0, 0, 0), &accent, 2);
    }

    void Button(Gdiplus::Graphics& g, const RECT& place, const std::wstring& label, bool primary, std::function<void()> run, bool enabled = true)
    {
        const Theme& t = T();
        Color face = primary ? t["accent"] : t["raised"];
        if (!enabled)
            face = Mix(t["panel"], t["raised"], 0.6);
        else if (Hot())
            face = Mix(face, t["text"], 0.12);
        const Color border = primary ? face : Mix(t["line"], t["muted"], 0.3);
        FocusRing(g, place, D(6));
        Box(g, place, D(6), face, &border);
        Text(g, label, place, Font(primary ? 11 : 9.75, primary ? FW_SEMIBOLD : FW_NORMAL), !enabled ? t["muted"] : primary ? t["on_accent"] : t["text"], DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        Add(place, std::move(run), enabled);
    }

    void Mark(Gdiplus::Graphics& g, int x, int y, int size, Color ink, Color accent)
    {
        const double u = size / 24.0;
        Gdiplus::Pen pen(ink, static_cast<float>(1.9 * u));
        pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        Gdiplus::GraphicsPath back;
        const auto X = [&](double v) { return static_cast<float>(x + v * u); };
        const auto Y = [&](double v) { return static_cast<float>(y + v * u); };
        const float d = static_cast<float>(3 * u);
        back.AddLine(X(15), Y(6), X(15), Y(5.5));
        back.AddArc(X(12), Y(4), d, d, 0, -90);
        back.AddArc(X(4), Y(4), d, d, 270, -90);
        back.AddArc(X(4), Y(12), d, d, 180, -90);
        back.AddLine(X(5.5), Y(15), X(6), Y(15));
        g.DrawPath(&pen, &back);
        Box(g, RECT{LONG(X(9)), LONG(Y(9)), LONG(X(21)), LONG(Y(21))}, 2 * u, accent);
    }

    /// The window as it will look, in the chosen theme.
    void Preview(Gdiplus::Graphics& g, const RECT& p)
    {
        const Theme& t = T();
        const Color line = t["line"];
        Box(g, p, D(7), t["editor"], &line);
        const int bar = D(20), rail = D(20), side = D(62);
        const RECT inner{p.left + 1, p.top + 1, p.right - 1, p.bottom - 1};
        const Color chrome = Luminance(t["chrome"]) > 0.5 ? Mix(t["chrome"], t["text"], 0.06) : Mix(t["chrome"], t["text"], 0.07);
        Box(g, RECT{inner.left, inner.top, inner.right, inner.top + bar}, D(6), chrome);
        Box(g, RECT{inner.left, inner.top + bar / 2, inner.right, inner.top + bar}, 0, chrome);
        Box(g, RECT{inner.left, inner.top + bar, inner.left + rail, inner.bottom - D(6)}, 0, chrome);
        Box(g, RECT{inner.left + rail, inner.top + bar, inner.left + rail + side, inner.bottom - D(6)}, 0, t["panel"]);
        for (int i = 0; i < 4; ++i)
            Box(g, RECT{inner.left + D(6), inner.top + bar + D(9 + 15 * i), inner.left + D(14), inner.top + bar + D(17 + 15 * i)}, D(2), i ? Mix(t["muted"], chrome, 0.2) : t["accent"]);
        for (int i = 0; i < 6; ++i) {
            const int y = inner.top + bar + D(11 + 13 * i), indent = i ? D(16) : D(8);
            Box(g, RECT{inner.left + rail + indent, y, inner.left + rail + indent + D(i % 2 ? 34 : 26), y + D(4)}, D(2), i == 1 ? t["text"] : t["muted"]);
        }
        const int left = inner.left + rail + side;
        Box(g, RECT{left, inner.top + bar, left + D(50), inner.top + bar + D(2)}, 0, t["accent"]);
        struct Token { int indent; const char* parts[3]; int widths[3]; };
        const Token code[] = {{0, {"preprocessor", "string", nullptr}, {28, 40, 0}}, {0, {nullptr, nullptr, nullptr}, {0, 0, 0}}, {0, {"keyword", "function", "operator"}, {16, 28, 8}},
                              {1, {"type", "text", "number"}, {24, 20, 12}}, {1, {"keyword", "text", "operator"}, {18, 34, 10}}, {2, {"function", "string", nullptr}, {28, 42, 0}},
                              {1, {"comment", nullptr, nullptr}, {70, 0, 0}}, {1, {"keyword", "number", nullptr}, {26, 8, 0}}};
        for (size_t row = 0; row < sizeof code / sizeof code[0]; ++row) {
            int x = left + D(12 + 10 * code[row].indent);
            const int y = inner.top + bar + D(15 + 13 * static_cast<int>(row));
            for (int part = 0; part < 3 && code[row].parts[part]; ++part) {
                const int end = min<int>(x + D(code[row].widths[part]), inner.right - D(8));
                if (end > x)
                    Box(g, RECT{x, y, end, y + D(5)}, D(2), t[code[row].parts[part]]);
                x = end + D(6);
            }
        }
    }

    void Status(Gdiplus::Graphics& g, int x, int y, int width)
    {
        const Theme& t = T();
        std::wstring text;
        Color colour = t["green"];
        switch (m_choice.state) {
            case Candidate::Ready:
                text = L"Code::Blocks " + m_choice.version + Tr(L" found and compatible", L" trouv\u00e9, compatible");
                break;
            case Candidate::Missing:
                colour = t["yellow"];
                text = m_choice.folder.empty() ? Tr(L"Code::Blocks was not found. Choose its folder.", L"Code::Blocks est introuvable. Choisissez son dossier.")
                                               : Tr(L"There is no codeblocks.exe in this folder.", L"Il n'y a pas de codeblocks.exe dans ce dossier.");
                break;
            case Candidate::WrongVersion:
                colour = t["red"];
                text = std::wstring(Tr(L"This is version ", L"C'est la version ")) + m_choice.version + Tr(L". UI Reforged needs Code::Blocks 25.03.", L". UI Reforged demande Code::Blocks 25.03.");
                break;
            case Candidate::WrongBits:
                colour = t["red"];
                text = Tr(L"This is the 32-bit edition. UI Reforged needs the 64-bit one.", L"C'est l'\u00e9dition 32 bits. UI Reforged demande la version 64 bits.");
                break;
            case Candidate::Incompatible:
                colour = t["red"];
                text = Tr(L"This build of Code::Blocks lacks something the theme needs.", L"Cette version de Code::Blocks n'a pas tout ce qu'il faut au th\u00e8me.");
                break;
        }
        const double cy = y + D(10);
        if (m_choice.state == Candidate::Ready) {
            Line(g, x + D(1), cy, x + D(5), cy + D(4), colour, D(2));
            Line(g, x + D(5), cy + D(4), x + D(13), cy - D(5), colour, D(2));
        } else {
            Line(g, x + D(6), cy - D(6), x + D(6), cy + D(1), colour, D(2));
            Line(g, x + D(6), cy + D(6), x + D(6), cy + D(6) + 0.1, colour, D(2.5));
        }
        Text(g, text, RECT{x + D(22), y, x + width, y + D(20)}, Font(9.75), t["text"], DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    }
    int D(double value) const { return static_cast<int>(std::lround(value * m_dpi / 96)); }

    void Label(Gdiplus::Graphics& g, const std::wstring& text, int x, int y) { Text(g, text, RECT{x, y, x + D(300), y + D(20)}, Font(9.75), T()["muted"]); }

    void PaintChoosing(Gdiplus::Graphics& g, int x, int right)
    {
        const Theme& t = T();
        int y = D(56);
        Label(g, Tr(L"Code::Blocks folder", L"Dossier de Code::Blocks"), x, y);
        y += D(24);
        const int browse = D(98);
        const RECT field{x, y, right - browse - D(8), y + D(34)};
        const Color line = Hot() && m_found.size() > 1 ? t["accent"] : Mix(t["line"], t["muted"], 0.3);
        FocusRing(g, field, D(6));
        Box(g, field, D(6), t["editor"], &line);
        const bool several = m_found.size() > 1;
        Text(g, m_choice.folder.empty() ? Tr(L"No folder chosen", L"Aucun dossier choisi") : m_choice.folder.c_str(),
             RECT{field.left + D(11), field.top, field.right - D(several ? 28 : 10), field.bottom}, Font(9.75), m_choice.folder.empty() ? t["muted"] : t["text"],
             DT_SINGLELINE | DT_VCENTER | DT_PATH_ELLIPSIS);
        if (several) {
            const double cx = field.right - D(16), cy = (field.top + field.bottom) / 2.0;
            Line(g, cx - D(4), cy - D(2), cx, cy + D(2), t["muted"], 1.6);
            Line(g, cx, cy + D(2), cx + D(4), cy - D(2), t["muted"], 1.6);
        }
        Add(field, [this, field] { PickFound(field); }, several, several);
        Button(g, RECT{right - browse, y, right, y + D(34)}, Tr(L"Browse...", L"Parcourir..."), false, [this] { Browse(); });
        y += D(42);
        Status(g, x, y, right - x);
        if (m_choice.state != Candidate::Ready) {
            const std::wstring link = Tr(L"Get Code::Blocks 25.03", L"T\u00e9l\u00e9charger Code::Blocks 25.03");
            const RECT place{x + D(22), y + D(21), x + D(22) + Wide(link, Font(9.75)), y + D(41)};
            Text(g, link, place, Font(9.75), t["accent"]);
            if (Hot() || Focused())
                Line(g, place.left, place.bottom - D(2), place.right, place.bottom - D(2), t["accent"], 1);
            Add(place, [this] { ShellExecuteW(m_window, L"open", L"https://www.codeblocks.org/downloads/binaries/", nullptr, nullptr, SW_SHOW); });
        }

        y += D(56);
        Label(g, Tr(L"Install for", L"Installer pour"), x, y);
        y += D(24);
        const std::wstring people[] = {Tr(L"Only me", L"Moi seulement"), Tr(L"Everyone on this PC", L"Tous sur ce PC")};
        int widths[2], total = D(4);
        for (int i = 0; i < 2; ++i)
            total += widths[i] = Wide(people[i], Font(9.75)) + D(30);
        const Color frame = Mix(t["line"], t["muted"], 0.3);
        Box(g, RECT{x, y, x + total, y + D(34)}, D(6), t["editor"], &frame);
        int at = x + D(2);
        for (int i = 0; i < 2; ++i) {
            const RECT cell{at, y + D(2), at + widths[i], y + D(32)};
            const bool on = (m_scope == Scope::Everyone) == (i == 1);
            FocusRing(g, cell, D(4));
            if (on || Hot())
                Box(g, cell, D(4), on ? t["accent"] : Mix(t["editor"], t["text"], 0.07));
            Text(g, people[i], cell, Font(9.75), on ? t["on_accent"] : t["text"], DT_SINGLELINE | DT_VCENTER | DT_CENTER);
            Add(cell, [this, i] { m_scope = i ? Scope::Everyone : Scope::JustMe; });
            at += widths[i];
        }
        if (m_scope == Scope::Everyone)
            Text(g, Tr(L"May ask for permission", L"Peut demander une autorisation"), RECT{x + total + D(12), y, right, y + D(34)}, Font(9), t["muted"], DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);

        y += D(56);
        const bool installed = IsInstalled(m_choice.folder, Scope::JustMe) || IsInstalled(m_choice.folder, Scope::Everyone);
        const bool keeps = installed && !m_picked;   // an update leaves the user's theme alone
        Label(g, Tr(L"Start with", L"Commencer avec"), x, y);
        Text(g, keeps ? std::wstring(Tr(L"the theme you have", L"votre th\u00e8me actuel")) : std::wstring(t.name), RECT{x + Wide(Tr(L"Start with", L"Commencer avec"), Font(9.75)) + D(6), y, right, y + D(20)}, Font(9.75, FW_SEMIBOLD), t["text"]);
        y += D(26);
        int dot = x;
        for (size_t i = 0; i < m_themes.size(); ++i) {
            const RECT cell{dot, y, dot + D(34), y + D(34)};
            const bool on = i == m_theme && !keeps;
            const Color ring = on ? t["accent"] : Hot() || Focused() ? t["text"] : Mix(t["line"], t["muted"], 0.3);
            if (on || Hot() || Focused())
                Box(g, cell, D(17), Color(0, 0, 0, 0), &ring, 2);
            const Color edge = Mix(t["line"], t["muted"], 0.5);
            Box(g, RECT{cell.left + D(4), cell.top + D(4), cell.right - D(4), cell.bottom - D(4)}, D(13), m_themes[i]["editor"], &edge);
            Box(g, RECT{cell.left + D(11), cell.top + D(11), cell.right - D(11), cell.bottom - D(11)}, D(6), m_themes[i]["accent"]);
            Add(cell, [this, i] { m_theme = i; m_picked = true; });
            dot += D(41);
        }

        const int bottom = m_height - D(66);
        const std::wstring label = installed ? Tr(L"Update", L"Mettre \u00e0 jour") : Tr(L"Install", L"Installer");
        if (installed)
            Button(g, RECT{x, bottom, x + D(110), bottom + D(40)}, Tr(L"Remove", L"D\u00e9sinstaller"), false, [this] { Start(true); });
        Button(g, RECT{right - D(150), bottom, right, bottom + D(40)}, label, true, [this] { Start(false); }, m_choice.state == Candidate::Ready);
    }

    void PaintMessage(Gdiplus::Graphics& g, int x, int right)
    {
        const Theme& t = T();
        std::wstring title, body;
        switch (m_state) {
            case Working:
                title = m_removingNow ? Tr(L"Removing...", L"D\u00e9sinstallation...") : Tr(L"Installing...", L"Installation...");
                body = m_waiting ? Tr(L"Waiting for Code::Blocks to close. Save your work if it asks.", L"En attente de la fermeture de Code::Blocks. Enregistrez votre travail s'il le demande.") : L"";
                break;
            case Done:
                title = Tr(L"Ready", L"C'est pr\u00eat");
                body = Tr(L"Open Code::Blocks to see it. Ctrl+Shift+T opens the theme studio, Ctrl+Shift+P finds any command.",
                          L"Ouvrez Code::Blocks pour le voir. Ctrl+Maj+T ouvre l'atelier de th\u00e8mes, Ctrl+Maj+P trouve toutes les commandes.");
                break;
            case Removed:
                title = Tr(L"Removed", L"D\u00e9sinstall\u00e9");
                body = Tr(L"Code::Blocks is back to its original look. Themes you made yourself were kept.",
                          L"Code::Blocks retrouve son apparence d'origine. Les th\u00e8mes que vous avez cr\u00e9\u00e9s sont conserv\u00e9s.");
                break;
            default:
                title = Tr(L"That did not work", L"\u00c7a n'a pas march\u00e9");
                body = m_error;
        }
        int y = D(150);
        Text(g, title, RECT{x, y, right, y + D(44)}, Font(22, FW_SEMIBOLD), m_state == Failed ? t["red"] : t["text"]);
        y += D(54);
        Text(g, body, RECT{x, y, right, y + D(110)}, Font(10.5), t["muted"], DT_WORDBREAK);
        if (m_state == Working) {
            const RECT track{x, y + D(52), right, y + D(58)};
            Box(g, track, D(3), t["raised"]);
            const int length = (right - x) / 3, span = right - x + length;
            const int head = static_cast<int>((GetTickCount() / 4) % span) - length;
            const RECT run{max<int>(x, x + head), track.top, min<int>(right, x + head + length), track.bottom};
            if (run.right > run.left)
                Box(g, run, D(3), t["accent"]);
            return;
        }
        const int bottom = m_height - D(66);
        if (m_state == Done) {
            Button(g, RECT{right - D(210), bottom, right, bottom + D(40)}, Tr(L"Open Code::Blocks", L"Ouvrir Code::Blocks"), true, [this] {
                ShellExecuteW(m_window, L"open", Join(m_choice.folder, L"codeblocks.exe").c_str(), nullptr, m_choice.folder.c_str(), SW_SHOW);
                DestroyWindow(m_window);
            });
            Button(g, RECT{right - D(320), bottom, right - D(220), bottom + D(40)}, Tr(L"Close", L"Fermer"), false, [this] { DestroyWindow(m_window); });
        } else {
            if (m_state == Failed)
                Button(g, RECT{right - D(260), bottom, right - D(120), bottom + D(40)}, Tr(L"Back", L"Retour"), false, [this] { m_state = Choosing; });
            Button(g, RECT{right - D(110), bottom, right, bottom + D(40)}, Tr(L"Close", L"Fermer"), true, [this] { DestroyWindow(m_window); });
        }
    }

    void Paint(HDC target)
    {
        RECT area;
        GetClientRect(m_window, &area);
        m_height = area.bottom;
        m_dc = CreateCompatibleDC(target);
        HBITMAP bitmap = CreateCompatibleBitmap(target, area.right, area.bottom);
        const HGDIOBJ old = SelectObject(m_dc, bitmap);
        {
            Gdiplus::Graphics g(m_dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            m_items.clear();
            const Theme& t = T();
            const int split = D(296);
            Box(g, area, 0, t["panel"]);
            Box(g, RECT{0, 0, split, area.bottom}, 0, t["chrome"]);
            const bool lightChrome = Luminance(t["chrome"]) > 0.55;
            const Color strong = lightChrome == (Luminance(t["text"]) < 0.5) ? t["text"] : lightChrome ? Color(20, 20, 20) : Color(255, 255, 255);
            Color accent = t["accent"];
            if (std::abs(Luminance(accent) - Luminance(t["chrome"])) < 0.2)
                accent = strong;
            Mark(g, D(28), D(30), D(46), strong, accent);
            Text(g, L"UI Reforged", RECT{D(30), D(90), split, D(128)}, Font(20, FW_SEMIBOLD), strong);
            Text(g, Tr(L"A modern look for Code::Blocks", L"Un nouveau visage pour Code::Blocks"), RECT{D(31), D(126), split - D(10), D(150)}, Font(10), Mix(strong, t["chrome"], 0.25));
            Preview(g, RECT{D(30), D(184), split - D(30), D(352)});
            Text(g, t.tagline, RECT{D(31), D(360), split - D(24), D(384)}, Font(9.5), Mix(strong, t["chrome"], 0.25), DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
            Text(g, std::wstring(L"Version ") + REFORGED_VERSION + Tr(L"  \u2013  free and open source", L"  \u2013  libre et gratuit"), RECT{D(31), area.bottom - D(46), split, area.bottom - D(24)}, Font(9), Mix(strong, t["chrome"], 0.35));

            const int x = split + D(34), right = area.right - D(34);
            const RECT close{area.right - D(44), 0, area.right, D(36)};
            if (Hot())
                Box(g, close, 0, Color(196, 43, 28));
            const double cx = (close.left + close.right) / 2.0, cy = (close.top + close.bottom) / 2.0;
            const Color cross = Hot() ? Color(255, 255, 255) : t["muted"];
            Line(g, cx - D(5), cy - D(5), cx + D(5), cy + D(5), cross, 1.5);
            Line(g, cx - D(5), cy + D(5), cx + D(5), cy - D(5), cross, 1.5);
            Add(close, [this] { DestroyWindow(m_window); }, m_state != Working, false);
            if (m_state == Choosing)
                PaintChoosing(g, x, right);
            else
                PaintMessage(g, x, right);
        }
        BitBlt(target, 0, 0, area.right, area.bottom, m_dc, 0, 0, SRCCOPY);
        SelectObject(m_dc, old);
        DeleteObject(bitmap);
        DeleteDC(m_dc);
    }

    // ------------------------------------------------ actions

    void PickFound(const RECT& field)
    {
        HMENU menu = CreatePopupMenu();
        for (size_t i = 0; i < m_found.size(); ++i)
            AppendMenuW(menu, MF_STRING | (m_found[i].folder == m_choice.folder ? MF_CHECKED : 0), i + 1, (m_found[i].folder + L"    " + m_found[i].version).c_str());
        POINT at{field.left, field.bottom + D(2)};
        ClientToScreen(m_window, &at);
        const int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, at.x, at.y, 0, m_window, nullptr);
        DestroyMenu(menu);
        if (choice > 0)
            m_choice = m_found[choice - 1];
    }

    void Browse()
    {
        IFileOpenDialog* dialog = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_IFileOpenDialog, reinterpret_cast<void**>(&dialog))))
            return;
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        dialog->SetTitle(Tr(L"Choose the folder that contains codeblocks.exe", L"Choisissez le dossier qui contient codeblocks.exe"));
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->Show(m_window)) && SUCCEEDED(dialog->GetResult(&item))) {
            wchar_t* path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                Choose(path);
                CoTaskMemFree(path);
            }
            item->Release();
        }
        dialog->Release();
    }

    /// People often pick the folder above; look one level down before giving up.
    void Choose(const std::wstring& path)
    {
        m_choice = Inspect(path);
        if (m_choice.state != Candidate::Missing)
            return;
        const Candidate below = Inspect(Join(path, L"CodeBlocks"));
        if (below.state != Candidate::Missing)
            m_choice = below;
    }

    void Start(bool remove)
    {
        m_removingNow = remove;
        m_state = Working;
        m_waiting = IsRunning(m_choice.folder);
        SetTimer(m_window, 1, 16, nullptr);
        CloseHandle(CreateThread(nullptr, 0, [](LPVOID self) -> DWORD {
            static_cast<Window*>(self)->Work();
            return 0;
        }, this, 0, nullptr));
    }

    void Work()
    {
        std::wstring error;
        bool ok = true;
        if (m_waiting && !CloseCodeBlocks(m_choice.folder, 60000)) {
            ok = false;
            error = Tr(L"Code::Blocks is still open. Close it, then try again.", L"Code::Blocks est encore ouvert. Fermez-le, puis r\u00e9essayez.");
        }
        m_waiting = false;
        if (ok) {
            Request request;
            request.folder = m_choice.folder;
            request.scope = m_scope;
            if (m_picked || !(IsInstalled(request.folder, Scope::JustMe) || IsInstalled(request.folder, Scope::Everyone)))
                request.theme.assign(T().id.begin(), T().id.end());
            Sleep(350);   // long enough to see what is happening
            ok = m_removingNow ? DoRemove(m_choice.folder, m_window, error) : DoInstall(request, m_window, error);
        }
        m_error = error;
        PostMessageW(m_window, WM_APP, ok, 0);
    }

    int HitTest(LPARAM point) const
    {
        const POINT at{GET_X_LPARAM(point), GET_Y_LPARAM(point)};
        for (size_t i = 0; i < m_items.size(); ++i)
            if (m_items[i].enabled && PtInRect(&m_items[i].place, at))
                return static_cast<int>(i);
        return -1;
    }

    void Activate(int index)
    {
        if (index < 0 || index >= static_cast<int>(m_items.size()) || !m_items[index].enabled)
            return;
        const std::function<void()> run = m_items[index].run;
        run();
        if (IsWindow(m_window))
            InvalidateRect(m_window, nullptr, FALSE);
    }

    void MoveFocus(int step)
    {
        m_keyboard = true;
        const int count = static_cast<int>(m_items.size());
        for (int i = 0; i < count; ++i) {
            m_focus = (m_focus + step + count) % count;
            if (m_items[m_focus].enabled && m_items[m_focus].stop)
                break;
        }
        InvalidateRect(m_window, nullptr, FALSE);
    }

    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE)
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
        auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        return self ? self->Handle(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT Handle(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        m_window = window;
        switch (message) {
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT info;
                Paint(BeginPaint(window, &info));
                EndPaint(window, &info);
                if (m_removing) {   // opened from Windows' list of apps
                    m_removing = false;
                    Start(true);
                }
                return 0;
            }
            case WM_NCHITTEST: {
                POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(window, &at);
                return HitTest(MAKELPARAM(at.x, at.y)) < 0 ? HTCAPTION : HTCLIENT;   // drag it anywhere
            }
            case WM_MOUSEMOVE:
            case WM_NCMOUSEMOVE: {
                const int hot = message == WM_MOUSEMOVE ? HitTest(lParam) : -1;
                if (hot != m_hot) {
                    m_hot = hot;
                    InvalidateRect(window, nullptr, FALSE);
                }
                return 0;
            }
            case WM_SETCURSOR:
                if (LOWORD(lParam) == HTCLIENT && m_hot >= 0) {
                    SetCursor(LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_HAND)));
                    return TRUE;
                }
                break;
            case WM_LBUTTONUP:
                m_keyboard = false;
                Activate(HitTest(lParam));
                return 0;
            case WM_KEYDOWN:
                if (wParam == VK_TAB || wParam == VK_RIGHT || wParam == VK_DOWN)
                    MoveFocus(GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
                else if (wParam == VK_LEFT || wParam == VK_UP)
                    MoveFocus(-1);
                else if (wParam == VK_SPACE)
                    Activate(m_focus);
                else if (wParam == VK_RETURN)
                    Activate(m_keyboard && m_focus > 0 ? m_focus : static_cast<int>(m_items.size()) - 1);
                else if (wParam == VK_ESCAPE && m_state != Working)
                    DestroyWindow(window);
                return 0;
            case WM_DROPFILES: {
                wchar_t path[MAX_PATH];
                if (m_state == Choosing && DragQueryFileW(reinterpret_cast<HDROP>(wParam), 0, path, MAX_PATH))
                    Choose(path);
                DragFinish(reinterpret_cast<HDROP>(wParam));
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            }
            case WM_TIMER:
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            case WM_APP:
                KillTimer(window, 1);
                m_state = !wParam ? Failed : m_removingNow ? Removed : Done;
                m_result = wParam ? 0 : 1;
                m_focus = 0;
                InvalidateRect(window, nullptr, FALSE);
                SetForegroundWindow(window);
                return 0;
            case WM_CLOSE:
                if (m_state == Working)
                    return 0;
                break;
            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    HWND m_window = nullptr;
    HDC m_dc = nullptr;
    int m_dpi = 96, m_height = 0, m_hot = -1, m_focus = 0, m_result = 0;
    size_t m_theme = 0;
    bool m_picked = false;
    bool m_keyboard = false, m_removing = false, m_removingNow = false, m_waiting = false;
    State m_state = Choosing;
    Scope m_scope = Scope::JustMe;
    std::wstring m_error;
    std::vector<Theme> m_themes;
    std::vector<Candidate> m_found;
    Candidate m_choice;
    std::vector<Item> m_items;
    std::map<std::pair<int, int>, HFONT> m_fonts;
};

struct Options {
    Request request;
    bool silent = false, uninstall = false, filesOnly = false, help = false;
};

Options ParseCommandLine()
{
    Options options;
    int count = 0;
    wchar_t** words = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; i < count; ++i) {
        const std::wstring word = words[i];
        const auto is = [&](const wchar_t* name) { return _wcsicmp(word.c_str(), name) == 0; };
        if (is(L"/S") || is(L"/silent")) options.silent = true;
        else if (is(L"/uninstall")) options.uninstall = true;
        else if (is(L"/all")) options.request.scope = Scope::Everyone;
        else if (is(L"/files")) options.filesOnly = true;
        else if (is(L"/?") || is(L"/help")) options.help = true;
        else if (_wcsnicmp(word.c_str(), L"/dir=", 5) == 0) options.request.folder = word.substr(5);
        else if (_wcsnicmp(word.c_str(), L"/theme=", 7) == 0) options.request.theme = word.substr(7);
    }
    LocalFree(words);
    return options;
}

/// Exit codes: 0 done, 1 failed, 2 no usable Code::Blocks, 3 Code::Blocks is running.
int RunSilently(Options options)
{
    if (options.request.folder.empty()) {
        const std::vector<std::wstring> found = FindCodeBlocks();
        if (found.empty())
            return 2;
        options.request.folder = found.front();
    }
    std::wstring error;
    if (options.uninstall) {
        if (IsRunning(options.request.folder))
            return 3;
        return (options.filesOnly ? RemoveFiles(options.request.folder, options.request.scope, error) : DoRemove(options.request.folder, nullptr, error)) ? 0 : 1;
    }
    const Candidate candidate = Inspect(options.request.folder);
    if (candidate.state != Candidate::Ready)
        return 2;
    options.request.folder = candidate.folder;
    if (IsRunning(candidate.folder))
        return 3;
    return (options.filesOnly ? InstallFiles(options.request, error) : DoInstall(options.request, nullptr, error)) ? 0 : 1;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const Options options = ParseCommandLine();
    if (options.help) {
        MessageBoxW(nullptr, L"/S\t\tinstall without a window\n/dir=\"C:\\...\"\tfolder of codeblocks.exe\n/all\t\tfor everyone on this PC\n/theme=name\tstarting theme\n/uninstall\t\tremove",
                    L"UI Reforged Setup", MB_OK | MB_ICONINFORMATION);
        return 0;
    }
    if (options.silent)
        return RunSilently(options);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &input, nullptr);
    int result = 1;
    {
        Window window;
        result = window.Run(options.request, options.uninstall);
    }
    Gdiplus::GdiplusShutdown(token);
    CoUninitialize();
    return result;
}
