// The window around the code: top bar, activity rail, welcome page and layout.
#pragma once
#include <wx/window.h>
#include <functional>
#include <vector>
class wxFrame;
class cbAuiNotebook;

namespace reforged {

class TopBar;
class ActivityRail;
class Welcome;

struct ShellActions {
    std::function<void()> openStudio;
    std::function<void()> openPalette;
    std::function<void(const wxPoint&)> openThemeMenu;
};

class Shell {
public:
    explicit Shell(ShellActions actions);
    ~Shell();
    /// Brings the layout in line with the current look. `first`: tidy Code::Blocks' default toolbars away.
    void Apply();
    void Remove();
    void StepAside();              ///< Closing: leaves only Code::Blocks' own layout, for it to save.
    void StepBack();               ///< Closing was cancelled.
    /// Cheap check run on idle: Code::Blocks rebuilds menus and layouts behind our back.
    void Keep();
    void UpdateArt();              ///< Docking and tab art, after theme or settings changes.
    void RefreshBars();
    TopBar* Bar() const { return m_bar; }
private:
    void HideToolbars();
    void AddBars();
    void UpdateWelcome();
    void CaptionFollowsPage();
    ShellActions m_actions;
    wxFrame* m_frame;
    TopBar* m_bar = nullptr;
    ActivityRail* m_rail = nullptr;
    Welcome* m_welcome = nullptr;
    bool m_aside = false;
};

/// Runs a Code::Blocks menu command by its resource name.
void RunCommand(const char* name);
void RunCommand(int id);
bool CommandEnabled(int id);

} // namespace reforged
