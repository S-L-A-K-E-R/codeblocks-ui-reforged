#include "sdk.h"
#include "shell.h"
#include "art.h"
#include "motion.h"
#include <wx/timer.h>
#include <cmath>
#include "native.h"
#include "paint.h"
#include "theme.h"
#include <cbauibook.h>
#include <cbcolourmanager.h>
#include <wx/aui/framemanager.h>
#include <wx/choice.h>
#include <wx/dcclient.h>
#include <wx/filename.h>
#include <wx/html/htmlwin.h>
#include <wx/menu.h>
#include <wx/regex.h>
#include <wx/sizer.h>
#include <wx/xrc/xmlres.h>
#include <algorithm>

namespace reforged {

namespace {

wxFrame* Frame() { return Manager::Get()->GetAppFrame(); }
HWND Handle(const wxWindow* window) { return static_cast<HWND>(window->GetHandle()); }
wxAuiManager* Docking() { return wxAuiManager::GetManager(Frame()); }
cbAuiNotebook* SideBook() { return Manager::Get()->GetProjectManager()->GetUI().GetNotebook(); }
int Id(const char* name) { return wxXmlResource::GetXRCID(name); }

template <class Visitor> void ForEachWindow(wxWindow* root, const Visitor& visit)
{
    visit(root);
    for (wxWindow* child : root->GetChildren())
        ForEachWindow(child, visit);
}

wxString PageTitle(const wxString& title) { return title == "FSymbols" ? wxString("Symbols") : title; }

} // namespace

bool CommandEnabled(int id)
{
    wxUpdateUIEvent event(id);
    event.SetEventObject(Frame());
    Frame()->GetEventHandler()->ProcessEvent(event);
    if (event.GetSetEnabled())
        return event.GetEnabled();
    const wxMenuItem* item = Frame()->GetMenuBar() ? Frame()->GetMenuBar()->FindItem(id) : nullptr;
    return !item || item->IsEnabled();
}

void RunCommand(int id)
{
    Frame()->CallAfter([id] {
        wxCommandEvent event(wxEVT_MENU, id);
        event.SetEventObject(Frame());
        Frame()->GetEventHandler()->ProcessEvent(event);
    });
}

void RunCommand(const char* name) { RunCommand(Id(name)); }

// ================================================================ top bar

class TopBar : public wxWindow {
public:
    TopBar(wxFrame* parent, const ShellActions& actions)
        : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE, "ReforgedTopBar"),
          m_actions(actions), m_frame(parent)
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &TopBar::OnPaint, this);
        Bind(wxEVT_MOTION, &TopBar::OnMotion, this);
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { SetHot(-1); m_onLogo = false; });
        Bind(wxEVT_LEFT_DOWN, &TopBar::OnClick, this);
        Bind(wxEVT_LEFT_DCLICK, &TopBar::OnClick, this);
        Bind(wxEVT_SIZE, [this](wxSizeEvent& event) { Refresh(); event.Skip(); });
        s_bar = this;
        SetWindowSubclass(Handle(m_frame), FrameProc, FrameId, 0);
        m_clock.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { RefreshRect(LogoPlace(), false); });
        m_greeting.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { Glow(); });
        UpdateFrame();
    }

    ~TopBar() override
    {
        RemoveWindowSubclass(Handle(m_frame), FrameProc, FrameId);
        s_bar = nullptr;
        if (m_frame->GetMenuBar() && !m_frame->IsBeingDeleted()) {
            ::SetMenu(Handle(m_frame), static_cast<HMENU>(m_frame->GetMenuBar()->GetHMenu()));
            UpdateFrame();
        }
    }

    int Height() const { return Dip(Handle(m_frame), CurrentLook().compact ? 36 : 42); }

    void UpdateFrame()
    {
        ::SetWindowPos(Handle(m_frame), nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    /// wxWidgets keeps handling the menu (shortcuts, updates); only the native strip goes away.
    void Keep()
    {
        if (!m_greeted && Manager::IsAppStartedUp()) {   // once everything is loaded, and after a breath
            m_greeted = true;
            m_greeting.StartOnce(600);
        }
        if (::GetMenu(Handle(m_frame)))
            ::SetMenu(Handle(m_frame), nullptr);
        const wxString state = Signature();
        if (state != m_signature) {
            m_signature = state;
            Refresh();
        }
    }

private:
    wxRect LogoPlace() const
    {
        const int size = Dip(Handle(this), 24);
        return wxRect(Dip(Handle(this), 12), (GetClientSize().y - size) / 2, size, size);
    }

    /// One pass of light over the logo. It never repeats by itself: nothing should move while someone reads code.
    void Glow()
    {
        if (!CurrentLook().glint || !WindowsAnimates() || GlowWay() < 1)
            return;
        m_glow = GetTickCount64();
        RefreshRect(LogoPlace(), false);
    }
    double GlowWay() const { return m_glow ? std::min(1.0, (GetTickCount64() - m_glow) / 850.0) : 1; }

    void Point(int x, int y)
    {
        const bool there = LogoPlace().Inflate(Dip(Handle(this), 4)).Contains(x, y);
        if (there && !m_onLogo)
            Glow();
        m_onLogo = there;
    }

    enum Type { MenuItem, Overflow, Search, Target, Command, Theme, Minimize, Maximize, Close };
    struct Item { Type type; RECT place; wxString label; std::string icon; int id = 0; bool enabled = true; };

    static constexpr UINT_PTR FrameId = 0xC4B1;
    static TopBar* s_bar;

    static bool Merged()
    {
        return s_bar && CurrentLook().titleBar && (GetWindowLongPtrW(Handle(s_bar->m_frame), GWL_STYLE) & WS_CAPTION) == WS_CAPTION;
    }

    static int FrameMargin(HWND window)
    {
        (void)window;
        return GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
    }

    /// What the bar shows; when this changes it repaints.
    wxString Signature() const
    {
        wxString text = TargetName();
        for (const char* name : Commands())
            text << (CommandEnabled(Id(name)) ? '1' : '0');
        if (const wxMenuBar* bar = m_frame->GetMenuBar())
            for (size_t i = 0; i < bar->GetMenuCount(); ++i)
                text << bar->GetMenuLabelText(i) << '|';
        text << (m_frame->IsMaximized() ? 'M' : 'm') << (m_frame->IsActive() ? 'A' : 'a');
        return text;
    }

    static std::vector<const char*> Commands()
    {
        return {"idCompilerMenuCompile", "idCompilerMenuRun", "idCompilerMenuCompileAndRun", "idDebuggerMenuDebug", "idCompilerMenuKillProcess"};
    }

    static wxString TargetName()
    {
        const cbProject* project = Manager::Get()->GetProjectManager()->GetActiveProject();
        return project ? project->GetActiveBuildTarget() : wxString();
    }

    void Arrange(HDC dc)
    {
        const HWND window = Handle(this);
        const auto dip = [window](int value) { return Dip(window, value); };
        const int width = GetClientSize().x, height = GetClientSize().y;
        const HFONT font = FontOf(UiFont(window));
        m_items.clear();

        // Right side first: it always keeps its place.
        int right = width;
        if (Merged()) {
            const int button = dip(46);
            m_items.push_back({Close, RECT{right - button, 0, right, height}, "", "close"});
            m_items.push_back({Maximize, RECT{right - 2 * button, 0, right - button, height}, "", m_frame->IsMaximized() ? "restore" : "maximize"});
            m_items.push_back({Minimize, RECT{right - 3 * button, 0, right - 2 * button, height}, "", "minimize"});
            right -= 3 * button + dip(6);
        } else {
            right -= dip(8);
        }
        const int cell = height - dip(10), top = dip(5);
        m_items.push_back({Theme, RECT{right - cell, top, right, top + cell}, "", "palette"});
        right -= cell + dip(8);
        const std::vector<const char*> commands = Commands();
        for (auto name = commands.rbegin(); name != commands.rend(); ++name) {
            const int id = Id(*name);
            const bool enabled = CommandEnabled(id);
            if (strcmp(*name, "idCompilerMenuKillProcess") == 0 && !enabled)
                continue;   // only worth the space while something is running
            m_items.push_back({Command, RECT{right - cell, top, right, top + cell}, "", IconForCommand(id), id, enabled});
            right -= cell + dip(2);
        }
        const wxString target = TargetName();
        if (!target.empty()) {
            const int wide = std::min<int>(Canvas::Measure(dc, target, font).cx + dip(40), dip(170));
            m_items.push_back({Target, RECT{right - wide, top, right - dip(4), top + cell}, target, "chevron-down"});
            right -= wide + dip(4);
        }

        // Menus fill up from the left; what does not fit moves behind the dots.
        int x = dip(42);
        const wxMenuBar* bar = m_frame->GetMenuBar();
        const int count = bar ? bar->GetMenuCount() : 0;
        m_firstHidden = count;
        for (int i = 0; i < count; ++i) {
            const int wide = Canvas::Measure(dc, bar->GetMenuLabelText(i), font).cx + dip(18);
            if (x + wide + dip(i + 1 < count ? 34 : 0) > right - dip(8)) {
                m_firstHidden = i;
                break;
            }
            m_items.push_back({MenuItem, RECT{x, top, x + wide, top + cell}, bar->GetMenuLabel(i), "", i});
            x += wide;
        }
        if (m_firstHidden < count) {
            m_items.push_back({Overflow, RECT{x, top, x + dip(32), top + cell}, "", "more"});
            x += dip(34);
        }
        const int room = right - x - dip(32);
        if (room > dip(150)) {
            const int wide = std::min(room, dip(340));
            // Centred in the window when possible, like the address bar of a browser.
            const int left = std::max(x + dip(16), std::min((width - wide) / 2, right - dip(16) - wide));
            m_items.push_back({Search, RECT{left, top + dip(1), left + wide, top + cell - dip(1)}, "Search commands and files", "find"});
        }
    }

    void OnPaint(wxPaintEvent&)
    {
        wxPaintDC paint(this);
        const reforged::Theme& t = Current();
        const HWND window = Handle(this);
        const wxRect area(GetClientSize());
        Canvas canvas(paint, area, t.chrome);
        Arrange(canvas.Dc());
        const HFONT font = FontOf(UiFont(window));
        const wxColour strong = t.ChromeText(), quiet = t.ChromeMuted(), accent = t.ChromeAccent();
        const bool active = m_frame->IsActive();
        const int icon = Dip(window, 17);
        const double radius = CurrentLook().Radius();
        const int logo = LogoPlace().width;
        const wxBitmap program = Library::Get().IsOwnIcon("logo") ? Icon("logo", logo, strong, accent) : ProgramIcon(logo);
        if (program.IsOk()) {
            canvas.Bitmap(Glint(program, GlowWay()), LogoPlace().x, LogoPlace().y);
            if (GlowWay() < 1)
                m_clock.StartOnce(15);
        }
        else
            canvas.Icon("reforged", RECT{Dip(window, 10), 0, Dip(window, 38), area.height}, Dip(window, 22), strong, accent);

        for (size_t i = 0; i < m_items.size(); ++i) {
            const Item& item = m_items[i];
            const bool hot = static_cast<int>(i) == m_hot && item.enabled;
            const bool open = item.type == MenuItem && item.id == m_openMenu;
            switch (item.type) {
                case MenuItem:
                    if (hot || open)
                        canvas.Box(item.place, radius, Mix(t.chrome, strong, open ? 0.2 : 0.12));
                    canvas.Text(m_cues ? item.label : wxStripMenuCodes(item.label), item.place, font, active ? strong : quiet, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
                    break;
                case Search:
                    canvas.Box(item.place, CurrentLook().corners == Look::Sharp ? 0 : (item.place.bottom - item.place.top) / 2.0,
                               Mix(t.chrome, strong, hot ? 0.15 : 0.08), Mix(t.chrome, strong, 0.18));
                    canvas.Icon("find", RECT{item.place.left + Dip(window, 8), item.place.top, item.place.left + Dip(window, 28), item.place.bottom}, Dip(window, 14), quiet, quiet);
                    canvas.Text(item.label, RECT{item.place.left + Dip(window, 32), item.place.top, item.place.right - Dip(window, 90), item.place.bottom}, font, quiet,
                                DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
                    canvas.Text("Ctrl+Shift+P", RECT{item.place.left, item.place.top, item.place.right - Dip(window, 14), item.place.bottom}, FontOf(UiFont(window, 0.86)),
                                Mix(quiet, t.chrome, 0.2), DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
                    break;
                case Target:
                    canvas.Box(item.place, radius, Mix(t.chrome, strong, hot ? 0.16 : 0.09));
                    canvas.Text(item.label, RECT{item.place.left + Dip(window, 10), item.place.top, item.place.right - Dip(window, 22), item.place.bottom}, font, strong,
                                DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
                    canvas.Icon("chevron-down", RECT{item.place.right - Dip(window, 22), item.place.top, item.place.right - Dip(window, 4), item.place.bottom}, Dip(window, 14), quiet, quiet);
                    break;
                case Close:
                case Minimize:
                case Maximize: {
                    const bool danger = hot && item.type == Close;
                    if (hot)
                        canvas.Fill(item.place, danger ? wxColour(0xC4, 0x2B, 0x1C) : Mix(t.chrome, strong, 0.12));
                    canvas.Icon(item.icon, item.place, Dip(window, 15), danger ? *wxWHITE : active ? strong : quiet, strong);
                    break;
                }
                default:
                    if (hot)
                        canvas.Box(item.place, radius, Mix(t.chrome, strong, 0.13));
                    canvas.Bitmap(Icon(item.icon, icon, strong, accent), (item.place.left + item.place.right - icon) / 2,
                                  (item.place.top + item.place.bottom - icon) / 2, item.enabled ? 255 : 80);
                    break;
            }
        }
    }

    int HitTest(int x, int y) const
    {
        for (size_t i = 0; i < m_items.size(); ++i)
            if (PtInRect(&m_items[i].place, POINT{x, y}))
                return static_cast<int>(i);
        return -1;
    }

    void SetHot(int index)
    {
        if (index == m_hot)
            return;
        m_hot = index;
        wxString tip;
        if (index >= 0) {
            const Item& item = m_items[index];
            if (item.type == Command) {
                if (const wxMenuItem* known = m_frame->GetMenuBar()->FindItem(item.id)) {
                    wxString shortcut;
                    tip = wxStripMenuCodes(known->GetItemLabel().BeforeFirst('\t', &shortcut));
                    if (!shortcut.empty())
                        tip << "  (" << shortcut << ")";
                }
            } else if (item.type == Theme) {
                tip = "Change theme";
            } else if (item.type == Target) {
                tip = "Build target";
            }
        }
        SetToolTip(tip);
        Refresh();
    }

    void OnMotion(wxMouseEvent& event)
    {
        SetHot(HitTest(event.GetX(), event.GetY()));
        Point(event.GetX(), event.GetY());
    }

    void OnClick(wxMouseEvent& event)
    {
        const int index = HitTest(event.GetX(), event.GetY());
        if (index < 0 || !m_items[index].enabled)
            return;
        const Item item = m_items[index];
        SetToolTip(wxString());   // or it would sit on top of the menu about to open
        const wxPoint below = ClientToScreen(wxPoint(item.place.left, item.place.bottom + Dip(Handle(this), 3)));
        switch (item.type) {
            case MenuItem: OpenMenu(item.id); break;
            case Overflow: OpenOverflow(below); break;
            case Search:   m_actions.openPalette(); break;
            case Target:   PickTarget(below); break;
            case Command:  RunCommand(item.id); break;
            case Theme:    m_actions.openThemeMenu(below); break;
            case Minimize: m_frame->Iconize(); break;
            case Maximize: ToggleMaximize(); break;
            case Close:    m_frame->Close(); break;
        }
    }

    void ToggleMaximize() { ::ShowWindow(Handle(m_frame), IsZoomed(Handle(m_frame)) ? SW_RESTORE : SW_MAXIMIZE); }

    // ------------------------------------------------ menus, with mouse and arrow key travel between them

    static LRESULT CALLBACK MenuFilter(int code, WPARAM wParam, LPARAM lParam)
    {
        const auto* message = reinterpret_cast<const MSG*>(lParam);
        if (code == MSGF_MENU && s_bar) {
            if (message->message == WM_MOUSEMOVE) {
                POINT at;
                GetCursorPos(&at);
                ::ScreenToClient(Handle(s_bar), &at);
                const int index = s_bar->HitTest(at.x, at.y);
                if (index >= 0 && s_bar->m_items[index].type == MenuItem && s_bar->m_items[index].id != s_bar->m_openMenu)
                    s_bar->SwitchTo(s_bar->m_items[index].id);
            } else if (message->message == WM_KEYDOWN) {
                const int shown = s_bar->m_firstHidden;
                if (message->wParam == VK_RIGHT && !s_bar->m_onSubmenu && shown)
                    s_bar->SwitchTo((s_bar->m_openMenu + 1) % shown);
                else if (message->wParam == VK_LEFT && s_bar->m_atRoot && shown)
                    s_bar->SwitchTo((s_bar->m_openMenu + shown - 1) % shown);
            }
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
    }

    void SwitchTo(int menu)
    {
        m_nextMenu = menu;
        EndMenu();
    }

    void OpenMenu(int index)
    {
        wxMenuBar* bar = m_frame->GetMenuBar();
        while (bar && index >= 0 && index < static_cast<int>(bar->GetMenuCount())) {
            const auto item = std::find_if(m_items.begin(), m_items.end(), [&](const Item& i) { return i.type == MenuItem && i.id == index; });
            if (item == m_items.end())
                return;
            m_openMenu = index;
            m_nextMenu = -1;
            m_onSubmenu = false;
            m_atRoot = true;
            Refresh();
            Update();
            const HMENU menu = static_cast<HMENU>(bar->GetMenu(index)->GetHMenu());
            m_rootMenu = menu;
            const HHOOK hook = SetWindowsHookExW(WH_MSGFILTER, MenuFilter, nullptr, GetCurrentThreadId());
            const wxPoint at = ClientToScreen(wxPoint(item->place.left, item->place.bottom + Dip(Handle(this), 2)));
            TrackPopupMenuEx(menu, TPM_NOANIMATION | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_LEFTBUTTON, at.x, at.y, Handle(m_frame), nullptr);
            UnhookWindowsHookEx(hook);
            index = m_nextMenu;
        }
        m_openMenu = -1;
        m_cues = false;
        Refresh();
    }

    void OpenOverflow(const wxPoint& at)
    {
        wxMenuBar* bar = m_frame->GetMenuBar();
        const HMENU popup = CreatePopupMenu();
        for (size_t i = m_firstHidden; i < bar->GetMenuCount(); ++i)
            AppendMenuW(popup, MF_POPUP | MF_STRING, reinterpret_cast<UINT_PTR>(bar->GetMenu(i)->GetHMenu()), bar->GetMenuLabel(i).wc_str());
        TrackPopupMenuEx(popup, TPM_NOANIMATION | TPM_LEFTALIGN | TPM_TOPALIGN, at.x, at.y, Handle(m_frame), nullptr);
        while (GetMenuItemCount(popup) > 0)
            RemoveMenu(popup, 0, MF_BYPOSITION);   // the submenus still belong to the menu bar
        DestroyMenu(popup);
    }

    void PickTarget(const wxPoint& at)
    {
        cbProject* project = Manager::Get()->GetProjectManager()->GetActiveProject();
        if (!project)
            return;
        wxMenu menu;
        wxArrayString names = project->GetVirtualBuildTargets();
        for (int i = 0; i < project->GetBuildTargetsCount(); ++i)
            names.Add(project->GetBuildTarget(i)->GetTitle());
        for (size_t i = 0; i < names.size(); ++i)
            menu.AppendRadioItem(static_cast<int>(i) + 1, names[i])->Check(names[i] == project->GetActiveBuildTarget());
        const int choice = GetPopupMenuSelectionFromUser(menu, ScreenToClient(at));
        if (choice > 0) {
            // The compiler plugin owns the choice; its toolbar list keeps everyone in step.
            wxWindow* list = wxWindow::FindWindowById(Id("idToolTarget"), m_frame);
            if (auto* control = dynamic_cast<wxChoice*>(list)) {
                if (control->SetStringSelection(names[choice - 1])) {
                    wxCommandEvent event(wxEVT_CHOICE, control->GetId());
                    event.SetEventObject(control);
                    event.SetInt(control->GetSelection());
                    event.SetString(names[choice - 1]);
                    control->GetEventHandler()->ProcessEvent(event);
                }
            }
            project->SetActiveBuildTarget(names[choice - 1]);
            Refresh();
        }
    }

    // ------------------------------------------------ the frame around us

    WXLRESULT MSWWindowProc(WXUINT message, WXWPARAM wParam, WXLPARAM lParam) override
    {
        if (message == WM_NCHITTEST && Merged()) {
            // Empty areas belong to the frame, so dragging, double-clicking and snapping stay native.
            POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ::ScreenToClient(Handle(this), &at);
            const int index = HitTest(at.x, at.y);
            const bool edge = !IsZoomed(Handle(m_frame)) && at.y < Dip(Handle(this), 5);
            if (index < 0 || edge || m_items[index].type == Maximize)
                return HTTRANSPARENT;
        }
        return wxWindow::MSWWindowProc(message, wParam, lParam);
    }

    bool OverMaximize(LPARAM screen) const
    {
        POINT at{GET_X_LPARAM(screen), GET_Y_LPARAM(screen)};
        ::ScreenToClient(Handle(this), &at);
        const int index = HitTest(at.x, at.y);
        return index >= 0 && m_items[index].type == Maximize;
    }

    static LRESULT CALLBACK FrameProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
    {
        if (message == WM_NCDESTROY)
            RemoveWindowSubclass(window, FrameProc, id);
        if (!s_bar)
            return DefSubclassProc(window, message, wParam, lParam);

        switch (message) {
            case WM_NCCALCSIZE:
                if (wParam && Merged()) {
                    // Keep the resize borders and the shadow, give the caption strip to the client area.
                    auto* sizes = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam);
                    const LONG top = sizes->rgrc[0].top;
                    DefSubclassProc(window, message, wParam, lParam);
                    sizes->rgrc[0].top = top + (IsZoomed(window) ? FrameMargin(window) : 0);
                    return 0;
                }
                break;
            case WM_WINDOWPOSCHANGED:
                if (reinterpret_cast<const WINDOWPOS*>(lParam)->flags & SWP_SHOWWINDOW) {
                    // Code::Blocks goes on loading files right after this; do not leave holes meanwhile.
                    const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
                    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
                    return result;
                }
                break;
            case WM_NCHITTEST:
                if (Merged()) {
                    const LRESULT hit = DefSubclassProc(window, message, wParam, lParam);
                    if (hit != HTCLIENT && hit != HTCAPTION && hit != HTSYSMENU && hit != HTMENU && hit != HTMAXBUTTON && hit != HTMINBUTTON && hit != HTCLOSE)
                        return hit;
                    RECT bounds;
                    GetWindowRect(window, &bounds);
                    const int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam), edge = Dip(window, 5);
                    if (!IsZoomed(window) && y < bounds.top + edge)
                        return x < bounds.left + 2 * edge ? HTTOPLEFT : x >= bounds.right - 2 * edge ? HTTOPRIGHT : HTTOP;
                    if (s_bar->OverMaximize(lParam))
                        return HTMAXBUTTON;   // lets Windows 11 show its snap layouts
                    RECT bar;
                    GetWindowRect(Handle(s_bar), &bar);
                    return PtInRect(&bar, POINT{x, y}) ? HTCAPTION : HTCLIENT;
                }
                break;
            case WM_NCMOUSEMOVE:
                if (Merged()) {
                    POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                    ::ScreenToClient(Handle(s_bar), &at);
                    s_bar->SetHot(wParam == HTMAXBUTTON ? s_bar->HitTest(at.x, at.y) : -1);
                    s_bar->Point(at.x, at.y);
                    TRACKMOUSEEVENT track{sizeof track, TME_LEAVE | TME_NONCLIENT, window, 0};
                    TrackMouseEvent(&track);
                }
                break;
            case WM_NCMOUSELEAVE:
                s_bar->m_onLogo = false;
                if (Merged())
                    s_bar->SetHot(-1);
                break;
            case WM_NCLBUTTONDOWN:
            case WM_NCLBUTTONDBLCLK:
                if (Merged() && wParam == HTMAXBUTTON)
                    return 0;   // the classic code would draw an old button here
                break;
            case WM_NCLBUTTONUP:
                if (Merged() && wParam == HTMAXBUTTON) {
                    s_bar->ToggleMaximize();
                    return 0;
                }
                break;
            case WM_MENUSELECT:
                s_bar->m_onSubmenu = (HIWORD(wParam) & MF_POPUP) && HIWORD(wParam) != 0xffff;
                s_bar->m_atRoot = reinterpret_cast<HMENU>(lParam) == s_bar->m_rootMenu || !lParam;
                break;
            case WM_SYSCOMMAND:
                // Alt+letter opens our menus the way it opened the native ones.
                if ((wParam & 0xfff0) == SC_KEYMENU && lParam && lParam != ' ') {
                    const wxString key = wxString(static_cast<wchar_t>(lParam)).Lower();
                    for (const Item& item : s_bar->m_items) {
                        const int at = item.label.Find('&');
                        if (item.type == MenuItem && at != wxNOT_FOUND && item.label.Mid(at + 1, 1).Lower() == key) {
                            s_bar->m_cues = true;
                            s_bar->OpenMenu(item.id);
                            return 0;
                        }
                    }
                }
                break;
            case WM_ACTIVATE:
            case WM_SIZE: {
                const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
                if (s_bar)
                    s_bar->Refresh();
                return result;
            }
        }
        return DefSubclassProc(window, message, wParam, lParam);
    }

    ShellActions m_actions;
    wxFrame* m_frame;
    std::vector<Item> m_items;
    wxString m_signature;
    HMENU m_rootMenu = nullptr;
    int m_hot = -1, m_firstHidden = 0, m_openMenu = -1, m_nextMenu = -1;
    bool m_onSubmenu = false, m_atRoot = true, m_cues = false;
    wxTimer m_clock, m_greeting;
    ULONGLONG m_glow = 0;
    bool m_onLogo = false, m_greeted = false;
};

TopBar* TopBar::s_bar = nullptr;

// ================================================================ activity rail

class ActivityRail : public wxWindow {
public:
    explicit ActivityRail(wxFrame* parent)
        : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE, "ReforgedRail")
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &ActivityRail::OnPaint, this);
        Bind(wxEVT_MOTION, [this](wxMouseEvent& event) { SetHot(HitTest(event.GetPosition())); });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { SetHot(-1); });
        Bind(wxEVT_LEFT_DOWN, &ActivityRail::OnClick, this);
        Bind(wxEVT_LEFT_DCLICK, &ActivityRail::OnClick, this);
        m_clock.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { Refresh(); });
    }
    int Width() const { return Dip(Handle(this), CurrentLook().compact ? 42 : 50); }

    void Keep()
    {
        wxString state;
        if (cbAuiNotebook* book = SideBook()) {
            state << book->GetSelection() << ':';
            for (size_t i = 0; i < book->GetPageCount(); ++i)
                state << book->GetPageText(i) << '|';
        }
        for (const char* pane : {"ManagementPane", "MessagesPane"})
            state << (Docking()->GetPane(pane).IsShown() ? '1' : '0');
        if (state != m_signature) {
            m_signature = state;
            Refresh();
        }
    }

private:
    enum Type { Page, FindInFiles, Logs, Settings };
    struct Item { Type type; wxRect place; wxString label; std::string icon; int page; bool active; };

    static std::string IconForPage(const wxString& title)
    {
        const wxString name = title.Lower();
        if (name.Contains("project")) return "projects";
        if (name.Contains("symbol"))  return "symbols";
        if (name.Contains("open"))    return "open-files";
        if (name.Contains("file"))    return "files";
        if (name.Contains("resource")) return "windows";
        return "file";
    }

    void Arrange()
    {
        const HWND window = Handle(this);
        const wxSize size = GetClientSize();
        const int cell = size.x - Dip(window, 8);
        m_items.clear();
        int y = Dip(window, 6);
        const auto down = [&](Type type, const wxString& label, const std::string& icon, int page, bool active) {
            m_items.push_back({type, wxRect(Dip(window, 4), y, cell, cell), label, icon, page, active});
            y += cell + Dip(window, 3);
        };
        const bool side = Docking()->GetPane("ManagementPane").IsShown();
        if (cbAuiNotebook* book = SideBook())
            for (size_t i = 0; i < book->GetPageCount(); ++i) {
                const wxString title = PageTitle(book->GetPageText(i));
                down(Page, title, IconForPage(title), i, side && book->GetSelection() == static_cast<int>(i));
            }
        down(FindInFiles, "Find in files", "find-files", 0, false);
        down(Logs, "Logs and messages", "terminal", 0, Docking()->GetPane("MessagesPane").IsShown());
        int bottom = size.y - Dip(window, 6) - cell;
        if (bottom > y) {
            m_items.push_back({Settings, wxRect(Dip(window, 4), bottom, cell, cell), "Settings", "gear", 0, false});
        }
    }

    void OnPaint(wxPaintEvent&)
    {
        wxPaintDC paint(this);
        const reforged::Theme& t = Current();
        const HWND window = Handle(this);
        const wxRect area(GetClientSize());
        Canvas canvas(paint, area, t.chrome);
        Arrange();
        const int size = Dip(window, CurrentLook().compact ? 19 : 22);
        const Item* page = nullptr;
        for (size_t i = 0; i < m_items.size(); ++i) {
            const Item& item = m_items[i];
            const bool hot = static_cast<int>(i) == m_hot;
            const RECT cell = ToRect(item.place);
            if (item.active)
                canvas.Box(cell, CurrentLook().Radius() + 2, Mix(t.chrome, t.ChromeText(), 0.13));
            else if (hot)
                canvas.Box(cell, CurrentLook().Radius() + 2, Mix(t.chrome, t.ChromeText(), 0.07));
            const wxColour ink = item.active || hot ? t.ChromeText() : t.ChromeMuted();
            canvas.Icon(item.icon, cell, size, ink, item.active || hot ? t.ChromeAccent() : ink);
            if (item.active) {
                const int bar = std::max(2, Dip(window, 3)), inset = Dip(window, 10);
                if (item.type == Page) {   // slides from page to page
                    page = &item;
                    continue;
                }
                const int left = CurrentLook().rail == Look::Right ? area.width - bar : 0;
                canvas.Box(RECT{left, cell.top + inset, left + bar, cell.bottom - inset}, CurrentLook().corners == Look::Sharp ? 0 : 1.5, t.ChromeAccent());
            }
        }
        if (page) {
            const int bar = std::max(2, Dip(window, 3)), inset = Dip(window, 10), left = CurrentLook().rail == Look::Right ? area.width - bar : 0;
            m_mark.Go(page->place.y);
            const int top = static_cast<int>(std::lround(m_mark.Value())) + inset;
            canvas.Box(RECT{left, top, left + bar, top + page->place.height - 2 * inset}, CurrentLook().corners == Look::Sharp ? 0 : 1.5, t.ChromeAccent());
            if (m_mark.Moving())
                m_clock.StartOnce(12);
        }
    }

    int HitTest(const wxPoint& at) const
    {
        for (size_t i = 0; i < m_items.size(); ++i)
            if (m_items[i].place.Contains(at))
                return static_cast<int>(i);
        return -1;
    }

    void SetHot(int index)
    {
        if (index == m_hot)
            return;
        m_hot = index;
        SetToolTip(index < 0 ? wxString() : m_items[index].label);
        Refresh();
    }

    void OnClick(wxMouseEvent& event)
    {
        const int index = HitTest(event.GetPosition());
        if (index < 0)
            return;
        const Item item = m_items[index];
        SetToolTip(wxString());
        switch (item.type) {
            case Page: {
                wxAuiPaneInfo& pane = Docking()->GetPane("ManagementPane");
                Dissolve change(Handle(Frame()), Motion::Panels);
                pane.Show(!item.active);
                SideBook()->SetSelection(item.page);
                Docking()->Update();
                RedrawWindow(Handle(Frame()), nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN);
                break;
            }
            case Logs: {
                wxAuiPaneInfo& pane = Docking()->GetPane("MessagesPane");
                Dissolve change(Handle(Frame()), Motion::Panels);
                pane.Show(!pane.IsShown());
                Docking()->Update();
                RedrawWindow(Handle(Frame()), nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN);
                break;
            }
            case FindInFiles: RunCommand("idSearchFindInFiles"); break;
            case Settings: {
                wxMenuBar* bar = Frame()->GetMenuBar();
                const wxMenuItem* known = bar->FindItem(Id("idSettingsEnvironment"));
                if (!known)
                    break;
                const wxPoint at = ClientToScreen(wxPoint(item.place.GetRight() + Dip(Handle(this), 6), item.place.GetBottom()));
                TrackPopupMenuEx(static_cast<HMENU>(known->GetMenu()->GetHMenu()), TPM_NOANIMATION | TPM_LEFTALIGN | TPM_BOTTOMALIGN, at.x, at.y, Handle(Frame()), nullptr);
                break;
            }
        }
        Refresh();
    }

    std::vector<Item> m_items;
    wxString m_signature;
    int m_hot = -1;
    Tween m_mark;
    wxTimer m_clock;
};

// ================================================================ welcome page

/// Lies over Code::Blocks' start page and sends clicks to it, so its own logic stays in charge.
class Welcome : public wxWindow {
public:
    Welcome(wxHtmlWindow* original, const ShellActions& actions)
        : wxWindow(original->GetParent(), wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE, "ReforgedWelcome"),
          m_original(original), m_actions(actions)
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &Welcome::OnPaint, this);
        Bind(wxEVT_MOTION, [this](wxMouseEvent& event) { SetHot(HitTest(event.GetPosition())); });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { SetHot(-1); });
        Bind(wxEVT_LEFT_UP, &Welcome::OnClick, this);
        wxSizer* sizer = original->GetContainingSizer();
        original->Hide();
        if (sizer)
            sizer->Add(this, 1, wxEXPAND);
        original->GetParent()->Layout();
    }

    wxHtmlWindow* Original() const { return m_original; }

    void Restore()
    {
        if (wxSizer* sizer = GetContainingSizer())
            sizer->Detach(this);
        m_original->Show();
        m_original->GetParent()->Layout();
    }

    void Keep()
    {
        const wxString* source = m_original->GetParser()->GetSource();
        if (source && *source != m_source) {
            m_source = *source;
            Read();
            Refresh();
        }
    }

private:
    struct Entry { wxString link, name, folder; };
    struct Item { wxRect place; wxString link; int theme; };

    /// Recent projects and files are read back from the page Code::Blocks generated.
    void Read()
    {
        m_projects.clear();
        m_files.clear();
        wxRegEx pattern("<a href=\"(CB_CMD_OPEN_HISTORY_(PROJECT|FILE)_[0-9]+)\"><font color=\"[^\"]*\">([^<]*)</font>", wxRE_ADVANCED);
        wxString rest = m_source;
        while (pattern.Matches(rest)) {
            const wxFileName path(pattern.GetMatch(rest, 3));
            (pattern.GetMatch(rest, 2) == "PROJECT" ? m_projects : m_files).push_back({pattern.GetMatch(rest, 1), path.GetFullName(), path.GetPath()});
            size_t start = 0, length = 0;
            pattern.GetMatch(&start, &length);
            rest = rest.Mid(start + length);
        }
    }

    void Row(Canvas& canvas, const wxRect& place, const std::string& icon, const wxString& title, const wxString& detail, const wxString& link)
    {
        const Theme& t = Current();
        const HWND window = Handle(this);
        const bool hot = static_cast<int>(m_items.size()) == m_hot;
        if (hot)
            canvas.Box(ToRect(place), CurrentLook().Radius(), Mix(t.editor, t.text, 0.06));
        const int size = Dip(window, 19), pad = Dip(window, 10);
        canvas.Icon(icon, RECT{place.x + pad, place.y, place.x + pad + size, place.GetBottom() + 1}, size, t.text, t.accent);
        RECT text{place.x + pad + size + Dip(window, 12), place.y, place.GetRight() - pad, place.GetBottom() + 1};
        if (detail.empty()) {
            canvas.Text(title, text, FontOf(UiFont(window, 1.05)), t.text, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        } else {
            const int middle = (text.top + text.bottom) / 2;
            canvas.Text(title, RECT{text.left, text.top, text.right, middle + Dip(window, 1)}, FontOf(UiFont(window, 1.05)), t.text, DT_SINGLELINE | DT_BOTTOM | DT_END_ELLIPSIS | DT_NOPREFIX);
            canvas.Text(detail, RECT{text.left, middle + Dip(window, 1), text.right, text.bottom}, FontOf(UiFont(window, 0.9)), t.muted, DT_SINGLELINE | DT_TOP | DT_PATH_ELLIPSIS | DT_NOPREFIX);
        }
        m_items.push_back({place, link, -1});
    }

    void OnPaint(wxPaintEvent&)
    {
        wxPaintDC paint(this);
        const Theme& t = Current();
        const HWND window = Handle(this);
        const auto dip = [window](int value) { return Dip(window, value); };
        const wxRect area(GetClientSize());
        Canvas canvas(paint, area, t.editor);
        m_items.clear();

        const int width = std::min(area.width - dip(64), dip(860));
        if (width < dip(200))
            return;
        const int left = (area.width - width) / 2;
        int y = std::max(dip(24), std::min(dip(72), area.height / 10));
        const wxFont& title = UiFont(window, 2.9, true);
        const SIZE extent = Canvas::Measure(canvas.Dc(), "Code::Blocks", FontOf(title));
        canvas.Text("Code::Blocks", RECT{left, y, left + width, y + extent.cy}, FontOf(title), t.text, DT_SINGLELINE | DT_NOPREFIX);
        y += extent.cy + dip(26);

        const bool two = width > dip(560);
        const int gap = dip(48), column = two ? (width - gap) * 2 / 5 : width, second = two ? left + column + gap : left;
        const int row = dip(38), tall = dip(48);
        const HFONT heading = FontOf(UiFont(window, 1.1, true));
        const auto head = [&](int x, int& at, const wxString& text) {
            canvas.Text(text, RECT{x + dip(10), at, x + column, at + dip(24)}, heading, t.muted, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
            at += dip(30);
        };

        int a = y;
        head(left, a, "Start");
        const std::tuple<const char*, const char*, const char*> actions[] = {
            {"project", "New project", "CB_CMD_NEW_PROJECT"}, {"folder-open", "Open a project", "CB_CMD_OPEN_PROJECT"},
            {"file-source", "New empty file", "reforged:new"}, {"command", "Search commands", "reforged:palette"},
            {"idea", "Tip of the day", "CB_CMD_TIP_OF_THE_DAY"}};
        for (const auto& action : actions) {
            Row(canvas, wxRect(left, a, column, row), std::get<0>(action), std::get<1>(action), "", std::get<2>(action));
            a += row + dip(2);
        }

        int b = two ? y : a + dip(18);
        const int wide = two ? width - column - gap : width;
        const auto list = [&](const wxString& text, const std::vector<Entry>& entries, const std::string& icon, size_t limit) {
            if (entries.empty())
                return;
            head(second, b, text);
            for (size_t i = 0; i < std::min(limit, entries.size()) && b + tall < area.height - dip(20); ++i) {
                Row(canvas, wxRect(second, b, wide, tall), icon.empty() ? IconForFile(entries[i].name) : icon, entries[i].name, entries[i].folder, entries[i].link);
                b += tall + dip(2);
            }
            b += dip(16);
        };
        list("Recent projects", m_projects, "project", 5);
        list("Recent files", m_files, "", m_projects.empty() ? 6 : 3);
        if (m_projects.empty() && m_files.empty()) {
            head(second, b, "Recent projects");
            canvas.Text("Projects you open will appear here.", RECT{second + dip(10), b, second + wide, b + row}, FontOf(UiFont(window, 1.05)), t.muted, DT_SINGLELINE | DT_VCENTER);
            b += row + dip(16);
        }

        // Themes: one click each, right where people land.
        int c = std::max(a, b) + dip(12);
        const auto& themes = Library::Get().Themes();
        if (c + dip(86) < area.height && !themes.empty()) {
            head(left, c, "Theme");
            const int chip = dip(34);
            int x = left + dip(10);
            for (size_t i = 0; i < themes.size() && x + chip < left + width; ++i) {
                const wxRect place(x, c, chip, chip);
                const Theme& theme = themes[i];
                const bool active = theme.id == t.id, hot = static_cast<int>(m_items.size()) == m_hot;
                const double cx = x + chip / 2.0, cy = c + chip / 2.0;
                canvas.Dot(cx, cy, chip * 0.42, theme.editor);
                canvas.Ring(cx, cy, chip * 0.42, Mix(t.line, t.muted, 0.4), 1);
                canvas.Dot(cx, cy, chip * 0.2, theme.accent);
                if (active || hot)
                    canvas.Ring(cx, cy, chip * 0.5, active ? t.accent : t.muted, 1.6);
                m_items.push_back({place, "", static_cast<int>(i)});
                x += chip + dip(10);
            }
        }
    }

    int HitTest(const wxPoint& at) const
    {
        for (size_t i = 0; i < m_items.size(); ++i)
            if (m_items[i].place.Contains(at))
                return static_cast<int>(i);
        return -1;
    }

    void SetHot(int index)
    {
        if (index == m_hot)
            return;
        m_hot = index;
        SetCursor(index < 0 ? wxNullCursor : wxCursor(wxCURSOR_HAND));
        const bool theme = index >= 0 && m_items[index].theme >= 0;
        SetToolTip(theme ? Library::Get().Themes()[m_items[index].theme].name : wxString());
        Refresh();
    }

    void OnClick(wxMouseEvent& event)
    {
        const int index = HitTest(event.GetPosition());
        if (index < 0)
            return;
        const Item item = m_items[index];
        if (item.theme >= 0)
            pickTheme(Library::Get().Themes()[item.theme].id);
        else if (item.link == "reforged:new")
            RunCommand("idFileNewEmpty");
        else if (item.link == "reforged:palette")
            m_actions.openPalette();
        else {
            // The page may close itself while handling this.
            wxHtmlWindow* original = m_original;
            Frame()->CallAfter([original, item] { original->OnLinkClicked(wxHtmlLinkInfo(item.link)); });
        }
    }

    wxHtmlWindow* m_original;
    ShellActions m_actions;
    wxString m_source;
    std::vector<Entry> m_projects, m_files;
    std::vector<Item> m_items;
    int m_hot = -1;
public:
    static std::function<void(const wxString&)> pickTheme;
};

std::function<void(const wxString&)> Welcome::pickTheme = [](const wxString&) {};
void OnPickTheme(std::function<void(const wxString&)> handler) { Welcome::pickTheme = std::move(handler); }

// ================================================================ shell

Shell::Shell(ShellActions actions) : m_actions(std::move(actions)), m_frame(Frame()) {}
Shell::~Shell() = default;

void Shell::UpdateArt()
{
    if (!Docking())
        return;
    Docking()->SetArtProvider(new DockArt);
    const wxWindow* editors = Manager::Get()->GetEditorManager()->GetNotebook();
    const bool shell = CurrentLook().shell;
    ForEachWindow(m_frame, [&](wxWindow* window) {
        auto* book = dynamic_cast<wxAuiNotebook*>(window);
        if (!book)
            return;
        book->SetArtProvider(new TabArt(book == editors ? TabArt::Editors : TabArt::Panels));
        const bool hidden = book == editors && Manager::Get()->GetConfigManager("app")->ReadBool("/environment/hide_editor_tabs", false);
        // The rail already switches between the side panels.
        book->SetTabCtrlHeight(hidden || (shell && m_rail && CurrentLook().rail != Look::Hidden && book == SideBook()) ? 0 : -1);
        book->SetNormalFont(UiFont(Handle(book)));
        book->SetSelectedFont(UiFont(Handle(book)));
        book->SetMeasuringFont(UiFont(Handle(book)));
        book->Refresh();
    });
    Docking()->Update();
}

void Shell::HideToolbars()
{
    ConfigManager* cfg = Manager::Get()->GetConfigManager("reforged");
    if (cfg->ReadBool("/tidied", false)) {
        // StepAside() put these back in the saved layout. Whoever brings a toolbar back with
        // View > Toolbars keeps it: it is no longer on the list.
        for (const wxString& name : cfg->ReadArrayString("/hidden_toolbars"))
            Docking()->GetPane(name).Hide();
        return;
    }
    wxArrayString hidden;
    wxAuiPaneInfoArray& panes = Docking()->GetAllPanes();
    for (size_t i = 0; i < panes.GetCount(); ++i)
        if (panes[i].IsToolbar() && panes[i].IsShown()) {
            hidden.Add(panes[i].name);
            panes[i].Hide();
        }
    cfg->Write("/hidden_toolbars", hidden);
    cfg->Write("/tidied", true);
}

void Shell::AddBars()
{
    Docking()->AddPane(m_bar, wxAuiPaneInfo().Name("ReforgedTopBar").Top().Layer(10).Row(0).CaptionVisible(false).PaneBorder(false)
                                  .DockFixed().Floatable(false).Movable(false).Gripper(false));
    Docking()->AddPane(m_rail, wxAuiPaneInfo().Name("ReforgedRail").Direction(CurrentLook().rail == Look::Right ? wxAUI_DOCK_RIGHT : wxAUI_DOCK_LEFT).Layer(9).Row(0).CaptionVisible(false).PaneBorder(false)
                                   .DockFixed().Floatable(false).Movable(false).Gripper(false));
}

void Shell::Apply()
{
    if (!Docking() || m_aside)
        return;
    if (CurrentLook().shell && !m_bar) {
        HideToolbars();
        m_bar = new TopBar(m_frame, m_actions);
        m_rail = new ActivityRail(m_frame);
        AddBars();
    } else if (!CurrentLook().shell && m_bar) {
        Remove();
    }
    if (m_bar) {
        m_bar->UpdateFrame();
        Docking()->GetPane(m_bar).MinSize(-1, m_bar->Height()).MaxSize(-1, m_bar->Height()).BestSize(100, m_bar->Height());
        Docking()->GetPane(m_rail).MinSize(m_rail->Width(), -1).MaxSize(m_rail->Width(), -1).BestSize(m_rail->Width(), 100)
            .Direction(CurrentLook().rail == Look::Right ? wxAUI_DOCK_RIGHT : wxAUI_DOCK_LEFT).Show(CurrentLook().rail != Look::Hidden);
    }
    UpdateArt();
    UpdateWelcome();
    Keep();
}

void Shell::Remove()
{
    if (!Docking())
        return;
    if (m_welcome && !m_welcome->IsBeingDeleted()) {
        m_welcome->Restore();
        m_welcome->Destroy();
    }
    m_welcome = nullptr;
    if (!m_bar)
        return;
    for (wxWindow* window : {static_cast<wxWindow*>(m_bar), static_cast<wxWindow*>(m_rail)}) {
        Docking()->DetachPane(window);
        delete window;
    }
    m_bar = nullptr;
    m_rail = nullptr;
    ConfigManager* cfg = Manager::Get()->GetConfigManager("reforged");
    for (const wxString& name : cfg->ReadArrayString("/hidden_toolbars"))
        Docking()->GetPane(name).Show();
    cfg->Write("/tidied", false);
    Docking()->Update();
}

void Shell::StepAside()
{
    // Code::Blocks compares its layout with the saved one on exit, asks about differences and saves.
    // It should find its own layout: no question on every exit, and the toolbars are there again
    // if the plugin is gone next time.
    if (!Docking() || !m_bar || m_aside)
        return;
    m_aside = true;
    ConfigManager* cfg = Manager::Get()->GetConfigManager("reforged");
    wxArrayString hidden;
    for (const wxString& name : cfg->ReadArrayString("/hidden_toolbars")) {
        wxAuiPaneInfo& pane = Docking()->GetPane(name);
        if (pane.IsOk() && !pane.IsShown()) {   // the others were brought back by the user
            pane.Show();
            hidden.Add(name);
        }
    }
    cfg->Write("/hidden_toolbars", hidden);
    Docking()->DetachPane(m_bar);
    Docking()->DetachPane(m_rail);
}

void Shell::StepBack()
{
    if (!m_aside)
        return;
    m_aside = false;
    HideToolbars();
    AddBars();
    Apply();
}

void Shell::UpdateWelcome()
{
    EditorBase* page = nullptr;
    EditorManager* editors = Manager::Get()->GetEditorManager();
    for (int i = 0; i < editors->GetEditorsCount() && !page; ++i)
        if (!editors->GetBuiltinEditor(i) && editors->GetEditor(i) && editors->GetEditor(i)->GetTitle() == _("Start here"))
            page = editors->GetEditor(i);
    wxHtmlWindow* original = nullptr;
    if (page)
        for (wxWindow* child : page->GetChildren())
            if (auto* html = dynamic_cast<wxHtmlWindow*>(child))
                original = html;

    if (m_welcome && (!original || m_welcome->Original() != original))
        m_welcome = nullptr;   // went away together with its page
    if (original && CurrentLook().shell && !m_welcome)
        m_welcome = new Welcome(original, m_actions);
    if (m_welcome)
        m_welcome->Keep();
}

void Shell::CaptionFollowsPage()
{
    wxAuiPaneInfo& side = Docking()->GetPane("ManagementPane");
    cbAuiNotebook* book = SideBook();
    if (!side.IsOk() || !book || book->GetSelection() == wxNOT_FOUND)
        return;
    const wxString title = PageTitle(book->GetPageText(book->GetSelection()));
    if (side.caption != title) {
        side.Caption(title);
        m_frame->Refresh(false);
    }
}

void Shell::Keep()
{
    if (!Docking() || m_aside || m_frame->IsBeingDeleted() || Manager::IsAppShuttingDown())
        return;
    UpdateWelcome();
    if (!m_bar)
        return;
    m_bar->Keep();
    m_rail->Keep();
    CaptionFollowsPage();
    // Loading a saved layout hides panes it has never heard of.
    bool changed = false;
    for (wxWindow* window : {static_cast<wxWindow*>(m_bar), static_cast<wxWindow*>(m_rail)}) {
        wxAuiPaneInfo& pane = Docking()->GetPane(window);
        if (pane.IsOk() && !pane.IsShown() && !m_frame->IsFullScreen() && (window == m_bar || CurrentLook().rail != Look::Hidden)) {
            pane.Show();
            changed = true;
        }
    }
    if (changed)
        Docking()->Update();
}

void Shell::RefreshBars()
{
    for (wxWindow* window : {static_cast<wxWindow*>(m_bar), static_cast<wxWindow*>(m_rail), static_cast<wxWindow*>(m_welcome)})
        if (window)
            window->Refresh();
}

} // namespace reforged
