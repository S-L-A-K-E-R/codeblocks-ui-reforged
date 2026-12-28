#include "sdk.h"
#include "art.h"
#include "native.h"
#include "paint.h"
#include "theme.h"
#include <wx/bmpbndl.h>
#include <wx/filename.h>

namespace reforged {

namespace {

HWND HandleOf(wxWindow* window) { return static_cast<HWND>(window->GetHandle()); }

/// Panel titles are small, spaced and quiet; the content is what matters.
wxString CaptionText(const wxString& text) { return text.Upper(); }

} // namespace

std::string IconForFile(const wxString& name)
{
    const wxString extension = name.AfterLast('.').Lower();
    if (extension == "h" || extension == "hpp" || extension == "hh" || extension == "hxx")
        return "file-header";
    for (const char* source : {"c", "cpp", "cc", "cxx", "d", "f", "f90", "s", "asm", "py", "rc"})
        if (extension == source)
            return "file-source";
    return "file";
}

// ---------------------------------------------------------------- docking

int DockArt::GetMetric(int id)
{
    const bool compact = CurrentLook().compact;
    switch (id) {
        case wxAUI_DOCKART_SASH_SIZE:        return Dip(nullptr, 5);
        case wxAUI_DOCKART_CAPTION_SIZE:     return Dip(nullptr, compact ? 25 : 31);
        case wxAUI_DOCKART_PANE_BORDER_SIZE: return 0;
        case wxAUI_DOCKART_PANE_BUTTON_SIZE: return Dip(nullptr, 20);
        case wxAUI_DOCKART_GRIPPER_SIZE:     return Dip(nullptr, 7);
        default:                             return wxAuiDefaultDockArt::GetMetric(id);
    }
}

wxColour DockArt::GetColour(int id)
{
    const Theme& t = Current();
    switch (id) {
        case wxAUI_DOCKART_BACKGROUND_COLOUR:                return t.chrome;
        case wxAUI_DOCKART_SASH_COLOUR:                      return t.line;
        case wxAUI_DOCKART_ACTIVE_CAPTION_TEXT_COLOUR:       return t.text;
        case wxAUI_DOCKART_INACTIVE_CAPTION_TEXT_COLOUR:     return t.muted;
        default:                                             return t.panel;
    }
}

void DockArt::DrawSash(wxDC& dc, wxWindow*, int orientation, const wxRect& rect)
{
    const Theme& t = Current();
    Canvas canvas(dc, rect, t.panel);
    // One hairline; the whole strip still drags.
    if (orientation == wxVERTICAL)
        canvas.Fill(RECT{rect.x + rect.width / 2, rect.y, rect.x + rect.width / 2 + 1, rect.GetBottom() + 1}, t.line);
    else
        canvas.Fill(RECT{rect.x, rect.y + rect.height / 2, rect.GetRight() + 1, rect.y + rect.height / 2 + 1}, t.line);
}

void DockArt::DrawBackground(wxDC& dc, wxWindow*, int, const wxRect& rect)
{
    if (!rect.IsEmpty())
        Canvas(dc, rect, Current().panel);
}

void DockArt::DrawCaption(wxDC& dc, wxWindow* window, const wxString& text, const wxRect& rect, wxAuiPaneInfo& pane)
{
    const Theme& t = Current();
    Canvas canvas(dc, rect, t.panel);
    const HWND handle = HandleOf(window);
    int buttons = 0;
    for (const bool shown : {pane.HasCloseButton(), pane.HasMaximizeButton(), pane.HasPinButton()})
        buttons += shown ? GetMetric(wxAUI_DOCKART_PANE_BUTTON_SIZE) : 0;
    RECT label = ToRect(rect);
    label.left += Dip(handle, 14);
    label.right -= buttons + Dip(handle, 6);
    SetTextCharacterExtra(canvas.Dc(), Dip(handle, 1));
    canvas.Text(CaptionText(text), label, FontOf(UiFont(handle, 0.86, true)),
                pane.HasFlag(wxAuiPaneInfo::optionActive) ? t.text : t.muted, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
}

void DockArt::DrawGripper(wxDC& dc, wxWindow* window, const wxRect& rect, wxAuiPaneInfo& pane)
{
    const Theme& t = Current();
    Canvas canvas(dc, rect, t.panel);
    const int step = Dip(HandleOf(window), 4);
    const double radius = step / 4.0;
    if (pane.HasGripperTop()) {
        for (int i = -1; i <= 1; ++i)
            canvas.Dot(rect.x + rect.width / 2.0 + i * step, rect.y + rect.height / 2.0, radius, t.line);
    } else {
        for (int i = -1; i <= 1; ++i)
            canvas.Dot(rect.x + rect.width / 2.0, rect.y + rect.height / 2.0 + i * step, radius, Mix(t.line, t.muted, 0.4));
    }
}

void DockArt::DrawBorder(wxDC&, wxWindow*, const wxRect&, wxAuiPaneInfo&) {}

void DockArt::DrawPaneButton(wxDC& dc, wxWindow* window, int button, int state, const wxRect& rect, wxAuiPaneInfo& pane)
{
    const Theme& t = Current();
    const HWND handle = HandleOf(window);
    const RECT cell = ToRect(rect);
    Canvas canvas(dc, cell, t.panel);
    const int size = Dip(handle, 18);
    const int x = (cell.left + cell.right - size) / 2, y = (cell.top + cell.bottom - size) / 2;
    if (state != wxAUI_BUTTON_STATE_NORMAL)
        canvas.Box(RECT{x, y, x + size, y + size}, std::min(4, CurrentLook().Radius()), Mix(t.panel, t.text, state == wxAUI_BUTTON_STATE_PRESSED ? 0.2 : 0.1));
    const char* icon = button == wxAUI_BUTTON_CLOSE ? "close" : button == wxAUI_BUTTON_PIN ? "pin" : pane.IsMaximized() ? "restore" : "maximize";
    canvas.Icon(icon, cell, Dip(handle, 14), state == wxAUI_BUTTON_STATE_NORMAL ? t.muted : t.text, t.accent);
}

// ---------------------------------------------------------------- tabs

wxColour TabArt::Paper() const
{
    const Theme& t = Current();
    return m_role == Editors ? Mix(t.panel, t.chrome, 0.35) : t.panel;
}

void TabArt::DrawBorder(wxDC&, wxWindow*, const wxRect&) {}

void TabArt::DrawBackground(wxDC& dc, wxWindow*, const wxRect& rect)
{
    if (rect.IsEmpty())
        return;
    Canvas canvas(dc, rect, Paper());
    const RECT area = ToRect(rect);
    const int y = m_flags & wxAUI_NB_BOTTOM ? area.top : area.bottom - 1;
    canvas.Fill(RECT{area.left, y, area.right, y + 1}, Current().line);
}

wxSize TabArt::GetTabSize(wxDC&, wxWindow* window, const wxString& caption, const wxBitmapBundle&, bool, int closeState, int* extent)
{
    const HWND handle = HandleOf(window);
    HDC dc = GetDC(handle);
    wxString text = caption;
    if (text.StartsWith("*"))
        text.Remove(0, 1);
    int width = Canvas::Measure(dc, text, FontOf(UiFont(handle))).cx + Dip(handle, 26);
    ReleaseDC(handle, dc);
    if (m_role == Editors)
        width += Dip(handle, 22);
    if (closeState != wxAUI_BUTTON_STATE_HIDDEN || m_role == Editors)
        width += Dip(handle, 18);
    *extent = width;
    return wxSize(width, m_tabCtrlHeight);
}

void TabArt::DrawTab(wxDC& dc, wxWindow* window, const wxAuiNotebookPage& page, const wxRect& in, int closeState,
                     wxRect* outTab, wxRect* outButton, int* extent)
{
    const Theme& t = Current();
    const HWND handle = HandleOf(window);
    const wxSize size = GetTabSize(dc, window, page.caption, page.bitmap, page.active, closeState, extent);
    const wxRect tab(in.x, in.y, size.x, in.height);
    *outTab = tab;

    const bool bottom = m_flags & wxAUI_NB_BOTTOM;
    const wxRect visible(tab.x, tab.y, std::min(tab.width, in.width), tab.height);
    if (visible.width <= 0)
        return;
    POINT mouse;
    GetCursorPos(&mouse);
    ScreenToClient(handle, &mouse);
    const bool hot = tab.Contains(mouse.x, mouse.y) && GetCapture() != handle;
    const bool modified = page.caption.StartsWith("*");
    const wxString caption = modified ? page.caption.Mid(1) : page.caption;

    const wxColour face = page.active ? (m_role == Editors ? t.editor : t.panel) : hot ? Mix(Paper(), t.text, 0.05) : Paper();
    Canvas canvas(dc, ToRect(visible), face);
    const RECT cell = ToRect(tab);
    if (!page.active || m_role == Panels)
        canvas.Fill(RECT{cell.left, bottom ? cell.top : cell.bottom - 1, cell.right, bottom ? cell.top + 1 : cell.bottom}, t.line);
    const int bar = std::max(2, Dip(handle, 2));
    if (page.active && m_role == Editors) {
        const int y = bottom ? cell.bottom - bar : cell.top;
        canvas.Fill(RECT{cell.left, y, cell.right, y + bar}, t.accent);
        canvas.Fill(RECT{cell.left, cell.top, cell.left + 1, cell.bottom}, t.line);
        canvas.Fill(RECT{cell.right - 1, cell.top, cell.right, cell.bottom}, t.line);
    } else if (page.active) {
        const int inset = Dip(handle, 11);
        const int y = bottom ? cell.top : cell.bottom - bar;
        canvas.Box(RECT{cell.left + inset, y, cell.right - inset, y + bar}, CurrentLook().corners == Look::Sharp ? 0 : 1, t.accent);
    }

    int x = cell.left + Dip(handle, m_role == Editors ? 11 : 13);
    const int icon = Dip(handle, 16);
    if (m_role == Editors) {
        const wxColour ink = page.active ? t.text : t.muted;
        const std::string name = page.window && page.window->GetName() == "StartHerePage" ? "home" : caption.Contains(".") ? IconForFile(caption) : "home";
        canvas.Icon(name, RECT{x, cell.top, x + icon, cell.bottom}, icon, ink, page.active ? t.accent : ink);
        x += icon + Dip(handle, 6);
    }   // panels read better without the small coloured pictures

    const bool closable = closeState != wxAUI_BUTTON_STATE_HIDDEN;
    const int button = Dip(handle, 18);
    const RECT close{cell.right - button - Dip(handle, 6), (cell.top + cell.bottom - button) / 2, cell.right - Dip(handle, 6), (cell.top + cell.bottom + button) / 2};
    RECT label{x, cell.top, closable || m_role == Editors ? close.left - Dip(handle, 2) : cell.right - Dip(handle, 6), cell.bottom};
    canvas.Text(caption, label, FontOf(UiFont(handle)), page.active ? t.text : t.muted, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    if (closable) {
        const bool over = closeState == wxAUI_BUTTON_STATE_HOVER || closeState == wxAUI_BUTTON_STATE_PRESSED;
        if (over)
            canvas.Box(close, std::min(4, CurrentLook().Radius()), Mix(face, t.text, 0.14));
        if (modified && !over)
            canvas.Dot((close.left + close.right) / 2.0, (close.top + close.bottom) / 2.0, Dip(handle, 4), t.accent);
        else if (over || page.active || hot)
            canvas.Icon("close", close, Dip(handle, 14), over ? t.text : t.muted, t.accent);
        *outButton = wxRect(close.left, close.top, button, button);
    } else if (modified) {
        canvas.Dot((close.left + close.right) / 2.0, (close.top + close.bottom) / 2.0, Dip(handle, 4), t.accent);
    }
}

void TabArt::DrawButton(wxDC& dc, wxWindow* window, const wxRect& in, int id, int state, int orientation, wxRect* out)
{
    if (state & wxAUI_BUTTON_STATE_HIDDEN)
        return;
    const Theme& t = Current();
    const HWND handle = HandleOf(window);
    const int width = Dip(handle, 24);
    wxRect rect(orientation == wxLEFT ? in.x : in.GetRight() + 1 - width, in.y, width, in.height);
    const RECT cell = ToRect(rect);
    {
        Canvas canvas(dc, cell, Paper());
        const int y = m_flags & wxAUI_NB_BOTTOM ? cell.top : cell.bottom - 1;
        canvas.Fill(RECT{cell.left, y, cell.right, y + 1}, t.line);
        if (state & (wxAUI_BUTTON_STATE_HOVER | wxAUI_BUTTON_STATE_PRESSED))
            canvas.Box(Inset(cell, 2, Dip(handle, 5)), std::min(4, CurrentLook().Radius()), Mix(Paper(), t.text, 0.1));
        const char* icon = id == wxAUI_BUTTON_LEFT ? "chevron-left" : id == wxAUI_BUTTON_RIGHT ? "chevron-right"
                         : id == wxAUI_BUTTON_WINDOWLIST ? "chevron-down" : "close";
        canvas.Icon(icon, cell, Dip(handle, 16), state & wxAUI_BUTTON_STATE_DISABLED ? t.line : t.text, t.accent);
    }
    *out = rect;
}

int TabArt::GetBestTabCtrlSize(wxWindow* window, const wxAuiNotebookPageArray&, const wxSize&)
{
    const int height = m_role == Editors ? 36 : 32;
    m_tabCtrlHeight = Dip(HandleOf(window), CurrentLook().compact ? height - 6 : height);
    return m_tabCtrlHeight;
}

// ---------------------------------------------------------------- icons

wxBitmap ArtProvider::CreateBitmap(const wxArtID& id, const wxArtClient& client, const wxSize& size)
{
    const std::string name = IconForStockId(id.ToStdString());
    if (name.empty() || !HasIcon(name))
        return wxBitmap();
    int pixels = size.x;
    if (pixels <= 0) {
        const auto component = client == wxART_MENU ? Manager::UIComponent::Menus
                             : client == wxART_TOOLBAR ? Manager::UIComponent::Toolbars : Manager::UIComponent::Main;
        pixels = std::max(16, Manager::Get()->GetImageSize(component));
    }
    return Icon(name, pixels, Current().text, Current().accent);
}

wxBitmapBundle ArtProvider::CreateBitmapBundle(const wxArtID& id, const wxArtClient& client, const wxSize& size)
{
    const wxBitmap bitmap = CreateBitmap(id, client, size);
    return bitmap.IsOk() ? wxBitmapBundle(bitmap) : wxBitmapBundle();
}

} // namespace reforged
