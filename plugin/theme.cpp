#include "sdk.h"
#include "theme.h"
#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/tokenzr.h>
#include <wx/wfstream.h>
#include <wx/zipstrm.h>
#include <wx/msw/wrapwin.h>
#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <memory>

namespace reforged {

namespace {

double Luminance(const wxColour& c)
{
    auto channel = [](int value) {
        const double v = value / 255.0;
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(c.Red()) + 0.7152 * channel(c.Green()) + 0.0722 * channel(c.Blue());
}

/// No theme or icon is anywhere near this large.
constexpr size_t MostBytes = 256 * 1024;

std::string ReadAll(wxInputStream& stream)
{
    std::string content;
    char buffer[4096];
    while (stream.CanRead() && content.size() < MostBytes) {
        stream.Read(buffer, sizeof buffer);
        if (!stream.LastRead())
            break;
        content.append(buffer, stream.LastRead());
    }
    return content;
}

/// "My Theme!" becomes "my-theme".
wxString Slug(const wxString& name)
{
    wxString slug;
    for (const wxUniChar c : name.Lower())
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            slug << c;
        else if (!slug.empty() && slug.Last() != '-')
            slug << '-';
    while (!slug.empty() && slug.Last() == '-')
        slug.RemoveLast();
    return slug.empty() ? wxString("my-theme") : slug.Left(40);
}

/// Hue, saturation and lightness from 0 to 1.
wxColour Hsl(double h, double s, double l)
{
    h -= std::floor(h);
    s = std::max(0.0, std::min(1.0, s));
    l = std::max(0.0, std::min(1.0, l));
    const auto channel = [&](double n) {
        const double k = std::fmod(n + h * 12, 12.0);
        return static_cast<unsigned char>(std::lround(255 * (l - s * std::min(l, 1 - l) * std::max(-1.0, std::min({k - 3, 9 - k, 1.0})))));
    };
    return wxColour(channel(0), channel(8), channel(4));
}

void ToHsl(const wxColour& c, double& h, double& s, double& l)
{
    const double r = c.Red() / 255.0, g = c.Green() / 255.0, b = c.Blue() / 255.0;
    const double high = std::max({r, g, b}), low = std::min({r, g, b}), span = high - low;
    l = (high + low) / 2;
    s = span == 0 ? 0 : span / (1 - std::fabs(2 * l - 1));
    h = span == 0 ? 0 : high == r ? std::fmod((g - b) / span + 6, 6.0) : high == g ? (b - r) / span + 2 : (r - g) / span + 4;
    h /= 6;
}

bool WriteText(const wxString& path, const wxString& text)
{
    wxFFile file(path, "wb");
    return file.IsOpened() && file.Write(text, wxConvUTF8) && file.Close();
}

/// The settings that travel with a shared setup.
const std::pair<const char*, int Look::*> Shared[] = {
    {"corners", &Look::corners}, {"text_size", &Look::textSize}, {"icon_weight", &Look::iconWeight}, {"rail", &Look::rail},
    {"glass_clear", &Look::glassClear}, {"glass_blur", &Look::glassBlur}, {"glass_bend", &Look::glassBend}, {"motion", &Look::motion},
    {"menu_speed", &Look::menuSpeed}, {"window_speed", &Look::windowSpeed}, {"panel_speed", &Look::panelSpeed}, {"control_speed", &Look::controlSpeed}};
const std::pair<const char*, bool Look::*> SharedSwitches[] = {{"compact", &Look::compact}, {"plain_icons", &Look::plainIcons}, {"glass", &Look::glass}, {"glint", &Look::glint}};

void Tame(Look& look)
{
    look.corners = std::max(0, std::min(2, look.corners));
    look.textSize = std::max(80, std::min(150, look.textSize));
    look.iconWeight = std::max(0, std::min(2, look.iconWeight));
    look.rail = std::max(0, std::min(2, look.rail));
    for (int Look::*part : {&Look::glassClear, &Look::glassBlur, &Look::glassBend})
        look.*part = std::max(0, std::min(100, look.*part));
    look.motion = std::max(0, std::min(2, look.motion));
    for (int Look::*speed : {&Look::menuSpeed, &Look::windowSpeed, &Look::panelSpeed, &Look::controlSpeed})
        look.*speed = std::max(0, std::min(3, look.*speed));
}

} // namespace

const std::vector<Field>& Fields()
{
    static const std::vector<Field> fields = {
        {"chrome", "Top bar and rail", "Window", &Theme::chrome}, {"panel", "Side panels", "Window", &Theme::panel},
        {"editor", "Code background", "Window", &Theme::editor}, {"raised", "Buttons", "Window", &Theme::raised},
        {"line", "Borders", "Window", &Theme::line}, {"text", "Text", "Window", &Theme::text},
        {"muted", "Quiet text", "Window", &Theme::muted}, {"accent", "Accent", "Window", &Theme::accent},
        {"on_accent", "Text on accent", "Window", &Theme::onAccent}, {"selection", "Selection", "Window", &Theme::selection},
        {"red", "Errors", "Signals", &Theme::red}, {"green", "Run and success", "Signals", &Theme::green},
        {"yellow", "Warnings", "Signals", &Theme::yellow}, {"blue", "Information", "Signals", &Theme::blue},
        {"comment", "Comments", "Code", &Theme::comment}, {"doc", "Doc comments", "Code", &Theme::doc},
        {"keyword", "Keywords", "Code", &Theme::keyword}, {"type", "Types", "Code", &Theme::type},
        {"string", "Strings", "Code", &Theme::string}, {"character", "Characters", "Code", &Theme::character},
        {"number", "Numbers", "Code", &Theme::number}, {"preprocessor", "Preprocessor", "Code", &Theme::preprocessor},
        {"operator", "Operators", "Code", &Theme::op}, {"function", "Functions", "Code", &Theme::function}};
    return fields;
}

Demand DemandFor(const Field& field)
{
    // The same limits as in tools/check_themes.py.
    const wxString key = field.key;
    if (key == "text")
        return {&Theme::editor, "the code background", 4.5};
    if (key == "muted")
        return {&Theme::panel, "side panels", 4.5};
    if (key == "accent")
        return {&Theme::panel, "side panels", 3.0};
    if (key == "on_accent")
        return {&Theme::accent, "the accent", 4.5};
    if (key == "comment" || key == "doc" || wxString(field.group) == "Signals")
        return {&Theme::editor, "the code background", 3.0};
    if (wxString(field.group) == "Code")
        return {&Theme::editor, "the code background", 4.5};
    return {};
}

void Derive(Theme& t)
{
    double h, s, l, ah, as, al;
    ToHsl(t.editor, h, s, l);
    ToHsl(t.accent, ah, as, al);
    t.dark = Luminance(t.editor) < 0.18;
    if (s < 0.03)
        h = ah;   // a gray background takes a hint of the accent
    const double tint = std::min(0.5, s), up = t.dark ? 1 : -1;
    const auto surface = [&](double step) { return Hsl(h, tint, l + step); };
    t.chrome = surface(t.dark ? -std::min(0.05, l * 0.4) : -0.05);
    t.panel = surface(t.dark ? -std::min(0.025, l * 0.2) : -0.022);
    t.raised = surface(up * (t.dark ? 0.07 : 0.085));
    t.line = surface(up * (t.dark ? 0.11 : 0.14));
    t.text = Readable(Hsl(h, std::min(0.25, tint + 0.05), t.dark ? 0.88 : 0.15), t.editor, 9.0);
    t.muted = Readable(Hsl(h, std::min(0.16, tint + 0.04), t.dark ? 0.64 : 0.41), t.panel, 4.8);
    t.selection = Mix(t.editor, t.accent, t.dark ? 0.32 : 0.24);
    t.onAccent = Contrast(*wxWHITE, t.accent) >= 4.5 ? *wxWHITE : wxColour(14, 16, 20);

    const double strength = std::max(0.45, std::min(0.85, as)), light = t.dark ? 0.72 : 0.36;
    const auto ink = [&](double hue, double saturation) { return Readable(Hsl(hue, saturation, light), t.editor, 4.8); };
    t.red = ink(0.01, 0.78);
    t.green = ink(0.37, 0.5);
    t.yellow = ink(0.115, 0.7);
    t.blue = ink(0.59, 0.75);
    t.comment = Readable(Hsl(h, 0.1, t.dark ? 0.55 : 0.48), t.editor, 4.0);
    t.doc = Mix(t.comment, t.green, 0.35);
    // Code colours keep fixed distances from the accent, so they differ from each other in any theme.
    t.keyword = Readable(t.accent, t.editor, 4.8);
    t.type = ink(ah + 0.45, strength * 0.7);
    t.string = ink(ah + 0.22, strength * 0.75);
    t.character = Readable(Mix(t.string, t.text, 0.3), t.editor, 4.8);
    t.number = ink(ah + 0.72, strength * 0.8);
    t.preprocessor = ink(ah + 0.86, strength * 0.65);
    t.op = Readable(Mix(t.text, t.muted, 0.35), t.editor, 4.8);
    t.function = ink(ah + 0.09, strength);
}

wxColour Theme::ChromeText() const { return Readable(text, chrome, 7.0); }
wxColour Theme::ChromeMuted() const { return Mix(ChromeText(), chrome, 0.28); }
wxColour Theme::ChromeAccent() const { return Contrast(accent, chrome) >= 3.0 ? accent : ChromeText(); }

wxColour Mix(const wxColour& a, const wxColour& b, double t)
{
    auto mix = [t](int x, int y) { return static_cast<unsigned char>(std::lround(x + (y - x) * t)); };
    return wxColour(mix(a.Red(), b.Red()), mix(a.Green(), b.Green()), mix(a.Blue(), b.Blue()));
}

double Contrast(const wxColour& a, const wxColour& b)
{
    const double la = Luminance(a), lb = Luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

wxColour Readable(const wxColour& ink, const wxColour& paper, double ratio)
{
    const wxColour target = Luminance(paper) < 0.18 ? *wxWHITE : *wxBLACK;
    wxColour result = ink;
    for (double t = 0.1; t <= 1.001 && Contrast(result, paper) < ratio; t += 0.1)
        result = Mix(ink, target, t);
    return result;
}

void Look::Load()
{
    ConfigManager* cfg = Manager::Get()->GetConfigManager("reforged");
    theme = cfg->Read("/theme", theme);
    accent = cfg->Read("/accent", accent);
    corners = cfg->ReadInt("/corners", corners);
    compact = cfg->ReadBool("/compact", compact);
    shell = cfg->ReadBool("/shell", shell);
    titleBar = cfg->ReadBool("/title_bar", titleBar);
    editorColours = cfg->ReadBool("/editor_colours", editorColours);
    scrollBars = cfg->ReadBool("/scroll_bars", scrollBars);
    font = cfg->Read("/font", font);
    textSize = cfg->ReadInt("/text_size", textSize);
    iconWeight = cfg->ReadInt("/icon_weight", iconWeight);
    plainIcons = cfg->ReadBool("/plain_icons", plainIcons);
    ownIcons = cfg->ReadBool("/own_icons", ownIcons);
    glint = cfg->ReadBool("/glint", glint);
    rail = cfg->ReadInt("/rail", rail);
    for (const auto& setting : Shared)
        this->*setting.second = cfg->ReadInt(wxString("/") + setting.first, this->*setting.second);
    glass = cfg->ReadBool("/glass", glass);
    Tame(*this);
}

void Look::Save() const
{
    ConfigManager* cfg = Manager::Get()->GetConfigManager("reforged");
    cfg->Write("/theme", theme);
    cfg->Write("/accent", accent);
    cfg->Write("/corners", corners);
    cfg->Write("/compact", compact);
    cfg->Write("/shell", shell);
    cfg->Write("/title_bar", titleBar);
    cfg->Write("/editor_colours", editorColours);
    cfg->Write("/scroll_bars", scrollBars);
    cfg->Write("/font", font);
    cfg->Write("/text_size", textSize);
    cfg->Write("/icon_weight", iconWeight);
    cfg->Write("/plain_icons", plainIcons);
    cfg->Write("/own_icons", ownIcons);
    cfg->Write("/glint", glint);
    cfg->Write("/rail", rail);
    for (const auto& setting : Shared)
        cfg->Write(wxString("/") + setting.first, this->*setting.second);
    cfg->Write("/glass", glass);
}

Library& Library::Get()
{
    static Library library;
    return library;
}

wxString Library::UserFolder() const
{
    return ConfigManager::GetFolder(sdConfig) + wxFILE_SEP_PATH + "reforged";
}

/// A .theme file is a small INI file; unknown keys are ignored so that old builds read new themes.
bool Library::Parse(const wxString& id, const wxString& source, Theme& theme)
{
    std::map<wxString, wxString> values;
    wxStringTokenizer lines(source, "\r\n");
    while (lines.HasMoreTokens()) {
        wxString line = lines.GetNextToken().Trim(false).Trim();
        if (!line.empty() && line[0] == 0xFEFF)
            line.erase(0, 1);
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[')
            continue;
        wxString value;
        const wxString key = line.BeforeFirst('=', &value).Trim().Lower();
        value.Trim(false).Replace("\t", " ");
        const size_t comment = value.find(" #");   // colours start with #, comments follow a space
        values[key] = value.Left(comment == wxString::npos ? value.length() : comment).Trim();
    }

    theme.id = id;
    theme.name = (values["name"].empty() ? id : values["name"]).Left(60);
    theme.author = values["author"].Left(60);
    theme.tagline = values["tagline"].Left(80);
    theme.dark = values["kind"].Lower() != "light";
    long order = 1000;
    if (values["order"].ToLong(&order))
        theme.order = order;
    for (const Field& field : Fields()) {
        wxColour colour;
        if (!colour.Set(values[field.key]))
            return false;
        theme.*field.colour = wxColour(colour.Red(), colour.Green(), colour.Blue());
    }
    return true;
}

wxString Library::Source(const Theme& theme)
{
    wxString text;
    text << "# " << theme.name << ", a theme for UI Reforged (Code::Blocks).\n[theme]\nname    = " << theme.name << "\nauthor  = " << theme.author
         << "\ntagline = " << theme.tagline << "\nkind    = " << (theme.dark ? "dark" : "light") << "\n";
    wxString group;
    for (const Field& field : Fields()) {
        if (group != field.group) {
            group = field.group;
            text << "\n[" << (group == "Window" ? "ui" : group == "Code" ? "syntax" : "signals") << "]\n";
        }
        text << wxString::Format("%-12s = ", field.key) << (theme.*field.colour).GetAsString(wxC2S_HTML_SYNTAX).Lower() << "\n";
    }
    return text;
}

void Library::Put(const Theme& theme)
{
    const auto same = std::find_if(m_themes.begin(), m_themes.end(), [&](const Theme& t) { return t.id == theme.id; });
    if (same != m_themes.end())
        *same = theme;
    else
        m_themes.push_back(theme);
    Sort();
}

void Library::Sort()
{
    std::stable_sort(m_themes.begin(), m_themes.end(), [](const Theme& a, const Theme& b) {
        return a.order != b.order ? a.order < b.order : a.name.CmpNoCase(b.name) < 0;
    });
}

wxString Library::FreeId(const wxString& name) const
{
    const wxString base = Slug(name);
    wxString id = base;
    for (int number = 2; Find(id) || wxFileExists(UserFolder() + "\\" + id + ".theme"); ++number)
        id = base + wxString::Format("-%d", number);
    return id;
}

bool Library::Save(Theme& theme)
{
    wxFileName::Mkdir(UserFolder(), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
    if (theme.path.empty()) {
        theme.id = FreeId(theme.name);
        theme.path = UserFolder() + "\\" + theme.id + ".theme";
        theme.order = 1000;
    }
    if (!WriteText(theme.path, Source(theme)))
        return false;
    Put(theme);
    return true;
}

Library::Import Library::TakeText(const wxString& source, const wxString& name)
{
    Import result;
    Theme theme;
    if (!Parse("", source, theme)) {
        result.error = "\"" + name + "\" is not a complete theme: a colour is missing or mistyped.";
        return result;
    }
    if (theme.name.empty())
        theme.name = name;
    for (const Theme& known : m_themes)   // taken in before
        if (known.name == theme.name && std::all_of(Fields().begin(), Fields().end(), [&](const Field& f) { return known.*f.colour == theme.*f.colour; })) {
            result.themes.push_back(known.id);
            return result;
        }
    if (Save(theme))
        result.themes.push_back(theme.id);
    else
        result.error = "The theme could not be written to\n" + UserFolder();
    return result;
}

Library::Import Library::Take(const wxString& path)
{
    const wxFileName file(path);
    wxFFileInputStream stream(path);
    Import result;
    if (!stream.IsOk()) {
        result.error = "\"" + file.GetFullName() + "\" could not be read.";
        return result;
    }
    if (file.GetExt().Lower() != "zip") {
        const std::string content = ReadAll(stream);
        return TakeText(wxString::FromUTF8(content.data(), content.size()), file.GetName());
    }

    wxZipInputStream zip(stream);
    const wxString icons = UserFolder() + "\\icons";
    while (std::unique_ptr<wxZipEntry> entry{zip.GetNextEntry()}) {
        // Only the last part of the name counts: nothing can end up outside our folder.
        const wxFileName inner(entry->GetName());
        const wxString kind = inner.GetExt().Lower();
        if (entry->IsDir() || (kind != "theme" && kind != "svg" && inner.GetFullName() != "look.ini"))
            continue;
        const std::string content = ReadAll(zip);
        const wxString text = wxString::FromUTF8(content.data(), content.size());
        if (kind == "theme") {
            const Import one = TakeText(text, inner.GetName());
            result.themes.insert(result.themes.end(), one.themes.begin(), one.themes.end());
            if (result.error.empty())
                result.error = one.error;
        } else if (kind == "svg") {
            const std::string name = inner.GetName().ToStdString();
            if (content.size() >= MostBytes || (!Icon(name) && name != "logo"))   // icons nothing asks for are of no use
                continue;
            wxFileName::Mkdir(icons, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
            result.icons += WriteText(icons + "\\" + inner.GetName() + ".svg", text);
        } else {
            wxStringTokenizer lines(text, "\r\n");
            Look& look = CurrentLook();
            while (lines.HasMoreTokens()) {
                wxString value;
                const wxString key = lines.GetNextToken().BeforeFirst('=', &value).Trim();
                long number = 0;
                if (!value.Trim(false).Trim().ToLong(&number))
                    continue;
                for (const auto& setting : Shared)
                    if (key == setting.first)
                        look.*setting.second = number;
                for (const auto& setting : SharedSwitches)
                    if (key == setting.first)
                        look.*setting.second = number != 0;
                result.look = true;
            }
            Tame(look);
        }
    }
    if (result.icons) {
        CurrentLook().ownIcons = true;
        Load();
    }
    if (result.themes.empty() && !result.icons && !result.look && result.error.empty())
        result.error = "\"" + file.GetFullName() + "\" holds no themes or icons for UI Reforged.";
    return result;
}

bool Library::Export(const Theme& theme, const wxString& path) const
{
    if (wxFileName(path).GetExt().Lower() != "zip")
        return WriteText(path, Source(theme));
    wxFFileOutputStream file(path);
    if (!file.IsOk())
        return false;
    wxZipOutputStream zip(file);
    const auto put = [&zip](const wxString& name, const std::string& content) {
        return zip.PutNextEntry(name) && zip.WriteAll(content.data(), content.size());
    };
    bool fine = put(Slug(theme.name) + ".theme", Source(theme).ToStdString(wxConvUTF8));
    if (CurrentLook().ownIcons)
        for (const std::string& name : m_ownIcons)
            fine = fine && put("icons/" + wxString::FromUTF8(name.c_str()) + ".svg", *Icon(name));
    wxString look;
    for (const auto& setting : Shared)
        look << setting.first << " = " << CurrentLook().*setting.second << "\n";
    for (const auto& setting : SharedSwitches)
        look << setting.first << " = " << (CurrentLook().*setting.second ? 1 : 0) << "\n";
    return fine && put("look.ini", look.ToStdString()) && zip.Close() && file.Close();
}

bool Library::IsOwnIcon(const std::string& name) const
{
    return CurrentLook().ownIcons && std::find(m_ownIcons.begin(), m_ownIcons.end(), name) != m_ownIcons.end();
}

bool Library::Remove(const wxString& id)
{
    const Theme* theme = Find(id);
    if (!theme || theme->path.empty())
        return false;
    std::wstring name = theme->path.ToStdWstring();
    name.append(2, L'\0');   // a list with one entry
    SHFILEOPSTRUCTW job{};
    job.wFunc = FO_DELETE;
    job.pFrom = name.c_str();
    job.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    if (SHFileOperationW(&job) != 0 || wxFileExists(theme->path))
        return false;
    Load();   // a shipped theme of the same name comes back
    return true;
}

void Library::AddFile(const wxString& name, const std::string& content, bool own)
{
    const wxFileName file(name);
    const wxString kind = file.GetExt().Lower();
    if (kind == "svg") {
        const std::string icon = file.GetName().ToStdString();
        if (own)
            m_ownIcons.push_back(icon);
        if (!own || CurrentLook().ownIcons)
            m_icons[icon] = content;
    } else if (kind == "theme") {
        Theme theme;
        if (!Parse(file.GetName(), wxString::FromUTF8(content.data(), content.size()), theme)) {
            Manager::Get()->GetLogManager()->LogWarning("UI Reforged: " + name + " is missing a colour; skipped.");
            return;
        }
        if (own)
            theme.path = name;
        Put(theme);
    }
}

void Library::Load()
{
    m_themes.clear();
    m_icons.clear();
    m_ownIcons.clear();
    const wxString archive = ConfigManager::LocateDataFile("UIReforged.zip", sdDataUser | sdDataGlobal);
    if (!archive.empty()) {
        wxFFileInputStream file(archive);
        wxZipInputStream zip(file);
        while (std::unique_ptr<wxZipEntry> entry{zip.GetNextEntry()})
            if (!entry->IsDir())
                AddFile(entry->GetName(), ReadAll(zip), false);
    }

    // The user's own files win over the shipped ones.
    const wxString folder = UserFolder();
    if (wxDirExists(folder)) {
        wxArrayString files;
        wxDir::GetAllFiles(folder, &files);
        for (const wxString& path : files) {
            wxFFileInputStream stream(path);
            if (stream.IsOk())
                AddFile(path, ReadAll(stream), true);
        }
    }
}

const Theme* Library::Find(const wxString& id) const
{
    for (const Theme& theme : m_themes)
        if (theme.id == id)
            return &theme;
    return nullptr;
}

const std::string* Library::Icon(const std::string& name) const
{
    const auto it = m_icons.find(name);
    return it == m_icons.end() ? nullptr : &it->second;
}

Theme& Current()
{
    static Theme theme;
    return theme;
}

Look& CurrentLook()
{
    static Look look;
    return look;
}

} // namespace reforged
