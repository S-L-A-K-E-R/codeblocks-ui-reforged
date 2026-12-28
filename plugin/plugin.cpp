// UI Reforged: themes, icons and a modern layout for Code::Blocks.
// Copyright (C) 2026 S-L-A-K-E-R and contributors. GPL-3.0-or-later, see LICENSE.
#include "sdk.h"
#include "art.h"
#include "editor.h"
#include "motion.h"
#include "native.h"
#include "paint.h"
#include "palette.h"
#include "shell.h"
#include "studio.h"
#include "theme.h"
#include <cbauibook.h>
#include <loggers.h>
#include <logmanager.h>
#include <wx/aui/framemanager.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/menu.h>
#include <wx/sysopt.h>
#include <wx/timer.h>
#include <wx/wupdlock.h>
#include <wx/xrc/xmlres.h>
#include <memory>

namespace reforged {
void DetachAll();
void OnPickTheme(std::function<void(const wxString&)> handler);
}

using namespace reforged;

class ReforgedPlugin : public cbPlugin {
public:
    ~ReforgedPlugin() override;
    void OnAttach() override;
    void OnRelease(bool appShutDown) override;
    void BuildMenu(wxMenuBar* menuBar) override;

private:
    void Start();
    void ApplyLook();
    void PickTheme(const wxString& id);
    void FillThemeMenu();
    void OpenStudio();
    void OpenPalette();
    void OpenThemeMenu(const wxPoint& corner);
    void OnEditor(CodeBlocksEvent& event);
    void OnSaved(CodeBlocksEvent& event);
    void OnIdle(wxIdleEvent& event);
    void OnShow(wxShowEvent& event);
    void OnClose(wxCloseEvent& event);

    void OnMenu(wxCommandEvent& event);
    void OnSettings(CodeBlocksEvent& event);
    static int ThemeId(const Theme& theme) { return wxXmlResource::GetXRCID("reforgedTheme_" + theme.id); }
    wxString StartMarker() const { return Library::Get().UserFolder() + "\\starting"; }

    ArtProvider* m_art = nullptr;
    std::unique_ptr<EditorTheme> m_editors;
    std::unique_ptr<Shell> m_shell;
    wxTimer m_keep;
    bool m_started = false, m_resting = false, m_closing = false;
    const int m_idPalette = wxNewId(), m_idStudio = wxNewId();
    wxMenu* m_themeMenu = nullptr;
    wxString m_menuState, m_applied;
};

namespace {

PluginRegistrant<ReforgedPlugin> registrant("UIReforged");

/// Keeps this library in memory until the program ends, whoever frees it.
HMODULE StayLoaded()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&registrant), &module);
    return module;
}

} // namespace

void ReforgedPlugin::OnAttach()
{
    wxFileName::Mkdir(Library::Get().UserFolder(), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
    if (wxFileExists(StartMarker())) {
        // The last start never finished. Stay out of the way once, so Code::Blocks always opens.
        wxRemoveFile(StartMarker());
        m_resting = true;
        Manager::Get()->GetLogManager()->LogWarning("UI Reforged: the previous start did not finish, so the theme is off this time. Restart Code::Blocks to turn it back on.");
        return;
    }
    wxFile().Create(StartMarker(), true);

    CurrentLook().Load();
    Library::Get().Load();
    // The installer leaves the theme picked there for us.
    const wxString chosen = Library::Get().UserFolder() + "\\first-theme";
    wxFFile file;
    wxString first;
    if (wxFileExists(chosen) && file.Open(chosen) && file.ReadAll(&first) && Library::Get().Find(first.Trim())) {
        CurrentLook().theme = first;
        CurrentLook().accent.clear();
    }
    file.Close();
    if (wxFileExists(chosen))
        wxRemoveFile(chosen);
    if (Library::Get().Themes().empty() || !StartPainting()) {
        wxRemoveFile(StartMarker());
        m_resting = true;
        Manager::Get()->GetLogManager()->LogError("UI Reforged: UIReforged.zip is missing. Please install the plugin again.");
        return;
    }
    wxSystemOptions::SetOption("msw.notebook.themed-background", 0);
    m_editors.reset(new EditorTheme);
    PickTheme("");   // the saved one
    InstallHooks();
    m_art = new ArtProvider;
    wxArtProvider::Push(m_art);

    Manager* manager = Manager::Get();
    using Sink = cbEventFunctor<ReforgedPlugin, CodeBlocksEvent>;
    for (const wxEventType type : {cbEVT_EDITOR_OPEN, cbEVT_EDITOR_ACTIVATED, cbEVT_EDITOR_SPLIT})
        manager->RegisterEventSink(type, new Sink(this, &ReforgedPlugin::OnEditor));
    manager->RegisterEventSink(cbEVT_EDITOR_SAVE, new Sink(this, &ReforgedPlugin::OnSaved));
    manager->RegisterEventSink(cbEVT_SETTINGS_CHANGED, new Sink(this, &ReforgedPlugin::OnSettings));
    if (Manager::IsAppStartedUp()) {
        manager->GetAppFrame()->CallAfter([this] { Start(); });
    } else {
        manager->RegisterEventSink(cbEVT_APP_STARTUP_DONE, new Sink(this, &ReforgedPlugin::OnSettings));
        manager->GetAppFrame()->Bind(wxEVT_SHOW, &ReforgedPlugin::OnShow, this);   // the first thing on screen is already ours
        AwaitFirstShow(static_cast<HWND>(manager->GetAppFrame()->GetHWND()));
    }

    m_keep.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { if (m_shell && m_started) m_shell->Keep(); });
    manager->GetAppFrame()->Bind(wxEVT_IDLE, &ReforgedPlugin::OnIdle, this);
    manager->GetAppFrame()->Bind(wxEVT_MENU, &ReforgedPlugin::OnMenu, this);
    manager->GetAppFrame()->Bind(wxEVT_CLOSE_WINDOW, &ReforgedPlugin::OnClose, this);
}

void ReforgedPlugin::Start()
{
    if (m_started || m_resting || !m_editors)
        return;
    m_started = true;
    // Other plugins pushed their icons after us; go back to the top.
    wxArtProvider::Remove(m_art);
    wxArtProvider::Push(m_art);
    PatchModules();

    ShellActions actions;
    actions.openStudio = [this] { OpenStudio(); };
    actions.openPalette = [this] { OpenPalette(); };
    actions.openThemeMenu = [this](const wxPoint& corner) { OpenThemeMenu(corner); };
    m_shell.reset(new Shell(actions));
    OnPickTheme([this](const wxString& id) { Manager::Get()->GetAppFrame()->CallAfter([this, id] { PickTheme(id); }); });
    ApplyLook();
    // The main window, plus helpers that existed before us, such as the shared tooltip.
    EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM) -> BOOL {
        AttachTree(window);
        return TRUE;
    }, 0);
    ApplyLook();
    Manager::Get()->GetAppFrame()->CallAfter([this] { wxRemoveFile(StartMarker()); });
}

/// The studio adds and removes themes while the menu exists.
void ReforgedPlugin::FillThemeMenu()
{
    const auto& themes = Library::Get().Themes();
    wxString state;
    for (const Theme& theme : themes)
        state << theme.id << '=' << theme.name << '\n';
    if (state != m_menuState) {
        m_menuState = state;
        while (m_themeMenu->GetMenuItemCount() > 2)   // all but the separator and the studio
            m_themeMenu->Destroy(m_themeMenu->FindItemByPosition(0));
        for (size_t i = 0; i < themes.size(); ++i)
            m_themeMenu->InsertRadioItem(i, ThemeId(themes[i]), wxControl::EscapeMnemonics(themes[i].name), themes[i].tagline);
    }
    for (const Theme& theme : themes)
        if (wxMenuItem* item = m_themeMenu->FindItem(ThemeId(theme)))
            item->Check(theme.id == Current().id);
}

void ReforgedPlugin::PickTheme(const wxString& id)
{
    Look& look = CurrentLook();
    if (!id.empty()) {
        look.theme = id;
        look.accent.clear();
    }
    ApplyLook();
}

/// Everything visible follows from CurrentLook(); call this after any change to it.
void ReforgedPlugin::ApplyLook()
{
    Look& look = CurrentLook();
    const Theme* theme = Library::Get().Find(look.theme);
    if (!theme) {
        theme = &Library::Get().Themes().front();
        look.theme = theme->id;
    }
    Current() = *theme;
    if (!look.accent.empty()) {
        Theme& t = Current();
        t.accent = wxColour(look.accent);
        t.onAccent = Contrast(*wxWHITE, t.accent) > Contrast(*wxBLACK, t.accent) ? *wxWHITE : wxColour(16, 18, 22);
    }
    if (!m_started)
        return;
    look.Save();

    // While someone drags a colour, every step has to show at once.
    const bool dragging = look.theme == "reforged-draft" && m_applied == look.theme;
    m_applied = look.theme;
    std::unique_ptr<Dissolve> change;
    if (!dragging)
        change.reset(new Dissolve(static_cast<HWND>(Manager::Get()->GetAppFrame()->GetHWND()), Motion::Panels));
    {
        wxWindowUpdateLocker freeze(Manager::Get()->GetAppFrame());
        m_editors->Apply();
        DressLogs();
        RestyleAll();
        m_shell->Apply();
        m_shell->RefreshBars();
        if (m_themeMenu)
            FillThemeMenu();
    }
    if (change)   // the new picture has to be ready before the old one fades
        EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM) -> BOOL {
            if (IsWindowVisible(window))
                RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
            return TRUE;
        }, 0);
}

void ReforgedPlugin::OnEditor(CodeBlocksEvent& event)
{
    event.Skip();
    if (!m_started)
        return;
    EditorBase* editor = event.GetEditor();
    if (editor && editor->IsBuiltinEditor())
        m_editors->Style(static_cast<cbEditor*>(editor));
}

/// Whoever edits a theme as text sees it with every save.
void ReforgedPlugin::OnSaved(CodeBlocksEvent& event)
{
    event.Skip();
    EditorBase* editor = event.GetEditor();
    if (!m_started || !editor)
        return;
    const wxFileName file(editor->GetFilename());
    if (file.GetExt().Lower() != "theme" || !file.GetFullPath().Lower().StartsWith(Library::Get().UserFolder().Lower()))
        return;
    wxFFile stream;
    wxString text;
    Theme theme;
    if (!stream.Open(file.GetFullPath()) || !stream.ReadAll(&text) || !Library::Parse(file.GetName(), text, theme)) {
        Manager::Get()->GetLogManager()->LogWarning("UI Reforged: " + file.GetFullName() + " is missing a colour, or one is mistyped; the window stays as it is.");
        return;
    }
    Manager::Get()->GetAppFrame()->CallAfter([this] {
        Library::Get().Load();
        ApplyLook();
    });
}

void ReforgedPlugin::OnShow(wxShowEvent& event)
{
    event.Skip();
    if (event.IsShown() && event.GetEventObject() == Manager::Get()->GetAppFrame())
        Start();
}

void ReforgedPlugin::OnClose(wxCloseEvent& event)
{
    if (m_closing || !m_shell) {
        event.Skip();
        return;
    }
    m_closing = true;
    m_shell->StepAside();
    Manager::Get()->GetAppFrame()->ProcessWindowEvent(event);   // Code::Blocks' own handler
    if (Manager::IsAppShuttingDown())
        return;   // this object is gone
    m_closing = false;
    m_shell->StepBack();
}

void ReforgedPlugin::OnIdle(wxIdleEvent& event)
{
    // Idle events come in bursts; one look at the layout per burst is enough.
    if (m_started && !m_keep.IsRunning())
        m_keep.StartOnce(120);
    event.Skip();
}

void ReforgedPlugin::OnMenu(wxCommandEvent& event)
{
    if (event.GetId() == m_idPalette)
        return OpenPalette();
    if (event.GetId() == m_idStudio)
        return OpenStudio();
    for (const Theme& theme : Library::Get().Themes())
        if (event.GetId() == ThemeId(theme))
            return PickTheme(wxString(theme.id));
    event.Skip();
}

void ReforgedPlugin::OnSettings(CodeBlocksEvent& event)
{
    event.Skip();
    if (event.GetEventType() == cbEVT_APP_STARTUP_DONE) {
        Manager::Get()->GetAppFrame()->CallAfter([this] {
            if (m_started)
                ApplyLook();   // whatever other plugins added while starting
            else
                Start();
        });
        return;
    }
    if (!m_started)
        return;
    // The settings dialogs write to the shared colour registry and swap tab styles; fold their
    // changes into the user's own settings, then dress everything again.
    Manager::Get()->GetAppFrame()->CallAfter([this] {
        m_editors->Reconcile();
        ApplyLook();
    });
}

void ReforgedPlugin::BuildMenu(wxMenuBar* menuBar)
{
    if (m_resting || !m_editors)
        return;
    const int view = menuBar->FindMenu(_("&View"));
    if (view == wxNOT_FOUND)
        return;
    wxMenu* menu = menuBar->GetMenu(view);
    m_themeMenu = new wxMenu;
    m_menuState.clear();
    m_themeMenu->AppendSeparator();
    m_themeMenu->Append(m_idStudio, "Theme studio...\tCtrl+Shift+T", "Choose, edit and share themes");
    FillThemeMenu();
    menu->Insert(0, m_idPalette, "Command palette\tCtrl+Shift+P", "Search every command and file");
    menu->Insert(1, wxID_ANY, "Theme", m_themeMenu);
    menu->InsertSeparator(2);
}

void ReforgedPlugin::OpenPalette()
{
    ShowPalette([this](const wxString& id) { PickTheme(id); });
}

void ReforgedPlugin::OpenStudio()
{
    ShowStudio([this] { ApplyLook(); });
}

void ReforgedPlugin::OpenThemeMenu(const wxPoint& corner)
{
    wxFrame* frame = Manager::Get()->GetAppFrame();
    wxMenu menu;
    const auto& themes = Library::Get().Themes();
    for (size_t i = 0; i < themes.size(); ++i)
        menu.AppendRadioItem(static_cast<int>(i) + 1, themes[i].name)->Check(themes[i].id == Current().id);
    menu.AppendSeparator();
    const int studio = static_cast<int>(themes.size()) + 1;
    menu.Append(studio, "Theme studio...");
    const int choice = frame->GetPopupMenuSelectionFromUser(menu, frame->ScreenToClient(corner));
    if (choice == studio)
        frame->CallAfter([this] { OpenStudio(); });
    else if (choice > 0)
        PickTheme(themes[choice - 1].id);
}

void ReforgedPlugin::OnRelease(bool)
{
    m_keep.Stop();
    if (m_resting || !m_editors)
        return;
    wxRemoveFile(StartMarker());
    Manager::Get()->RemoveAllEventSinksFor(this);
    wxFrame* frame = Manager::Get()->GetAppFrame();
    if (frame) {
        frame->Unbind(wxEVT_IDLE, &ReforgedPlugin::OnIdle, this);
        frame->Unbind(wxEVT_MENU, &ReforgedPlugin::OnMenu, this);
        frame->Unbind(wxEVT_SHOW, &ReforgedPlugin::OnShow, this);
        frame->Unbind(wxEVT_CLOSE_WINDOW, &ReforgedPlugin::OnClose, this);
    }
    OnPickTheme({});
    if (Manager::IsAppShuttingDown()) {
        // The docking system is already gone and the window is hidden. Only the user's own colours
        // matter now; the rest goes down with the program, so its code must stay loaded until then.
        m_editors->Restore();
        StayLoaded();
        return;
    }
    m_editors->Restore();
    if (m_started && frame) {
        m_shell->Remove();
        // Nothing of ours may outlive this library.
        if (wxAuiManager* docking = wxAuiManager::GetManager(frame))
            docking->SetArtProvider(new wxAuiDefaultDockArt);
        for (wxWindow* top : wxTopLevelWindows) {
            std::vector<wxWindow*> pending = {top};
            while (!pending.empty()) {
                wxWindow* window = pending.back();
                pending.pop_back();
                if (auto* book = dynamic_cast<wxAuiNotebook*>(window)) {
                    book->SetArtProvider(new wxAuiDefaultTabArt);
                    book->SetTabCtrlHeight(-1);
                }
                for (wxWindow* child : window->GetChildren())
                    pending.push_back(child);
            }
        }
    }
    RemoveHooks();
    DetachAll();
    UndressLogs();
    m_started = false;
    wxArtProvider::Delete(m_art);
    m_art = nullptr;
    StopPainting();
    m_shell.reset();
    m_editors.reset();
    m_themeMenu = nullptr;
    if (frame) {
        SendMessageW(static_cast<HWND>(frame->GetHandle()), WM_SYSCOLORCHANGE, 0, 0);
        frame->Refresh();
    }
}

/// Runs when Code::Blocks uninstalls the plugin while open, right before it frees this library.
///
/// The click that started it is still travelling through our window procedures at that moment,
/// so the code must stay in memory until the program ends. A file in use cannot be deleted
/// either, but it can be moved: the library goes to the temporary folder and an empty stand-in
/// takes its place for Code::Blocks to delete.
ReforgedPlugin::~ReforgedPlugin()
{
    if (Manager::IsAppShuttingDown())
        return;
    const HMODULE module = StayLoaded();
    wchar_t path[MAX_PATH], folder[MAX_PATH], parked[MAX_PATH];
    if (!GetModuleFileNameW(module, path, MAX_PATH) || !GetTempPathW(MAX_PATH, folder) || !GetTempFileNameW(folder, L"uir", 0, parked))
        return;
    DeleteFileW(parked);
    if (MoveFileExW(path, parked, MOVEFILE_COPY_ALLOWED)) {
        MoveFileExW(parked, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        CloseHandle(CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
    }
}
