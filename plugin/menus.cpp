// Popup menus. While a menu is open its items are owner-drawn; the moment it closes they are
// put back exactly as they were, so nobody else ever sees the difference.
#include "sdk.h"
#include "glass.h"
#include "motion.h"
#include "native.h"
#include "paint.h"
#include "theme.h"
#include <wx/menu.h>
#include <map>
#include <memory>

namespace reforged {

namespace {

struct Item {
    HMENU menu = nullptr;
    UINT position = 0, id = 0, type = 0;
    ULONG_PTR data = 0;
    HBITMAP bitmap = nullptr;
    HMENU submenu = nullptr;
    wxString label, shortcut;
    std::wstring raw;
};
std::map<HMENU, std::vector<std::unique_ptr<Item>>> g_open;
struct Pane {
    std::unique_ptr<Glass> glass;
    int border = -1;   ///< Width of the frame around the items; unknown until Windows has laid out the menu.
};
std::map<HMENU, Pane> g_glass;   ///< One for each menu on the screen.
constexpr UINT MenuId = 0xC4B2;

wxColour MenuPaper() { return Mix(Current().panel, Current().raised, 0.45); }
int RowHeight(HWND window) { return Dip(window, CurrentLook().compact ? 22 : 27); }

void Restore(HMENU menu)
{
    const auto it = g_open.find(menu);
    if (it == g_open.end())
        return;
    for (const auto& item : it->second) {
        if (static_cast<int>(item->position) >= GetMenuItemCount(menu))
            continue;
        MENUITEMINFOW info{sizeof info};
        info.fMask = MIIM_DATA;
        GetMenuItemInfoW(menu, item->position, TRUE, &info);
        if (info.dwItemData != reinterpret_cast<ULONG_PTR>(item.get()))
            continue;   // the menu was edited while open
        info.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_BITMAP;
        info.fType = item->type;
        info.dwItemData = item->data;
        info.hbmpItem = item->bitmap;
        SetMenuItemInfoW(menu, item->position, TRUE, &info);
        if (!item->raw.empty() && !(item->type & MFT_OWNERDRAW)) {
            info.fMask = MIIM_STRING;
            info.dwTypeData = const_cast<wchar_t*>(item->raw.c_str());
            SetMenuItemInfoW(menu, item->position, TRUE, &info);
        }
    }
    g_open.erase(it);
    if (g_glass.count(menu)) {   // its brush goes with it
        MENUINFO style{sizeof style};
        style.fMask = MIM_BACKGROUND;
        style.hbrBack = BrushFor(MenuPaper());
        SetMenuInfo(menu, &style);
        g_glass.erase(menu);
    }
}

wxMenuItem* FindItem(int id)
{
    wxFrame* frame = Manager::Get()->GetAppFrame();
    wxMenuBar* bar = frame ? frame->GetMenuBar() : nullptr;
    return bar ? bar->FindItem(id) : nullptr;
}

void Draw(const DRAWITEMSTRUCT& draw, const Item& item, HWND window)
{
    const Theme& t = Current();
    const RECT row = draw.rcItem;
    const wxColour paper = MenuPaper();
    {
        Canvas canvas(draw.hDC, row, paper);
        const auto glass = g_glass.find(reinterpret_cast<HMENU>(draw.hwndItem));
        const bool clear = glass != g_glass.end();
        if (clear)
            canvas.Backdrop(glass->second.glass->Dc(), -std::max(0, glass->second.border), -std::max(0, glass->second.border));
        if (item.type & MFT_SEPARATOR) {
            const double y = (row.top + row.bottom) / 2 + 0.5;
            canvas.Line(row.left + Dip(window, 10), y, row.right - Dip(window, 10), y, clear ? Mix(paper, t.text, 0.22) : t.line);
        } else {
            const bool enabled = !(draw.itemState & (ODS_GRAYED | ODS_DISABLED));
            const bool hot = draw.itemState & ODS_SELECTED;
            wxColour face = paper;
            if (hot && enabled) {
                face = t.selection;
                canvas.Box(Inset(row, Dip(window, 4), 1), CurrentLook().Radius(), face, wxColour(), clear ? 205 : 255);
            }
            const wxColour ink = enabled ? t.text : Mix(t.muted, paper, 0.4);
            const int icon = Dip(window, 16);
            const RECT gutter{row.left + Dip(window, 8), row.top, row.left + Dip(window, 34), row.bottom};
            if (draw.itemState & ODS_CHECKED) {
                if (item.type & MFT_RADIOCHECK)
                    canvas.Dot((gutter.left + gutter.right) / 2.0, (gutter.top + gutter.bottom) / 2.0, Dip(window, 3), t.accent);
                else
                    canvas.Icon("check", gutter, icon, Readable(t.accent, face, 3), t.accent);
            } else {
                const std::string name = IconForCommand(static_cast<int>(static_cast<short>(item.id)));
                if (!name.empty()) {
                    canvas.Bitmap(Icon(name, icon, ink, enabled ? t.accent : ink), (gutter.left + gutter.right - icon) / 2,
                                  (gutter.top + gutter.bottom - icon) / 2, enabled ? 255 : 120);
                } else if (!item.submenu) {
                    if (const wxMenuItem* known = FindItem(static_cast<short>(item.id))) {
                        const wxBitmap bitmap = known->GetBitmap();
                        if (bitmap.IsOk())
                            canvas.Bitmap(bitmap, (gutter.left + gutter.right - bitmap.GetWidth()) / 2,
                                          (gutter.top + gutter.bottom - bitmap.GetHeight()) / 2, enabled ? 255 : 100);
                    }
                }
            }
            const HFONT font = FontOf(UiFont(window));
            RECT label{row.left + Dip(window, 40), row.top, row.right - Dip(window, 24), row.bottom};
            const UINT prefix = draw.itemState & ODS_NOACCEL ? DT_HIDEPREFIX : 0;
            canvas.Text(item.label, label, font, ink, DT_SINGLELINE | DT_VCENTER | prefix);
            canvas.Text(item.shortcut, label, font, enabled ? Mix(t.muted, face, 0.1) : ink, DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_NOPREFIX);
            if (item.submenu)
                canvas.Icon("chevron-right", RECT{row.right - Dip(window, 26), row.top, row.right - Dip(window, 6), row.bottom}, icon, t.muted, t.accent);
        }
    }
    // Windows draws its own submenu arrow afterwards unless the area is clipped.
    ExcludeClipRect(draw.hDC, row.left, row.top, row.right, row.bottom);
}

LRESULT CALLBACK MenuWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    if (message == WM_NCDESTROY)
        RemoveWindowSubclass(window, MenuWindowProc, id);
    const auto menuOf = [window] { return reinterpret_cast<HMENU>(SendMessageW(window, MN_GETHMENU, 0, 0)); };
    const auto* place = message == WM_WINDOWPOSCHANGING || message == WM_WINDOWPOSCHANGED ? reinterpret_cast<const WINDOWPOS*>(lParam) : nullptr;
    const bool shows = place && (place->flags & SWP_SHOWWINDOW);

    if (message == WM_WINDOWPOSCHANGING && shows) {
        // The last moment at which the screen still shows what the menu is about to cover.
        const HMENU menu = menuOf();
        RECT area;
        GetWindowRect(window, &area);
        if (!(place->flags & SWP_NOSIZE)) {
            area.right = area.left + place->cx;
            area.bottom = area.top + place->cy;
        }
        if (!(place->flags & SWP_NOMOVE))
            OffsetRect(&area, place->x - area.left, place->y - area.top);
        g_glass.erase(menu);
        if (g_open.count(menu) && CurrentLook().glass && !IsRectEmpty(&area)) {
            g_glass[menu].glass.reset(Glass::BehindWindow(area, MenuPaper(), CurrentLook().Radius() ? CurrentLook().Radius() + Dip(window, 3) : 0, window));
        }
    } else if (message == WM_WINDOWPOSCHANGING && (place->flags & SWP_HIDEWINDOW)) {
        Vanish(window, Motion::Menus);
    }

    if (message == WM_NCPAINT || message == WM_ERASEBKGND || message == WM_PRINT || message == WM_PAINT) {
        const auto pane = g_glass.find(menuOf());
        if (pane != g_glass.end() && pane->second.border < 0) {
            RECT area;
            POINT origin{0, 0};
            GetWindowRect(window, &area);
            ClientToScreen(window, &origin);
            const int border = pane->second.border = std::max(0L, std::min(12L, origin.x - area.left));
            MENUINFO style{sizeof style};
            style.fMask = MIM_BACKGROUND;
            style.hbrBack = pane->second.glass->Brush(border, border);
            SetMenuInfo(pane->first, &style);
        }
    }
    const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
    if (message == WM_PAINT || (message == WM_PRINT && (lParam & PRF_CLIENT))) {
        // Without a frame of its own (Wine), the menu has just drawn one over its contents.
        const auto pane = g_glass.find(menuOf());
        if (pane != g_glass.end() && pane->second.border == 0) {
            const Glass& glass = *pane->second.glass;
            const HDC dc = message == WM_PRINT ? reinterpret_cast<HDC>(wParam) : GetDC(window);
            const int saved = SaveDC(dc);
            ExcludeClipRect(dc, 3, 3, glass.Width() - 3, glass.Height() - 3);
            BitBlt(dc, 0, 0, glass.Width(), glass.Height(), glass.Dc(), 0, 0, SRCCOPY);
            RestoreDC(dc, saved);
            if (message == WM_PAINT)
                ReleaseDC(window, dc);
        }
    }
    if (message == WM_NCPAINT || (message == WM_PRINT && (lParam & PRF_NONCLIENT))) {
        RECT r;
        POINT origin{0, 0};
        GetWindowRect(window, &r);
        ClientToScreen(window, &origin);
        const int border = origin.x - r.left;
        OffsetRect(&r, -r.left, -r.top);
        if (border > 0 && border < 12) {
            HDC dc = message == WM_PRINT ? reinterpret_cast<HDC>(wParam) : GetWindowDC(window);
            const int saved = SaveDC(dc);
            ExcludeClipRect(dc, border, border, r.right - border, r.bottom - border);
            const auto glass = g_glass.find(menuOf());
            if (glass != g_glass.end()) {
                BitBlt(dc, 0, 0, r.right, r.bottom, glass->second.glass->Dc(), 0, 0, SRCCOPY);
            } else {
                FillRect(dc, &r, BrushFor(MenuPaper()));
                FrameRect(dc, &r, BrushFor(Mix(Current().line, Current().muted, 0.25)));
            }
            RestoreDC(dc, saved);
            if (message == WM_NCPAINT)
                ReleaseDC(window, dc);
        }
    }
    if (message == WM_WINDOWPOSCHANGED && shows) {
        const auto glass = g_glass.find(menuOf());
        if (glass != g_glass.end())
            Unfold(window, *glass->second.glass);
    }
    return result;
}

} // namespace

void AttachMenuWindow(HWND window)
{
    wchar_t name[16] = L"";
    GetClassNameW(window, name, 16);
    if (lstrcmpW(name, L"#32768") == 0)
        SetWindowSubclass(window, MenuWindowProc, MenuId, 0);
}

void DetachMenuWindows()
{
    while (!g_open.empty())
        Restore(g_open.begin()->first);
    // Windows keeps one popup window per thread around for reuse.
    EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM) -> BOOL {
        RemoveWindowSubclass(window, MenuWindowProc, MenuId);
        return TRUE;
    }, 0);
}

void AfterMenuPopup(HWND window, HMENU menu)
{
    Restore(menu);
    MENUINFO style{sizeof style};
    style.fMask = MIM_BACKGROUND;
    style.hbrBack = BrushFor(MenuPaper());
    SetMenuInfo(menu, &style);

    auto& items = g_open[menu];
    const int count = GetMenuItemCount(menu);
    for (int i = 0; i < count; ++i) {
        std::unique_ptr<Item> item(new Item);
        wchar_t text[512] = L"";
        MENUITEMINFOW info{sizeof info};
        info.fMask = MIIM_FTYPE | MIIM_ID | MIIM_DATA | MIIM_BITMAP | MIIM_SUBMENU | MIIM_STRING;
        info.dwTypeData = text;
        info.cch = 512;
        GetMenuItemInfoW(menu, i, TRUE, &info);
        item->menu = menu;
        item->position = i;
        item->id = info.wID;
        item->type = info.fType;
        item->data = info.dwItemData;
        item->bitmap = info.hbmpItem;
        item->submenu = info.hSubMenu;
        item->raw = text;
        wxString label(text);
        if (label.empty() && (info.fType & MFT_OWNERDRAW) && info.dwItemData)
            label = reinterpret_cast<wxMenuItem*>(info.dwItemData)->GetItemLabel();
        item->label = label.BeforeFirst('\t', &item->shortcut);

        info.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_BITMAP;
        info.fType |= MFT_OWNERDRAW;
        info.dwItemData = reinterpret_cast<ULONG_PTR>(item.get());
        info.hbmpItem = nullptr;
        SetMenuItemInfoW(menu, i, TRUE, &info);
        items.push_back(std::move(item));
    }
    (void)window;
}

// ---------------------------------------------------------------- the native menu bar
// Only seen with the modern layout switched off. Windows sends these two undocumented messages
// (stable since Vista) to let a window draw its own menu bar.

namespace {

constexpr UINT WM_UAHDRAWMENU = 0x0091, WM_UAHDRAWMENUITEM = 0x0092;
struct UahMenu { HMENU menu; HDC dc; DWORD flags; };
struct UahMetrics { DWORD sizes[8]; };
struct UahPopupMetrics { DWORD widths[4]; DWORD update; };
struct UahItem { int position; UahMetrics metrics; UahPopupMetrics popup; };
struct UahDrawItem { DRAWITEMSTRUCT draw; UahMenu menu; UahItem item; };

void DrawBarItem(const UahDrawItem& bar, HWND window)
{
    wchar_t text[128] = L"";
    MENUITEMINFOW info{sizeof info};
    info.fMask = MIIM_STRING;
    info.dwTypeData = text;
    info.cch = 128;
    GetMenuItemInfoW(bar.menu.menu, bar.item.position, TRUE, &info);
    const Theme& t = Current();
    const UINT state = bar.draw.itemState;
    const bool hot = state & (ODS_HOTLIGHT | ODS_SELECTED);
    Canvas canvas(bar.menu.dc, bar.draw.rcItem, t.chrome);
    if (hot)
        canvas.Box(Inset(bar.draw.rcItem, 1, 1), CurrentLook().Radius(), Mix(t.chrome, t.ChromeText(), 0.14));
    canvas.Text(text, bar.draw.rcItem, FontOf(UiFont(window)), state & (ODS_GRAYED | ODS_INACTIVE) ? t.ChromeMuted() : t.ChromeText(),
                DT_CENTER | DT_VCENTER | DT_SINGLELINE | (state & ODS_NOACCEL ? DT_HIDEPREFIX : 0));
}

} // namespace

void CoverMenuLine(HWND window)
{
    RECT client, bounds;
    GetClientRect(window, &client);
    MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&client), 2);
    GetWindowRect(window, &bounds);
    OffsetRect(&client, -bounds.left, -bounds.top);
    client.bottom = client.top--;
    HDC dc = GetWindowDC(window);
    FillRect(dc, &client, BrushFor(Current().chrome));
    ReleaseDC(window, dc);
}

bool HandleMenuMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result)
{
    if (message == WM_UAHDRAWMENU) {
        MENUBARINFO info{};
        info.cbSize = sizeof info;
        RECT bounds;
        if (!GetMenuBarInfo(window, OBJID_MENU, 0, &info) || !GetWindowRect(window, &bounds))
            return false;
        OffsetRect(&info.rcBar, -bounds.left, -bounds.top);
        FillRect(reinterpret_cast<const UahMenu*>(lParam)->dc, &info.rcBar, BrushFor(Current().chrome));
        return true;
    }
    if (message == WM_UAHDRAWMENUITEM) {
        DrawBarItem(*reinterpret_cast<const UahDrawItem*>(lParam), window);
        return true;
    }
    if (message == WM_UNINITMENUPOPUP) {
        Restore(reinterpret_cast<HMENU>(wParam));
        return false;
    }
    if (g_open.empty())
        return false;

    const auto ours = [](ULONG_PTR data) -> const Item* {
        for (const auto& menu : g_open)
            for (const auto& item : menu.second)
                if (reinterpret_cast<ULONG_PTR>(item.get()) == data)
                    return item.get();
        return nullptr;
    };

    if (message == WM_MEASUREITEM) {
        auto* measure = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
        const Item* item = measure->CtlType == ODT_MENU ? ours(measure->itemData) : nullptr;
        if (!item)
            return false;
        if (item->type & MFT_SEPARATOR) {
            measure->itemHeight = Dip(window, 9);
        } else {
            HDC dc = GetDC(window);
            const HFONT font = FontOf(UiFont(window));
            const int shortcut = item->shortcut.empty() ? 0 : Canvas::Measure(dc, item->shortcut, font).cx + Dip(window, 28);
            measure->itemWidth = Canvas::Measure(dc, item->label, font).cx + shortcut + Dip(window, 56);
            measure->itemHeight = RowHeight(window);
            ReleaseDC(window, dc);
        }
        result = TRUE;
        return true;
    }
    if (message == WM_DRAWITEM) {
        const auto* draw = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
        const Item* item = draw->CtlType == ODT_MENU ? ours(draw->itemData) : nullptr;
        if (!item)
            return false;
        Draw(*draw, *item, window);
        result = TRUE;
        return true;
    }
    if (message == WM_MENUCHAR) {
        const auto menu = g_open.find(reinterpret_cast<HMENU>(lParam));
        if (menu == g_open.end())
            return false;
        const wxString key = wxString(static_cast<wchar_t>(LOWORD(wParam))).Lower();
        std::vector<UINT> matches;
        for (const auto& item : menu->second) {
            wxString label = item->label.Lower();
            label.Replace("&&", "");
            const int at = label.Find('&');
            if (at != wxNOT_FOUND && label.Mid(at + 1, 1) == key)
                matches.push_back(item->position);
        }
        if (matches.empty())
            return false;
        result = MAKELRESULT(matches.front(), matches.size() == 1 ? MNC_EXECUTE : MNC_SELECT);
        return true;
    }
    return false;
}

} // namespace reforged
