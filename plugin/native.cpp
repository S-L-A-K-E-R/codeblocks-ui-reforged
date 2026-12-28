// Draws native controls. Each window gets one outer subclass; the control keeps its behaviour,
// we take over what it looks like.
#include "sdk.h"
#include "art.h"
#include "native.h"
#include "paint.h"
#include "theme.h"
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/imaglist.h>
#include <wx/listctrl.h>
#include <wx/msw/private.h>
#include <wx/radiobut.h>
#include <wx/settings.h>
#include <wx/statusbr.h>
#include <wx/tglbtn.h>
#include <wx/toolbar.h>
#include <wx/treectrl.h>
#include <algorithm>
#include <map>
#include <unordered_map>

namespace reforged {

void DetachAll();

namespace {

enum class Kind {
    Plain, Frame, Dialog, Button, Group, Edit, Combo, ListBox, Tree, List, Header, Tabs,
    ToolBar, StatusBar, Progress, Track, Spin, Tip, Static, Rule, Grip
};

constexpr UINT_PTR SubclassId = 0xC4B0;
std::unordered_map<HWND, Kind> g_windows;
HWND g_hot = nullptr;      ///< Control under the mouse.
int g_hotRow = -1;         ///< Hovered row, tab or button inside it.

const Theme& T() { return Current(); }

wxString TextOf(HWND window)
{
    const int length = GetWindowTextLengthW(window);
    std::vector<wchar_t> buffer(length + 1);
    GetWindowTextW(window, buffer.data(), length + 1);
    return wxString(buffer.data());
}

HFONT FontOf(HWND window)
{
    const auto font = reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0));
    return font ? font : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
}

RECT ClientOf(HWND window)
{
    RECT r;
    GetClientRect(window, &r);
    return r;
}

bool KeyboardCues(HWND window) { return !(SendMessageW(window, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS); }
UINT PrefixFlag(HWND window) { return SendMessageW(window, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL ? DT_HIDEPREFIX : 0; }

Kind KindOf(HWND window)
{
    wchar_t raw[64] = L"";
    GetClassNameW(window, raw, 64);
    const wxString name = wxString(raw).Lower();
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    if (name == "button")
        return (style & BS_TYPEMASK) == BS_GROUPBOX ? Kind::Group : Kind::Button;
    if (name == "static") {
        const LONG_PTR type = style & SS_TYPEMASK;
        return type == SS_ETCHEDHORZ || type == SS_ETCHEDVERT || (style & SS_SUNKEN) ? Kind::Rule : Kind::Static;
    }
    static const std::map<wxString, Kind> kinds = {
        {"edit", Kind::Edit}, {"richedit20w", Kind::Edit}, {"richedit50w", Kind::Edit},
        {"combobox", Kind::Combo}, {"combolbox", Kind::ListBox}, {"listbox", Kind::ListBox},
        {"systreeview32", Kind::Tree}, {"syslistview32", Kind::List}, {"sysheader32", Kind::Header},
        {"systabcontrol32", Kind::Tabs}, {"_wx_systabctl32", Kind::Tabs}, {"scrollbar", Kind::Grip}, {"toolbarwindow32", Kind::ToolBar},
        {"msctls_statusbar32", Kind::StatusBar}, {"msctls_progress32", Kind::Progress},
        {"msctls_trackbar32", Kind::Track}, {"msctls_updown32", Kind::Spin}, {"tooltips_class32", Kind::Tip},
        {"#32770", Kind::Dialog},
    };
    const auto it = kinds.find(name);
    if (it != kinds.end())
        return it->second;
    return !(style & WS_CHILD) && (style & WS_CAPTION) == WS_CAPTION ? Kind::Frame : Kind::Plain;
}

/// The control's face colour; panes inside the main window sit on the panel colour, fields in dialogs stand out.
wxColour FieldColour(HWND window) { return InMainFrame(window) ? T().panel : T().editor; }

// ---------------------------------------------------------------- buttons

void DrawCheck(Canvas& canvas, HWND window, const RECT& box, int state, bool radio, bool hot, bool enabled)
{
    const Theme& t = T();
    const wxColour on = enabled ? t.accent : t.muted;
    const wxColour face = state ? on : hot ? Mix(t.raised, t.text, 0.08) : t.editor;
    const wxColour border = state ? on : hot && enabled ? t.accent : Mix(t.line, t.muted, 0.55);
    const double size = box.right - box.left;
    canvas.Box(box, radio ? size / 2 : std::min(4, CurrentLook().Radius()), face, border);
    const double cx = (box.left + box.right) / 2.0, cy = (box.top + box.bottom) / 2.0;
    if (state == BST_CHECKED && radio) {
        canvas.Dot(cx, cy, size * 0.19, t.onAccent);
    } else if (state == BST_CHECKED) {
        const double pen = std::max(1.6, size * 0.11);
        canvas.Line(cx - size * 0.24, cy + size * 0.01, cx - size * 0.06, cy + size * 0.19, t.onAccent, pen);
        canvas.Line(cx - size * 0.06, cy + size * 0.19, cx + size * 0.25, cy - size * 0.18, t.onAccent, pen);
    } else if (state == BST_INDETERMINATE) {
        canvas.Line(cx - size * 0.2, cy, cx + size * 0.2, cy, t.onAccent, std::max(1.6, size * 0.12));
    }
    (void)window;
}

void PaintButton(HWND window, HDC dc)
{
    const Theme& t = T();
    const RECT area = ClientOf(window);
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    const int type = style & BS_TYPEMASK;
    const bool enabled = IsWindowEnabled(window);
    const bool hot = enabled && g_hot == window;
    wxWindow* control = wxFindWinFromHandle(window);

    // wxWidgets turns coloured check boxes into owner-drawn buttons, so ask the object first.
    auto* check = dynamic_cast<wxCheckBox*>(control);
    auto* radio = dynamic_cast<wxRadioButton*>(control);
    auto* toggle = dynamic_cast<wxToggleButton*>(control);
    int state = SendMessageW(window, BM_GETCHECK, 0, 0);
    if (check)
        state = check->Is3State() ? int(check->Get3StateValue()) : check->GetValue();
    else if (radio)
        state = radio->GetValue();
    else if (toggle)
        state = toggle->GetValue();
    const bool isRadio = radio || type == BS_RADIOBUTTON || type == BS_AUTORADIOBUTTON;
    const bool isCheck = check || type == BS_CHECKBOX || type == BS_AUTOCHECKBOX || type == BS_3STATE || type == BS_AUTO3STATE;

    Canvas canvas(dc, area, PaperOf(window));
    const wxString text = TextOf(window);
    const UINT prefix = PrefixFlag(window);
    const bool focused = GetFocus() == window && KeyboardCues(window);

    if ((isRadio || isCheck) && !(style & BS_PUSHLIKE)) {
        const int size = Dip(window, 16), gap = Dip(window, 7);
        const int y = (area.bottom - size) / 2;
        const bool right = (style & BS_LEFTTEXT) != 0;
        const RECT box = right ? RECT{area.right - size, y, area.right, y + size} : RECT{0, y, size, y + size};
        DrawCheck(canvas, window, box, state, isRadio, hot, enabled);
        RECT label = area;
        (right ? label.right : label.left) = right ? box.left - gap : box.right + gap;
        canvas.Text(text, label, FontOf(window), enabled ? t.text : t.muted, DT_SINGLELINE | DT_VCENTER | prefix);
        if (focused) {
            const SIZE extent = Canvas::Measure(canvas.Dc(), text, FontOf(window));
            canvas.Line(label.left, (area.bottom + extent.cy) / 2 + 1.5, label.left + extent.cx, (area.bottom + extent.cy) / 2 + 1.5, t.accent, 1.5);
        }
        return;
    }

    const bool primary = type == BS_DEFPUSHBUTTON;
    const bool pressed = SendMessageW(window, BM_GETSTATE, 0, 0) & BST_PUSHED;
    const bool latched = (toggle || (style & BS_PUSHLIKE)) && state;
    auto* any = dynamic_cast<wxAnyButton*>(control);
    const bool flat = control && control->HasFlag(wxBORDER_NONE);
    wxColour face = primary || latched ? t.accent : t.raised;
    if (flat && !latched)
        face = PaperOf(window);
    if (!enabled)
        face = Mix(PaperOf(window), t.raised, 0.6);
    else if (pressed)
        face = Mix(face, t.text, 0.18);
    else if (hot)
        face = Mix(face, t.text, 0.09);
    const wxColour ink = !enabled ? t.muted : primary || latched ? Readable(t.onAccent, face) : t.text;
    const wxColour border = focused ? t.accent : primary || flat || latched ? face : Mix(t.line, t.muted, 0.2);
    canvas.Box(area, CurrentLook().Radius(), face, border);
    if (focused)
        canvas.Box(Inset(area, 2, 2), std::max(0, CurrentLook().Radius() - 2), wxColour(), primary ? t.onAccent : t.accent);

    wxBitmap bitmap;
    if (any)
        bitmap = any->GetBitmap();
    const SIZE extent = text.empty() ? SIZE{0, 0} : Canvas::Measure(canvas.Dc(), text, FontOf(window));
    RECT label = area;
    if (bitmap.IsOk()) {
        const int gap = text.empty() ? 0 : Dip(window, 6);
        const int x = std::max<int>((area.right - bitmap.GetWidth() - gap - extent.cx) / 2, 2);
        canvas.Bitmap(bitmap, x, (area.bottom - bitmap.GetHeight()) / 2, enabled ? 255 : 100);
        label.left = x + bitmap.GetWidth() + gap;
        canvas.Text(text, label, FontOf(window), ink, DT_SINGLELINE | DT_VCENTER | prefix);
    } else if (text.Contains("\n")) {
        RECT measured = area;
        DrawTextW(canvas.Dc(), text.wc_str(), -1, &measured, DT_CALCRECT | DT_CENTER | DT_WORDBREAK);
        label.top = (area.bottom - (measured.bottom - measured.top)) / 2;
        canvas.Text(text, label, FontOf(window), ink, DT_CENTER | DT_WORDBREAK | prefix);
    } else {
        canvas.Text(text, label, FontOf(window), ink, DT_SINGLELINE | DT_VCENTER | DT_CENTER | prefix);
    }
}

/// Removes the areas of other controls that sit on top of `window` (siblings in the same dialog).
void ExcludeNeighbours(HWND window, HDC dc)
{
    const HWND parent = GetParent(window);
    for (HWND other = GetWindow(parent, GW_CHILD); other; other = GetWindow(other, GW_HWNDNEXT)) {
        if (other == window || !IsWindowVisible(other))
            continue;
        RECT r, mine;
        GetWindowRect(other, &r);
        GetWindowRect(window, &mine);
        RECT common;
        if (!IntersectRect(&common, &r, &mine) || EqualRect(&common, &mine))
            continue;
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&r), 2);
        ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom);
    }
    for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        if (!IsWindowVisible(child))
            continue;
        RECT r;
        GetWindowRect(child, &r);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&r), 2);
        ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom);
    }
}

void PaintGroup(HWND window, HDC dc)
{
    const Theme& t = T();
    const RECT area = ClientOf(window);
    ExcludeNeighbours(window, dc);
    Canvas canvas(dc, area, PaperOf(window));
    const wxString text = TextOf(window);
    const SIZE extent = Canvas::Measure(canvas.Dc(), text, FontOf(window));
    RECT frame = area;
    if (!text.empty())
        frame.top += extent.cy / 2;
    canvas.Box(frame, CurrentLook().Radius(), wxColour(), t.line);
    if (!text.empty()) {
        const int x = Dip(window, 10), pad = Dip(window, 5);
        canvas.Fill(RECT{x - pad, 0, x + extent.cx + pad, extent.cy}, PaperOf(window));
        canvas.Text(text, RECT{x, 0, area.right, extent.cy}, FontOf(window),
                    IsWindowEnabled(window) ? Readable(t.accent, PaperOf(window)) : t.muted, DT_SINGLELINE);
    }
}

// ---------------------------------------------------------------- fields

/// Repaints the frame Windows draws around fields, lists and trees.
void PaintFieldBorder(HWND window)
{
    if (!(GetWindowLongPtrW(window, GWL_STYLE) & WS_CHILD))
        return;
    // Measured rather than read from the style bits: wxWidgets also draws borders of its own.
    RECT outer;
    POINT origin{0, 0};
    GetWindowRect(window, &outer);
    ClientToScreen(window, &origin);
    const int thickness = std::min<int>(origin.x - outer.left, origin.y - outer.top);
    if (thickness <= 0 || thickness > Dip(window, 4))
        return;
    const Theme& t = T();
    RECT r;
    GetWindowRect(window, &r);
    OffsetRect(&r, -r.left, -r.top);
    HDC dc = GetWindowDC(window);
    ExcludeClipRect(dc, thickness, thickness, r.right - thickness, r.bottom - thickness);
    const bool field = g_windows[window] == Kind::Edit && !(GetWindowLongPtrW(window, GWL_STYLE) & ES_MULTILINE);
    const bool quiet = InMainFrame(window) && !field;
    const bool focused = GetFocus() == window;
    const wxColour face = FieldColour(window);
    {
        Canvas canvas(dc, r, quiet ? face : PaperOf(window));
        if (!quiet)
            canvas.Box(r, std::min(3, CurrentLook().Radius()), face, focused ? t.accent : Mix(t.line, t.muted, 0.35));
    }
    ReleaseDC(window, dc);
}

void PaintCombo(HWND window, HDC dc)
{
    const Theme& t = T();
    const RECT area = ClientOf(window);
    const bool enabled = IsWindowEnabled(window), hot = enabled && g_hot == window;
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    const bool list = (style & 3) == CBS_DROPDOWNLIST;
    COMBOBOXINFO info{sizeof info};
    GetComboBoxInfo(window, &info);
    if (info.hwndItem && info.hwndItem != window) {
        RECT edit;
        GetWindowRect(info.hwndItem, &edit);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&edit), 2);
        ExcludeClipRect(dc, edit.left, edit.top, edit.right, edit.bottom);
    }
    Canvas canvas(dc, area, PaperOf(window));
    const bool open = SendMessageW(window, CB_GETDROPPEDSTATE, 0, 0);
    const bool focused = GetFocus() == window || (info.hwndItem && GetFocus() == info.hwndItem);
    const wxColour face = list ? Mix(t.raised, t.text, hot ? 0.09 : 0.0) : FieldColour(window);
    canvas.Box(area, CurrentLook().Radius(), face, open || focused ? t.accent : Mix(t.line, t.muted, 0.2));
    const int arrow = Dip(window, 22);
    canvas.Icon("chevron-down", RECT{area.right - arrow, 0, area.right - Dip(window, 2), area.bottom}, Dip(window, 16),
                enabled ? t.muted : t.line, t.accent);
    if (list) {
        RECT label{Dip(window, 8), 0, area.right - arrow, area.bottom};
        canvas.Text(TextOf(window), label, FontOf(window), enabled ? t.text : t.muted,
                    DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
}

void PaintListBox(HWND window, HDC dc)
{
    const Theme& t = T();
    const RECT area = ClientOf(window);
    wchar_t name[16];
    GetClassNameW(window, name, 16);
    const bool popup = lstrcmpiW(name, L"ComboLBox") == 0;
    const wxColour face = popup ? t.raised : FieldColour(window);
    Canvas canvas(dc, area, face);
    const int count = SendMessageW(window, LB_GETCOUNT, 0, 0);
    const bool multiple = GetWindowLongPtrW(window, GWL_STYLE) & (LBS_MULTIPLESEL | LBS_EXTENDEDSEL);
    for (int i = SendMessageW(window, LB_GETTOPINDEX, 0, 0); i < count; ++i) {
        RECT row;
        if (SendMessageW(window, LB_GETITEMRECT, i, reinterpret_cast<LPARAM>(&row)) == LB_ERR || row.top >= area.bottom)
            break;
        const int length = SendMessageW(window, LB_GETTEXTLEN, i, 0);
        if (length < 0)
            continue;
        std::vector<wchar_t> text(length + 1);
        SendMessageW(window, LB_GETTEXT, i, reinterpret_cast<LPARAM>(text.data()));
        const bool selected = multiple ? SendMessageW(window, LB_GETSEL, i, 0) > 0 : SendMessageW(window, LB_GETCURSEL, 0, 0) == i;
        if (selected)
            canvas.Box(Inset(row, 2, 0), std::min(4, CurrentLook().Radius()), t.selection);
        row.left += Dip(window, 7);
        canvas.Text(wxString(text.data()), row, FontOf(window), t.text, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_EXPANDTABS);
    }
}

void PaintSpin(HWND window, HDC dc)
{
    const Theme& t = T();
    const RECT area = ClientOf(window);
    Canvas canvas(dc, area, PaperOf(window));
    canvas.Box(area, std::min(3, CurrentLook().Radius()), t.raised, Mix(t.line, t.muted, 0.2));
    const bool horizontal = GetWindowLongPtrW(window, GWL_STYLE) & UDS_HORZ;
    RECT first = area, second = area;
    if (horizontal)
        first.right = second.left = area.right / 2;
    else
        first.bottom = second.top = area.bottom / 2;
    const int size = Dip(window, 12);
    canvas.Icon(horizontal ? "chevron-left" : "chevron-up", first, size, t.muted, t.accent);
    canvas.Icon(horizontal ? "chevron-right" : "chevron-down", second, size, t.muted, t.accent);
}

// ---------------------------------------------------------------- trees and lists

/// Rows start a little to the right of where Windows thinks, so icons do not touch the edge.
int TreeInset(HWND window) { return Dip(window, 10); }

int TreeRowAt(HWND window, LPARAM point)
{
    TVHITTESTINFO hit{};
    hit.pt = POINT{GET_X_LPARAM(point), GET_Y_LPARAM(point)};
    TreeView_HitTest(window, &hit);
    return static_cast<int>(reinterpret_cast<LONG_PTR>(hit.hItem) & 0x7fffffff);
}

/// Our icon for a row of the project tree, from its FileVisualState; version control states keep theirs.
std::string ProjectIcon(int state, const wxString& label)
{
    switch (state) {
        case fvsNormal:             return IconForFile(label);
        case fvsMissing:            return "file-missing";
        case fvsModified:           return "file-modified";
        case fvsReadOnly:           return "file-locked";
        case fvsWorkspace:
        case fvsWorkspaceReadOnly:  return "workspace";
        case fvsProject:
        case fvsProjectReadOnly:    return "project";
        case fvsFolder:             return "folder";
        case fvsVirtualFolder:      return "folder-virtual";
        default:                    return "";
    }
}

void PaintTree(HWND window, HDC dc)
{
    const Theme& t = T();
    const RECT area = ClientOf(window);
    auto* tree = dynamic_cast<wxTreeCtrl*>(wxFindWinFromHandle(window));
    const wxColour paper = FieldColour(window);
    Canvas canvas(dc, area, paper);
    const HIMAGELIST images = TreeView_GetImageList(window, TVSIL_NORMAL);
    const HIMAGELIST states = TreeView_GetImageList(window, TVSIL_STATE);
    int iconWidth = 0, iconHeight = 0, stateWidth = 0, stateHeight = 0;
    if (images)
        ImageList_GetIconSize(images, &iconWidth, &iconHeight);
    if (states)
        ImageList_GetIconSize(states, &stateWidth, &stateHeight);
    const int indent = TreeView_GetIndent(window);
    const bool buttons = GetWindowLongPtrW(window, GWL_STYLE) & TVS_HASBUTTONS;
    const bool focused = GetFocus() == window;
    const bool projects = tree && tree == Manager::Get()->GetProjectManager()->GetUI().GetTree();

    for (HTREEITEM item = TreeView_GetFirstVisible(window); item; item = TreeView_GetNextVisible(window, item)) {
        RECT row, label;
        if (!TreeView_GetItemRect(window, item, &row, FALSE) || row.top >= area.bottom)
            break;
        TreeView_GetItemRect(window, item, &label, TRUE);
        OffsetRect(&label, TreeInset(window), 0);
        wchar_t text[512] = L"";
        TVITEMW info{};
        info.mask = TVIF_TEXT | TVIF_IMAGE | TVIF_SELECTEDIMAGE | TVIF_STATE | TVIF_CHILDREN;
        info.hItem = item;
        info.stateMask = 0xffff;
        info.pszText = text;
        info.cchTextMax = 512;
        TreeView_GetItem(window, &info);

        const bool selected = info.state & (TVIS_SELECTED | TVIS_DROPHILITED);
        const bool hot = g_hot == window && g_hotRow == static_cast<int>(reinterpret_cast<LONG_PTR>(item) & 0x7fffffff);
        const RECT pill = Inset(RECT{0, row.top, area.right, row.bottom}, Dip(window, 4), 1);
        wxColour face = paper;
        if (selected)
            face = focused ? t.selection : Mix(t.selection, paper, 0.45);
        else if (hot)
            face = Mix(paper, t.text, 0.06);
        if (face != paper)
            canvas.Box(pill, CurrentLook().Radius(), face);

        int x = label.left - Dip(window, 3);
        if (images) {
            const int image = selected && info.iSelectedImage >= 0 ? info.iSelectedImage : info.iImage;
            x -= iconWidth;
            const std::string own = projects ? ProjectIcon(image, wxString(text)) : "";
            if (!own.empty())
                canvas.Icon(own, RECT{x, row.top, x + iconWidth, row.bottom}, Dip(window, 16), t.text, t.accent);
            else if (image >= 0 && image != I_IMAGENONE)
                ImageList_Draw(images, image, canvas.Dc(), x, (row.top + row.bottom - iconHeight) / 2, ILD_TRANSPARENT);
        }
        if (states && (info.state & TVIS_STATEIMAGEMASK)) {
            x -= stateWidth;
            ImageList_Draw(states, (info.state & TVIS_STATEIMAGEMASK) >> 12, canvas.Dc(), x, (row.top + row.bottom - stateHeight) / 2, ILD_TRANSPARENT);
        }
        if (buttons && info.cChildren) {
            const RECT button{x - indent, row.top, x, row.bottom};
            canvas.Icon(info.state & TVIS_EXPANDED ? "chevron-down" : "chevron-right", button, Dip(window, 14), hot ? t.text : t.muted, t.accent);
        }

        wxColour ink = t.text;
        wxFont custom;
        if (tree) {
            const wxTreeItemId id(item);
            const wxColour own = tree->GetItemTextColour(id);
            if (own.IsOk() && own != *wxBLACK && own != tree->GetForegroundColour())
                ink = own;
            custom = tree->GetItemFont(id);
        }
        ink = Readable(ink, face, 4.0);
        HFONT font = custom.IsOk() ? reforged::FontOf(custom) : FontOf(window);
        HFONT bold = nullptr;
        if (info.state & TVIS_BOLD) {
            LOGFONTW description;
            GetObjectW(font, sizeof description, &description);
            description.lfWeight = FW_SEMIBOLD;
            font = bold = CreateFontIndirectW(&description);
        }
        RECT textArea{label.left + Dip(window, 2), row.top, std::max(label.right + 200, area.right), row.bottom};
        canvas.Text(wxString(text), textArea, font, ink, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        if (bold)
            DeleteObject(bold);
    }
}

void PaintHeader(HWND window, HDC dc)
{
    const Theme& t = T();
    const RECT area = ClientOf(window);
    const wxColour paper = Mix(t.panel, t.raised, 0.35);
    Canvas canvas(dc, area, paper);
    const int count = Header_GetItemCount(window);
    for (int i = 0; i < count; ++i) {
        RECT cell;
        Header_GetItemRect(window, i, &cell);
        wchar_t text[256] = L"";
        HDITEMW item{};
        item.mask = HDI_TEXT | HDI_FORMAT;
        item.pszText = text;
        item.cchTextMax = 256;
        SendMessageW(window, HDM_GETITEMW, i, reinterpret_cast<LPARAM>(&item));
        if (g_hot == window && g_hotRow == i)
            canvas.Fill(cell, Mix(paper, t.text, 0.06));
        RECT label = Inset(cell, Dip(window, 7), 0);
        if (item.fmt & (HDF_SORTUP | HDF_SORTDOWN)) {
            canvas.Icon(item.fmt & HDF_SORTUP ? "chevron-up" : "chevron-down",
                        RECT{cell.right - Dip(window, 20), 0, cell.right, area.bottom}, Dip(window, 14), t.accent, t.accent);
            label.right -= Dip(window, 16);
        }
        const UINT align = (item.fmt & HDF_JUSTIFYMASK) == HDF_RIGHT ? DT_RIGHT : (item.fmt & HDF_JUSTIFYMASK) == HDF_CENTER ? DT_CENTER : DT_LEFT;
        canvas.Text(wxString(text), label, FontOf(window), t.muted, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX | align);
        canvas.Line(cell.right - 0.5, Dip(window, 6), cell.right - 0.5, area.bottom - Dip(window, 6), t.line);
    }
    canvas.Fill(RECT{0, area.bottom - 1, area.right, area.bottom}, t.line);
}

// ---------------------------------------------------------------- tabs, bars, progress

void PaintTabs(HWND window, HDC dc)
{
    const Theme& t = T();
    const RECT area = ClientOf(window);
    for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        if (!IsWindowVisible(child))
            continue;
        RECT r;
        GetWindowRect(child, &r);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&r), 2);
        ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom);
    }
    const wxColour paper = PaperOf(window);
    Canvas canvas(dc, area, paper);
    const int count = TabCtrl_GetItemCount(window), selected = TabCtrl_GetCurSel(window);
    if (!count)
        return;
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    const bool vertical = style & TCS_VERTICAL, bottom = !vertical && (style & TCS_BOTTOM);
    RECT first;
    TabCtrl_GetItemRect(window, 0, &first);
    if (!vertical) {
        RECT last;
        TabCtrl_GetItemRect(window, count - 1, &last);
        const int edge = bottom ? std::min(first.top, last.top) : std::max(first.bottom, last.bottom);
        canvas.Fill(RECT{0, edge, area.right, edge + 1}, t.line);
    }
    const HIMAGELIST images = TabCtrl_GetImageList(window);
    for (int i = 0; i < count; ++i) {
        RECT tab;
        TabCtrl_GetItemRect(window, i, &tab);
        wchar_t text[256] = L"";
        TCITEMW item{};
        item.mask = TCIF_TEXT | TCIF_IMAGE;
        item.pszText = text;
        item.cchTextMax = 256;
        SendMessageW(window, TCM_GETITEMW, i, reinterpret_cast<LPARAM>(&item));
        const bool active = i == selected, hot = g_hot == window && g_hotRow == i;
        if (hot && !active)
            canvas.Box(Inset(tab, 2, 3), CurrentLook().Radius(), Mix(paper, t.text, 0.07));
        if (active) {
            const int bar = std::max(2, Dip(window, 2));
            const int inset = Dip(window, 6);
            const RECT mark = vertical ? RECT{tab.left, tab.top + inset, tab.left + bar, tab.bottom - inset}
                            : bottom   ? RECT{tab.left + inset, tab.top, tab.right - inset, tab.top + bar}
                                       : RECT{tab.left + inset, tab.bottom - bar + 1, tab.right - inset, tab.bottom + 1};
            canvas.Box(mark, CurrentLook().corners == Look::Sharp ? 0 : 1, t.accent);
        }
        RECT label = tab;
        if (images && item.iImage >= 0) {
            int w, h;
            ImageList_GetIconSize(images, &w, &h);
            ImageList_Draw(images, item.iImage, canvas.Dc(), tab.left + Dip(window, 6), (tab.top + tab.bottom - h) / 2, ILD_TRANSPARENT);
            label.left += w + Dip(window, 6);
        }
        canvas.Text(wxString(text), label, FontOf(window), active ? t.text : t.muted, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
    }
}

void PaintToolBar(HWND window, HDC dc)
{
    const Theme& t = T();
    const RECT area = ClientOf(window);
    for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        if (!IsWindowVisible(child))
            continue;
        RECT r;
        GetWindowRect(child, &r);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&r), 2);
        ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom);
    }
    auto* bar = dynamic_cast<wxToolBar*>(wxFindWinFromHandle(window));
    Canvas canvas(dc, area, t.panel);
    const int count = SendMessageW(window, TB_BUTTONCOUNT, 0, 0);
    const int hotItem = g_hot == window ? int(SendMessageW(window, TB_GETHOTITEM, 0, 0)) : -1;
    for (int i = 0; i < count; ++i) {
        RECT cell;
        TBBUTTON button{};
        SendMessageW(window, TB_GETBUTTON, i, reinterpret_cast<LPARAM>(&button));
        if ((button.fsState & TBSTATE_HIDDEN) || !SendMessageW(window, TB_GETITEMRECT, i, reinterpret_cast<LPARAM>(&cell)))
            continue;
        wxToolBarToolBase* tool = bar ? bar->FindById(static_cast<short>(button.idCommand)) : nullptr;
        if (button.fsStyle & BTNS_SEP) {
            if (!tool || !tool->IsControl()) {
                const double x = (cell.left + cell.right) / 2 + 0.5;
                canvas.Line(x, cell.top + Dip(window, 5), x, cell.bottom - Dip(window, 5), t.line);
            }
            continue;
        }
        const bool enabled = button.fsState & TBSTATE_ENABLED;
        const bool down = button.fsState & TBSTATE_PRESSED, checked = button.fsState & TBSTATE_CHECKED;
        if (checked)
            canvas.Box(Inset(cell, 1, 1), CurrentLook().Radius(), t.selection);
        else if (enabled && (down || hotItem == i))
            canvas.Box(Inset(cell, 1, 1), CurrentLook().Radius(), Mix(t.panel, t.text, down ? 0.16 : 0.09));
        const std::string icon = IconForCommand(static_cast<short>(button.idCommand));
        const wxBitmap original = tool ? tool->GetNormalBitmap() : wxBitmap();
        const int size = original.IsOk() ? original.GetWidth() : Dip(window, 18);
        if (!icon.empty())
            canvas.Bitmap(reforged::Icon(icon, size, t.text, t.accent), (cell.left + cell.right - size) / 2,
                          (cell.top + cell.bottom - size) / 2, enabled ? 255 : 85);
        else if (original.IsOk())
            canvas.Bitmap(original, (cell.left + cell.right - size) / 2, (cell.top + cell.bottom - original.GetHeight()) / 2, enabled ? 255 : 85);
    }
}

void PaintStatusBar(HWND window, HDC dc)
{
    const Theme& t = T();
    const RECT area = ClientOf(window);
    auto* bar = dynamic_cast<wxStatusBar*>(wxFindWinFromHandle(window));
    for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        if (!IsWindowVisible(child))
            continue;
        RECT r;
        GetWindowRect(child, &r);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&r), 2);
        ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom);
    }
    const wxColour paper = InMainFrame(window) ? t.chrome : t.panel;
    const wxColour ink = InMainFrame(window) ? t.ChromeMuted() : t.muted;
    Canvas canvas(dc, area, paper);
    const int parts = SendMessageW(window, SB_GETPARTS, 0, 0);
    for (int i = 0; i < parts; ++i) {
        RECT cell;
        SendMessageW(window, SB_GETRECT, i, reinterpret_cast<LPARAM>(&cell));
        wxString text;
        if (bar && i < bar->GetFieldsCount())
            text = bar->GetStatusText(i);
        else {
            std::vector<wchar_t> buffer(LOWORD(SendMessageW(window, SB_GETTEXTLENGTHW, i, 0)) + 1);
            SendMessageW(window, SB_GETTEXTW, i, reinterpret_cast<LPARAM>(buffer.data()));
            text = buffer.data();
        }
        cell.top = 0;
        cell.bottom = area.bottom;
        canvas.Text(text, Inset(cell, Dip(window, 7), 0), FontOf(window), ink, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
}

void PaintProgress(HWND window, HDC dc)
{
    const Theme& t = T();
    const RECT area = ClientOf(window);
    PBRANGE range{};
    SendMessageW(window, PBM_GETRANGE, TRUE, reinterpret_cast<LPARAM>(&range));
    const int position = SendMessageW(window, PBM_GETPOS, 0, 0);
    Canvas canvas(dc, area, PaperOf(window));
    const double radius = CurrentLook().corners == Look::Sharp ? 0 : area.bottom / 2.0;
    canvas.Box(area, radius, t.raised);
    if (range.iHigh > range.iLow && position > range.iLow) {
        RECT done = area;
        done.right = MulDiv(area.right, position - range.iLow, range.iHigh - range.iLow);
        canvas.Box(done, radius, t.accent);
    }
}

void PaintGrip(HWND window, HDC dc)
{
    const RECT area = ClientOf(window);
    Canvas canvas(dc, area, PaperOf(window));
    const int step = Dip(window, 4);
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column <= row; ++column)
            canvas.Dot(area.right - Dip(window, 3) - column * step, area.bottom - Dip(window, 3) - (2 - row) * step, Dip(window, 1), Current().line);
}

// ---------------------------------------------------------------- notifications sent to parents

LRESULT CustomDrawList(HWND parent, NMLVCUSTOMDRAW* draw, LRESULT fromControl)
{
    const Theme& t = T();
    const HWND list = draw->nmcd.hdr.hwndFrom;
    if (draw->nmcd.dwDrawStage == CDDS_PREPAINT)
        return fromControl | CDRF_NOTIFYITEMDRAW;
    if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
        if (fromControl & CDRF_SKIPDEFAULT)
            return fromControl;   // wxWidgets drew the row itself, with our system colours
        const wxColour paper = FieldColour(list);
        const bool selected = ListView_GetItemState(list, draw->nmcd.dwItemSpec, LVIS_SELECTED);
        const wxColour face = selected ? (GetFocus() == list ? t.selection : Mix(t.selection, paper, 0.4)) : paper;
        wxColour ink(GetRValue(draw->clrText), GetGValue(draw->clrText), GetBValue(draw->clrText));
        if (draw->clrText == CLR_DEFAULT || draw->clrText == 0)
            ink = t.text;
        draw->clrText = Rgb(Readable(ink, face, 4.0));
        draw->clrTextBk = Rgb(face);
        // Clearing these keeps Windows from painting its own blue highlight over ours.
        draw->nmcd.uItemState &= ~(CDIS_SELECTED | CDIS_FOCUS | CDIS_HOT);
        return fromControl | CDRF_NEWFONT;
    }
    (void)parent;
    return fromControl;
}

LRESULT CustomDrawTrack(NMCUSTOMDRAW* draw)
{
    const Theme& t = T();
    const HWND window = draw->hdr.hwndFrom;
    if (draw->dwDrawStage == CDDS_PREPAINT)
        return CDRF_NOTIFYITEMDRAW;
    if (draw->dwDrawStage != CDDS_ITEMPREPAINT)
        return CDRF_DODEFAULT;
    if (draw->dwItemSpec == TBCD_CHANNEL) {
        Canvas canvas(draw->hdc, draw->rc, PaperOf(window));
        canvas.Box(draw->rc, 2, t.line);
        return CDRF_SKIPDEFAULT;
    }
    if (draw->dwItemSpec == TBCD_THUMB) {
        Canvas canvas(draw->hdc, draw->rc, PaperOf(window));
        canvas.Box(draw->rc, CurrentLook().Radius(), IsWindowEnabled(window) ? t.accent : t.muted);
        return CDRF_SKIPDEFAULT;
    }
    return CDRF_DODEFAULT;
}

/// After the parent chose colours for a child, replace whatever is still the Windows default.
LRESULT ThemeControlColours(UINT message, HDC dc, HWND child, LRESULT brush)
{
    const Theme& t = T();
    const COLORREF ink = GetTextColor(dc);
    const bool field = message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX;
    if (ink == RGB(0, 0, 0) || ink == ::GetSysColor(COLOR_WINDOWTEXT) || ink == ::GetSysColor(COLOR_BTNTEXT))
        SetTextColor(dc, Rgb(t.text));
    LOGBRUSH description{};
    const bool readable = brush && GetObjectW(reinterpret_cast<HGDIOBJ>(brush), sizeof description, &description);
    const bool windowsDefault = !readable || description.lbColor == ::GetSysColor(COLOR_BTNFACE) || description.lbColor == ::GetSysColor(COLOR_WINDOW);
    if (field && (windowsDefault || description.lbColor == Rgb(t.editor))) {
        wchar_t name[16];
        GetClassNameW(child, name, 16);
        const wxColour face = lstrcmpiW(name, L"ComboLBox") == 0 ? t.raised : FieldColour(child);
        SetBkColor(dc, Rgb(face));
        return reinterpret_cast<LRESULT>(BrushFor(face));
    }
    if (windowsDefault) {
        SetBkColor(dc, Rgb(t.panel));
        return reinterpret_cast<LRESULT>(BrushFor(t.panel));
    }
    // Labels with a colour of their own, such as dark red hints, stay legible on dark themes.
    const wxColour paper(GetRValue(description.lbColor), GetGValue(description.lbColor), GetBValue(description.lbColor));
    const COLORREF chosen = GetTextColor(dc);
    SetTextColor(dc, Rgb(Readable(wxColour(GetRValue(chosen), GetGValue(chosen), GetBValue(chosen)), paper, 4.0)));
    return brush;
}

// ---------------------------------------------------------------- the subclass

/// Lists that draw their own entries also draw the closed box; combos with a text field do not.
bool OwnerDrawnList(HWND window)
{
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    return (style & (CBS_OWNERDRAWFIXED | CBS_OWNERDRAWVARIABLE)) && (style & 3) == CBS_DROPDOWNLIST;
}

using Painter = void (*)(HWND, HDC);
Painter PainterFor(Kind kind, HWND window)
{
    switch (kind) {
        case Kind::Button:    return PaintButton;
        case Kind::Group:     return PaintGroup;
        case Kind::Combo:     return OwnerDrawnList(window) ? nullptr : PaintCombo;
        case Kind::ListBox:   return GetWindowLongPtrW(window, GWL_STYLE) & (LBS_OWNERDRAWFIXED | LBS_OWNERDRAWVARIABLE) ? nullptr : PaintListBox;
        case Kind::Tree:      return PaintTree;
        case Kind::Header:    return PaintHeader;
        case Kind::Tabs:      return PaintTabs;
        case Kind::ToolBar:   return PaintToolBar;
        case Kind::StatusBar: return PaintStatusBar;
        case Kind::Progress:  return PaintProgress;
        case Kind::Spin:      return PaintSpin;
        case Kind::Grip:      return GetWindowLongPtrW(window, GWL_STYLE) & (SBS_SIZEGRIP | SBS_SIZEBOX) ? PaintGrip : nullptr;
        default:              return nullptr;
    }
}

void SetHot(HWND window, int row)
{
    if (g_hot == window && g_hotRow == row)
        return;
    const HWND previous = g_hot;
    g_hot = window;
    g_hotRow = row;
    if (previous && previous != window && IsWindow(previous))
        InvalidateRect(previous, nullptr, FALSE);
    if (window)
        InvalidateRect(window, nullptr, FALSE);
}

int HotRowAt(Kind kind, HWND window, LPARAM point)
{
    if (kind == Kind::Tree)
        return TreeRowAt(window, point);
    if (kind == Kind::Tabs) {
        TCHITTESTINFO hit{{GET_X_LPARAM(point), GET_Y_LPARAM(point)}, 0};
        return TabCtrl_HitTest(window, &hit);
    }
    if (kind == Kind::Header) {
        HDHITTESTINFO hit{};
        hit.pt = POINT{GET_X_LPARAM(point), GET_Y_LPARAM(point)};
        SendMessageW(window, HDM_HITTEST, 0, reinterpret_cast<LPARAM>(&hit));
        return hit.iItem;
    }
    if (kind == Kind::ToolBar) {
        POINT at{GET_X_LPARAM(point), GET_Y_LPARAM(point)};
        return SendMessageW(window, TB_HITTEST, 0, reinterpret_cast<LPARAM>(&at));
    }
    return 0;
}

/// Messages after which the classic control code may have drawn over us without WM_PAINT.
bool DrawsDirectly(Kind kind, UINT message)
{
    const auto any = [message](std::initializer_list<UINT> list) { return std::find(list.begin(), list.end(), message) != list.end(); };
    // Control messages start at WM_USER and mean something else in every class, hence the split.
    switch (kind) {
        case Kind::Tree:
            return false;
        case Kind::ListBox:
            if (any({WM_MOUSEMOVE, WM_KEYDOWN, WM_MOUSEWHEEL, WM_VSCROLL, LB_SETCURSEL, LB_SETSEL, LB_SETTOPINDEX, LB_SETCARETINDEX, LB_ADDSTRING}))
                return true;
            break;
        case Kind::Button:
        case Kind::Group:
            if (any({BM_SETSTATE, BM_SETCHECK, BM_SETSTYLE}))
                return true;
            break;
        case Kind::Tabs:
            if (any({TCM_SETCURSEL, TCM_SETITEMW}))
                return true;
            break;
        case Kind::StatusBar:
            if (any({SB_SETTEXTW, SB_SETTEXTA, SB_SETPARTS}))
                return true;
            break;
        case Kind::Progress:
            if (any({PBM_SETPOS, PBM_SETRANGE, PBM_SETRANGE32, PBM_STEPIT, PBM_DELTAPOS}))
                return true;
            break;
        case Kind::Combo:
            if (any({CB_SETCURSEL, CB_SHOWDROPDOWN, WM_COMMAND}))
                return true;
            break;
        default:
            break;
    }
    return any({WM_SETTEXT, WM_ENABLE, WM_SETFOCUS, WM_KILLFOCUS, WM_UPDATEUISTATE, WM_LBUTTONDOWN, WM_LBUTTONUP, WM_LBUTTONDBLCLK, WM_CAPTURECHANGED});
}

/// A plain MessageBox: not a wxWidgets dialog, nothing inside but texts and buttons.
bool IsMessageBox(HWND window)
{
    if (wxFindWinFromHandle(window))
        return false;
    for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        wchar_t name[16];
        GetClassNameW(child, name, 16);
        if (lstrcmpiW(name, L"Static") != 0 && lstrcmpiW(name, L"Button") != 0)
            return false;
    }
    return true;
}

LRESULT CALLBACK Subclass(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
{
    const Kind kind = static_cast<Kind>(data);
    if (kind == Kind::Tree && message >= WM_MOUSEFIRST && message <= WM_XBUTTONDBLCLK && message != WM_MOUSEWHEEL)
        lParam = MAKELPARAM(GET_X_LPARAM(lParam) - TreeInset(window), GET_Y_LPARAM(lParam));   // see TreeInset
    switch (message) {
        case WM_NCDESTROY:
            g_windows.erase(window);
            ForgetScrollBars(window);
            if (g_hot == window)
                g_hot = nullptr;
            RemoveWindowSubclass(window, Subclass, id);
            break;

        case WM_ERASEBKGND:
            if (PainterFor(kind, window))
                return 1;   // everything happens in WM_PAINT, without flicker
            if (kind == Kind::Dialog || kind == Kind::Frame) {
                wxWindow* owner = wxFindWinFromHandle(window);
                if (kind == Kind::Dialog && (!owner || !owner->UseBgCol())) {
                    const RECT area = ClientOf(window);
                    FillRect(reinterpret_cast<HDC>(wParam), &area, BrushFor(T().panel));
                    return 1;
                }
            }
            break;

        case WM_PAINT:
        case WM_PRINTCLIENT:
            if (kind == Kind::Plain && message == WM_PAINT)
                AdoptPage(window);
            if (const Painter paint = PainterFor(kind, window)) {
                if (message == WM_PRINTCLIENT || wParam) {
                    paint(window, reinterpret_cast<HDC>(wParam));
                } else {
                    PAINTSTRUCT info;
                    const HDC dc = BeginPaint(window, &info);
                    paint(window, dc);
                    EndPaint(window, &info);
                    SyncScrollBars(window);
                }
                return 0;
            }
            if (kind == Kind::Dialog && IsMessageBox(window)) {
                // The system paints a white band behind the message; keep one calm surface instead.
                PAINTSTRUCT info;
                const HDC dc = BeginPaint(window, &info);
                FillRect(dc, &info.rcPaint, BrushFor(T().panel));
                EndPaint(window, &info);
                return 0;
            }
            if (kind == Kind::Rule) {
                PAINTSTRUCT info;
                const HDC dc = BeginPaint(window, &info);
                RECT area = ClientOf(window);
                FillRect(dc, &area, BrushFor(PaperOf(window)));
                (area.right > area.bottom ? area.bottom : area.right) = 1;
                FillRect(dc, &area, BrushFor(T().line));
                EndPaint(window, &info);
                return 0;
            }
            break;

        case WM_NCPAINT: {
            const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
            PaintFieldBorder(window);
            if (!(GetWindowLongPtrW(window, GWL_STYLE) & WS_CHILD) && GetMenu(window))
                CoverMenuLine(window);
            return result;
        }

        case WM_MOUSEMOVE:
            if (PainterFor(kind, window)) {
                if (g_hot != window) {
                    TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, window, 0};
                    TrackMouseEvent(&track);
                }
                SetHot(window, HotRowAt(kind, window, lParam));
            }
            break;

        case WM_MOUSELEAVE:
            if (g_hot == window)
                SetHot(nullptr, -1);
            break;

        case WM_CTLCOLORMSGBOX: case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLORBTN: case WM_CTLCOLORDLG: case WM_CTLCOLORSTATIC: {
            const LRESULT brush = DefSubclassProc(window, message, wParam, lParam);
            return ThemeControlColours(message, reinterpret_cast<HDC>(wParam), reinterpret_cast<HWND>(lParam), brush);
        }

        case WM_NOTIFY: {
            auto* header = reinterpret_cast<NMHDR*>(lParam);
            if (header->code != static_cast<UINT>(NM_CUSTOMDRAW))
                break;
            const auto sender = g_windows.find(header->hwndFrom);
            if (sender == g_windows.end())
                break;
            if (sender->second == Kind::Track)
                return CustomDrawTrack(reinterpret_cast<NMCUSTOMDRAW*>(lParam));
            if (sender->second == Kind::List) {
                const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
                return CustomDrawList(window, reinterpret_cast<NMLVCUSTOMDRAW*>(lParam), result);
            }
            break;
        }

        case WM_SYSCOMMAND:
            // Alt+letter arrives at the focused control; the top bar listens on the frame.
            if ((wParam & 0xfff0) == SC_KEYMENU && (GetWindowLongPtrW(window, GWL_STYLE) & WS_CHILD))
                return SendMessageW(GetAncestor(window, GA_ROOT), message, wParam, lParam);
            break;

        case WM_INITMENUPOPUP: {
            const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
            if (!HIWORD(lParam))
                AfterMenuPopup(window, reinterpret_cast<HMENU>(wParam));
            return result;
        }

        case WM_NCACTIVATE: {
            const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
            if (GetMenu(window))
                CoverMenuLine(window);
            return result;
        }

        case 0x0091: case 0x0092:   // the native menu bar, see menus.cpp
        case WM_UNINITMENUPOPUP: case WM_DRAWITEM: case WM_MEASUREITEM: case WM_MENUCHAR: {
            LRESULT result = 0;
            if (HandleMenuMessage(window, message, wParam, lParam, result))
                return result;
            break;
        }
    }

    const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
    if (message == WM_SIZE || message == WM_WINDOWPOSCHANGED || message == WM_SHOWWINDOW || message == WM_PAINT ||
        message == WM_VSCROLL || message == WM_HSCROLL || message == WM_MOUSEWHEEL || message == WM_KEYDOWN)
        SyncScrollBars(window);
    if (DrawsDirectly(kind, message) && PainterFor(kind, window))
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_NOCHILDREN);
    if ((message == WM_SETFOCUS || message == WM_KILLFOCUS) && kind == Kind::Edit)
        PaintFieldBorder(window);
    if (message == WM_SETFOCUS || message == WM_KILLFOCUS)
        if (kind == Kind::Tree || kind == Kind::List)
            InvalidateRect(window, nullptr, FALSE);
    return result;
}

// ---------------------------------------------------------------- one-time and per-theme setup

/// Colours that live inside the control and have to be pushed again for every theme.
void PushColours(HWND window, Kind kind)
{
    const Theme& t = T();
    const wxColour field = FieldColour(window);
    wxWindow* control = wxFindWinFromHandle(window);
    const wchar_t* mode = t.dark ? L"DarkMode_Explorer" : L"Explorer";
    switch (kind) {
        case Kind::Tree:
            SetWindowTheme(window, mode, nullptr);
            if (control) {
                control->SetBackgroundColour(field);
                control->SetForegroundColour(t.text);
            }
            TreeView_SetBkColor(window, Rgb(field));
            TreeView_SetTextColor(window, Rgb(t.text));
            if (control && control->GetFont() != UiFont(window))
                control->SetFont(UiFont(window));
            TreeView_SetItemHeight(window, Dip(window, (CurrentLook().compact ? 20 : 25) * std::max(100, CurrentLook().textSize) / 100));
            break;
        case Kind::List:
            SetWindowTheme(window, mode, nullptr);
            if (control) {
                control->SetBackgroundColour(field);
                control->SetForegroundColour(t.text);
            }
            ListView_SetBkColor(window, Rgb(field));
            ListView_SetTextBkColor(window, Rgb(field));
            ListView_SetTextColor(window, Rgb(t.text));
            break;
        case Kind::Edit:
        case Kind::ListBox:
            SetWindowTheme(window, mode, nullptr);
            break;
        case Kind::Tip:
            SetWindowTheme(window, L"", L"");
            SendMessageW(window, TTM_SETTIPBKCOLOR, Rgb(t.raised), 0);
            SendMessageW(window, TTM_SETTIPTEXTCOLOR, Rgb(t.text), 0);
            break;
        case Kind::Dialog:
        case Kind::Frame:
            StyleFrame(window);
            break;
        case Kind::Plain:
            if (GetWindowLongPtrW(window, GWL_STYLE) & (WS_VSCROLL | WS_HSCROLL))
                SetWindowTheme(window, mode, nullptr);
            break;
        default:
            break;
    }

    // wxWidgets registers its window classes with the grey Windows brush.
    wchar_t name[64];
    GetClassNameW(window, name, 64);
    if (wxString(name).StartsWith("wx"))
        SetClassLongPtrW(window, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(BrushFor(t.panel)));
}

bool Skip(HWND window)
{
    wchar_t raw[64] = L"";
    GetClassNameW(window, raw, 64);
    const wxString name(raw);
    return name.StartsWith("DirectUI") || name == "ReforgedQueue" || name == "ReforgedScroll" || name == "#32768" || name == "IME" || name.StartsWith("MSCTFIME");
}

/// The shell's own file and font pickers follow the dark mode flag; restyling them would clash.
bool IsShellDialog(HWND window)
{
    if (wxFindWinFromHandle(window))
        return false;
    return FindWindowExW(window, nullptr, L"DUIViewWndClassName", nullptr) || FindWindowExW(window, nullptr, L"DirectUIHWND", nullptr);
}

void Attach(HWND window)
{
    if (Skip(window) || g_windows.count(window) || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId())
        return;
    const Kind kind = KindOf(window);
    if (kind == Kind::Dialog && IsShellDialog(window))
        return;
    g_windows[window] = kind;
    SetWindowSubclass(window, Subclass, SubclassId, static_cast<DWORD_PTR>(kind));

    if (kind == Kind::Tree) {
        const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
        SetWindowLongPtrW(window, GWL_STYLE, (style & ~TVS_HASLINES) | TVS_FULLROWSELECT);
    } else if (kind == Kind::List) {
        ListView_SetExtendedListViewStyleEx(window, LVS_EX_DOUBLEBUFFER, LVS_EX_DOUBLEBUFFER);
    }
    PushColours(window, kind);
    AttachScrollBars(window);
    SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

BOOL CALLBACK AttachChild(HWND window, LPARAM)
{
    Attach(window);
    return TRUE;
}

} // namespace

wxColour PaperOf(HWND control)
{
    const HWND parent = GetParent(control);
    if (!parent || !(GetWindowLongPtrW(control, GWL_STYLE) & WS_CHILD))
        return T().panel;
    HDC dc = CreateCompatibleDC(nullptr);
    const auto brush = reinterpret_cast<HGDIOBJ>(SendMessageW(parent, WM_CTLCOLORBTN, reinterpret_cast<WPARAM>(dc), reinterpret_cast<LPARAM>(control)));
    LOGBRUSH description{};
    const bool ok = brush && GetObjectW(brush, sizeof description, &description) && description.lbStyle == BS_SOLID;
    DeleteDC(dc);
    return ok ? wxColour(GetRValue(description.lbColor), GetGValue(description.lbColor), GetBValue(description.lbColor)) : T().panel;
}

bool InMainFrame(HWND window)
{
    const wxFrame* frame = Manager::Get()->GetAppFrame();
    if (!frame)
        return false;
    HWND root = window;
    while (GetWindowLongPtrW(root, GWL_STYLE) & WS_CHILD)
        root = GetParent(root);
    return root == reinterpret_cast<HWND>(frame->GetHandle());
}

void StyleFrame(HWND window)
{
    using SetAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static const auto setAttribute = [] {
        HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
        return reinterpret_cast<SetAttributeFn>(reinterpret_cast<void*>(dwm ? GetProcAddress(dwm, "DwmSetWindowAttribute") : nullptr));
    }();
    if (!setAttribute)
        return;
    const Theme& t = T();
    // 20: dark caption, 33: corners, 34: border, 35: caption, 36: caption text (the last four on Windows 11).
    const BOOL dark = t.dark;
    const DWORD corners = CurrentLook().corners == Look::Sharp ? 1 : 2;
    const COLORREF border = Rgb(t.line), caption = Rgb(t.chrome), text = Rgb(t.ChromeText());
    setAttribute(window, 20, &dark, sizeof dark);
    setAttribute(window, 33, &corners, sizeof corners);
    setAttribute(window, 34, &border, sizeof border);
    setAttribute(window, 35, &caption, sizeof caption);
    setAttribute(window, 36, &text, sizeof text);
}

void AttachTree(HWND root)
{
    Attach(root);
    EnumChildWindows(root, AttachChild, 0);
}

void RestyleAll()
{
    ClearIconCache();
    InstallHooks();
    // wxWidgets controls recompute their colours on this event.
    for (wxWindow* top : wxTopLevelWindows)
        SendMessageW(reinterpret_cast<HWND>(top->GetHandle()), WM_SYSCOLORCHANGE, 0, 0);
    const std::unordered_map<HWND, Kind> windows = g_windows;
    for (const auto& entry : windows)
        if (IsWindow(entry.first))
            PushColours(entry.first, entry.second);
    for (const auto& entry : windows)
        if (IsWindow(entry.first))
            SyncScrollBars(entry.first);
    for (wxWindow* top : wxTopLevelWindows)
        RedrawWindow(reinterpret_cast<HWND>(top->GetHandle()), nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

/// Leaves every window the way wxWidgets made it. Call after RemoveHooks(), so that the
/// system colours are the real ones again.
void DetachAll()
{
    DetachScrollBars();
    const std::unordered_map<HWND, Kind> windows = g_windows;
    for (const auto& entry : windows) {
        const HWND window = entry.first;
        if (!IsWindow(window))
            continue;
        RemoveWindowSubclass(window, Subclass, SubclassId);
        RemovePropW(window, L"ReforgedAdopted");
        wxWindow* control = wxFindWinFromHandle(window);
        const Kind kind = entry.second;
        if (kind == Kind::Tree || kind == Kind::List || kind == Kind::Edit || kind == Kind::ListBox || kind == Kind::Tip || kind == Kind::Plain)
            SetWindowTheme(window, nullptr, nullptr);
        if (control && (kind == Kind::Tree || kind == Kind::List)) {
            control->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW));
            control->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT));
        }
        if (kind == Kind::Tree) {
            if (control)
                control->SetFont(wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT));
            TreeView_SetItemHeight(window, -1);
            SetWindowLongPtrW(window, GWL_STYLE, (GetWindowLongPtrW(window, GWL_STYLE) | TVS_HASLINES) & ~TVS_FULLROWSELECT);
        }
        wchar_t name[64];
        GetClassNameW(window, name, 64);
        if (wxString(name).StartsWith("wx"))
            SetClassLongPtrW(window, GCLP_HBRBACKGROUND, COLOR_BTNFACE + 1);
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
    g_windows.clear();
    g_hot = nullptr;
    DetachMenuWindows();
}

} // namespace reforged
