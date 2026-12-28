// Themes, look settings and colour arithmetic.
#pragma once
#include <wx/colour.h>
#include <wx/string.h>
#include <map>
#include <string>
#include <vector>

namespace reforged {

/// One theme, exactly as written in a .theme file.
struct Theme {
    wxString id, name, author, tagline;
    wxString path;   ///< File in the user's own folder; empty for the shipped themes.
    bool dark = true;
    int order = 1000;
    // Surfaces, from the window chrome inwards.
    wxColour chrome, panel, editor, raised, line, text, muted, accent, onAccent, selection;
    // Signals: errors, success, warnings, information.
    wxColour red, green, yellow, blue;
    // Code.
    wxColour comment, doc, keyword, type, string, character, number, preprocessor, op, function;

    bool IsOk() const { return !id.empty(); }
    wxColour ChromeText() const;    ///< Readable text on the top bar.
    wxColour ChromeMuted() const;   ///< Secondary text on the top bar.
    wxColour ChromeAccent() const;  ///< Accent, or text when the accent would vanish on the chrome.
};

/// The colours of a theme by name, in the order of the file.
struct Field {
    const char* key;
    const char* label;
    const char* group;
    wxColour Theme::*colour;
};
const std::vector<Field>& Fields();

/// Where a colour has to be readable, and how well.
struct Demand {
    wxColour Theme::*paper = nullptr;
    const char* where = "";
    double ratio = 0;
};
Demand DemandFor(const Field& field);

/// Works out all other colours from the background of the code and the accent.
void Derive(Theme& theme);

/// Everything about the look that is independent of the theme.
struct Look {
    enum Corners { Sharp = 0, Soft = 1, Round = 2 };
    enum Rail { Left = 0, Right = 1, Hidden = 2 };
    wxString theme = "cinder";
    wxString accent;            ///< Empty: use the theme's own accent.
    int corners = Soft;
    bool compact = false;
    bool shell = true;          ///< Top bar, activity rail, tidy layout.
    bool titleBar = true;       ///< Merge the window title bar into the top bar.
    bool editorColours = true;  ///< Colour source code from the theme.
    bool scrollBars = true;     ///< Slim themed scroll bars.
    wxString font;              ///< Interface font; empty: the one Windows uses.
    int textSize = 100;         ///< Interface text, in percent.
    int iconWeight = 1;         ///< Icon lines: 0 fine, 1 regular, 2 bold.
    bool plainIcons = false;    ///< One ink instead of two.
    bool ownIcons = true;       ///< Use the icons in the user's folder.
    bool glint = true;          ///< Light passes over the logo at the start and under the mouse.
    int rail = Left;            ///< Side of the activity rail.

    bool glass = true;          ///< Menus and the command palette are made of glass.
    int glassClear = 55;        ///< How much shines through, in percent.
    int glassBlur = 45;         ///< How frosted it is, in percent.
    int glassBend = 60;         ///< How much the edges bend the light, in percent.
    enum Style { Fade = 0, Glide = 1, Spring = 2 };
    int motion = Glide;
    int menuSpeed = 1, windowSpeed = 2, panelSpeed = 2, controlSpeed = 2;   ///< 0 off, 1 quick, 2 normal, 3 slow.

    void Load();
    void Save() const;
    int Radius() const { return corners == Sharp ? 0 : corners == Soft ? 5 : 9; }
};

wxColour Mix(const wxColour& a, const wxColour& b, double amountOfB);
double Contrast(const wxColour& a, const wxColour& b);
/// Moves `ink` towards black or white until it is readable on `paper`.
wxColour Readable(const wxColour& ink, const wxColour& paper, double ratio = 4.5);

/// Files shipped in UIReforged.zip, plus anything in the user's own reforged folder.
class Library {
public:
    static Library& Get();
    void Load();
    /// Reads one theme; false if a colour is missing or mistyped.
    static bool Parse(const wxString& id, const wxString& source, Theme& theme);
    /// The text of a .theme file.
    static wxString Source(const Theme& theme);
    /// Adds or replaces a theme for now, without touching any file.
    void Put(const Theme& theme);
    /// Writes a theme to its file, or to a new one in the user's folder, and loads it.
    bool Save(Theme& theme);
    /// Takes in a .theme file, or a .zip with themes, icons and settings.
    struct Import { std::vector<wxString> themes; int icons = 0; bool look = false; wxString error; };
    Import Take(const wxString& path);
    Import TakeText(const wxString& source, const wxString& name);
    /// Writes the theme alone (.theme) or with the user's icons and settings (.zip).
    bool Export(const Theme& theme, const wxString& path) const;
    /// Moves the user's own theme file to the recycle bin.
    bool Remove(const wxString& id);
    const std::vector<Theme>& Themes() const { return m_themes; }
    const Theme* Find(const wxString& id) const;
    /// SVG source of an icon, or nullptr.
    const std::string* Icon(const std::string& name) const;
    /// Is this one of the user's icons, and are they in use?
    bool IsOwnIcon(const std::string& name) const;
    wxString UserFolder() const;   ///< Where people drop their own .theme and .svg files.
private:
    void AddFile(const wxString& name, const std::string& content, bool own);
    void Sort();
    wxString FreeId(const wxString& name) const;
    std::vector<std::string> m_ownIcons;
    std::vector<Theme> m_themes;
    std::map<std::string, std::string> m_icons;
};

Theme& Current();
Look& CurrentLook();

} // namespace reforged
