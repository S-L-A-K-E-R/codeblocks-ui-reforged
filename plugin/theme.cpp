#include "sdk.h"
#include "theme.h"
#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/tokenzr.h>
#include <wx/wfstream.h>
#include <wx/zipstrm.h>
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

/// A .theme file is a small INI file; unknown keys are ignored so that old builds read new themes.
bool ParseTheme(const wxString& id, const wxString& source, Theme& theme)
{
    std::map<wxString, wxString> values;
    wxStringTokenizer lines(source, "\r\n");
    while (lines.HasMoreTokens()) {
        wxString line = lines.GetNextToken().Trim(false).Trim();
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[')
            continue;
        wxString value;
        const wxString key = line.BeforeFirst('=', &value).Trim().Lower();
        value.Trim(false).Replace("\t", " ");
        const size_t comment = value.find(" #");   // colours start with #, comments follow a space
        values[key] = value.Left(comment == wxString::npos ? value.length() : comment).Trim();
    }

    theme.id = id;
    theme.name = values["name"].empty() ? id : values["name"];
    theme.author = values["author"];
    theme.tagline = values["tagline"];
    theme.dark = values["kind"].Lower() != "light";
    long order = 1000;
    if (values["order"].ToLong(&order))
        theme.order = order;

    const std::pair<const char*, wxColour*> fields[] = {
        {"chrome", &theme.chrome}, {"panel", &theme.panel}, {"editor", &theme.editor},
        {"raised", &theme.raised}, {"line", &theme.line}, {"text", &theme.text},
        {"muted", &theme.muted}, {"accent", &theme.accent}, {"on_accent", &theme.onAccent},
        {"selection", &theme.selection}, {"red", &theme.red}, {"green", &theme.green},
        {"yellow", &theme.yellow}, {"blue", &theme.blue}, {"comment", &theme.comment},
        {"doc", &theme.doc}, {"keyword", &theme.keyword}, {"type", &theme.type},
        {"string", &theme.string}, {"character", &theme.character}, {"number", &theme.number},
        {"preprocessor", &theme.preprocessor}, {"operator", &theme.op}, {"function", &theme.function},
    };
    for (const auto& field : fields) {
        wxColour colour;
        if (!colour.Set(values[field.first]))
            return false;
        *field.second = colour;
    }
    return true;
}

std::string ReadAll(wxInputStream& stream)
{
    std::string content;
    char buffer[4096];
    while (stream.CanRead()) {
        stream.Read(buffer, sizeof buffer);
        if (!stream.LastRead())
            break;
        content.append(buffer, stream.LastRead());
    }
    return content;
}

} // namespace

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
    corners = std::max(0, std::min(2, cfg->ReadInt("/corners", corners)));
    compact = cfg->ReadBool("/compact", compact);
    shell = cfg->ReadBool("/shell", shell);
    titleBar = cfg->ReadBool("/title_bar", titleBar);
    editorColours = cfg->ReadBool("/editor_colours", editorColours);
    scrollBars = cfg->ReadBool("/scroll_bars", scrollBars);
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

void Library::AddFile(const wxString& name, const std::string& content)
{
    const wxFileName file(name);
    if (file.GetExt() == "svg") {
        m_icons[file.GetName().ToStdString()] = content;
    } else if (file.GetExt() == "theme") {
        Theme theme;
        if (!ParseTheme(file.GetName(), wxString::FromUTF8(content.data(), content.size()), theme)) {
            Manager::Get()->GetLogManager()->LogWarning("UI Reforged: " + name + " is missing a colour; skipped.");
            return;
        }
        auto same = std::find_if(m_themes.begin(), m_themes.end(), [&](const Theme& t) { return t.id == theme.id; });
        if (same != m_themes.end())
            *same = theme;
        else
            m_themes.push_back(theme);
    }
}

void Library::Load()
{
    m_themes.clear();
    m_icons.clear();
    const wxString archive = ConfigManager::LocateDataFile("UIReforged.zip", sdDataUser | sdDataGlobal);
    if (!archive.empty()) {
        wxFFileInputStream file(archive);
        wxZipInputStream zip(file);
        while (std::unique_ptr<wxZipEntry> entry{zip.GetNextEntry()})
            if (!entry->IsDir())
                AddFile(entry->GetName(), ReadAll(zip));
    }

    // The user's own files win over the shipped ones.
    const wxString folder = UserFolder();
    if (wxDirExists(folder)) {
        wxArrayString files;
        wxDir::GetAllFiles(folder, &files);
        for (const wxString& path : files) {
            wxFFileInputStream stream(path);
            if (stream.IsOk())
                AddFile(path, ReadAll(stream));
        }
    }
    std::sort(m_themes.begin(), m_themes.end(), [](const Theme& a, const Theme& b) {
        return a.order != b.order ? a.order < b.order : a.name < b.name;
    });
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
