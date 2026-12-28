// Slim scroll bars laid over the system ones. The control still scrolls itself; these only
// show where it is and pass on what the mouse does. In editors they double as an overview:
// errors, breakpoints, bookmarks and unsaved lines appear as small marks.
#include "sdk.h"
#include "native.h"
#include "paint.h"
#include "theme.h"
#include <cbstyledtextctrl.h>
#include <wx/msw/private.h>
#include <algorithm>
#include <map>

namespace reforged {

namespace {

const wchar_t* const BarClass = L"ReforgedScroll";

struct Bar {
    HWND target = nullptr;
    bool vertical = true, hot = false, dragging = false;
    int grab = 0;
    SCROLLINFO shown{};
    RECT place{};
};
std::map<HWND, Bar> g_bars;                          ///< by bar window
std::map<HWND, std::pair<HWND, HWND>> g_targets;     ///< target -> vertical, horizontal

wxString ClassOf(HWND window)
{
    wchar_t name[64] = L"";
    GetClassNameW(window, name, 64);
    return wxString(name).Lower();
}

SCROLLINFO InfoOf(const Bar& bar)
{
    SCROLLINFO info{sizeof info, SIF_ALL};
    GetScrollInfo(bar.target, bar.vertical ? SB_VERT : SB_HORZ, &info);
    return info;
}

/// Thumb start and length along the track.
std::pair<int, int> ThumbOf(const SCROLLINFO& info, int track, int minimum)
{
    const int range = std::max(1, info.nMax - info.nMin + 1);
    const int page = std::max<int>(1, info.nPage);
    if (page >= range)
        return {0, 0};
    const int length = std::max(minimum, MulDiv(track, page, range));
    const int travel = range - page;
    const int start = MulDiv(track - length, std::min(info.nPos - info.nMin, travel), travel);
    return {start, length};
}

void DrawOverview(Canvas& canvas, const Bar& bar, const RECT& area)
{
    auto* editor = dynamic_cast<cbStyledTextCtrl*>(wxFindWinFromHandle(bar.target));
    if (!editor || !bar.vertical)
        return;
    // Marker numbers from cbeditor.cpp in Code::Blocks 25.03.
    constexpr int Breakpoint = 3, Bookmark = 4, Error = 5, Warning = 8, Unsaved = wxSCI_MARKNUM_CHANGEUNSAVED;
    const Theme& t = Current();
    const std::pair<int, wxColour> marks[] = {
        {Unsaved, t.yellow}, {Bookmark, t.blue}, {Warning, t.yellow}, {Breakpoint, t.red}, {Error, t.red}};
    const int lines = std::max(1, editor->GetLineCount());
    const int height = std::max(2, Dip(bar.target, 3));
    for (const auto& mark : marks) {
        int budget = 400;   // enough for any screen, cheap for any file
        for (int line = editor->MarkerNext(0, 1 << mark.first); line >= 0 && budget-- > 0; line = editor->MarkerNext(line + 1, 1 << mark.first)) {
            const int y = MulDiv(area.bottom - height, line, lines);
            const bool narrow = mark.first == Unsaved;
            canvas.Fill(RECT{narrow ? area.right - Dip(bar.target, 3) : area.left + 1, y, area.right, y + height}, mark.second);
        }
    }
}

void PaintBar(HWND window, HDC dc)
{
    Bar& bar = g_bars[window];
    const Theme& t = Current();
    RECT area;
    GetClientRect(window, &area);
    const wxColour paper = dynamic_cast<cbStyledTextCtrl*>(wxFindWinFromHandle(bar.target)) ? t.editor
                         : InMainFrame(bar.target) ? t.panel : t.editor;
    bar.shown = InfoOf(bar);
    Canvas canvas(dc, area, paper);
    const int length = bar.vertical ? area.bottom : area.right, width = bar.vertical ? area.right : area.bottom;
    const auto thumb = ThumbOf(bar.shown, length, Dip(window, 28));
    DrawOverview(canvas, bar, area);
    if (!thumb.second)
        return;
    const bool wide = bar.hot || bar.dragging;
    const int inset = wide ? Dip(window, 3) : Dip(window, 5);
    RECT box = bar.vertical ? RECT{inset, thumb.first + 1, width - inset, thumb.first + thumb.second - 1}
                            : RECT{thumb.first + 1, inset, thumb.first + thumb.second - 1, width - inset};
    const double radius = CurrentLook().corners == Look::Sharp ? 0 : (width - 2 * inset) / 2.0;
    const wxColour ink = bar.dragging ? t.accent : Mix(paper, t.text, wide ? 0.42 : 0.26);
    canvas.Box(box, radius, ink, wxColour(), wide ? 235 : 205);
}

void ScrollTo(Bar& bar, int position)
{
    const SCROLLINFO info = InfoOf(bar);
    const int last = std::max(info.nMin, info.nMax - std::max<int>(1, info.nPage) + 1);
    position = std::max(info.nMin, std::min(position, last));
    if (position == info.nPos)
        return;
    const wxString name = ClassOf(bar.target);
    if (name == "syslistview32") {
        RECT row{0, 0, 0, 1};
        if (bar.vertical && ListView_GetItemCount(bar.target))
            ListView_GetItemRect(bar.target, 0, &row, LVIR_BOUNDS);
        const bool report = (GetWindowLongPtrW(bar.target, GWL_STYLE) & LVS_TYPEMASK) == LVS_REPORT;
        const int unit = bar.vertical && report ? row.bottom - row.top : 1;
        ListView_Scroll(bar.target, bar.vertical ? 0 : position - info.nPos, bar.vertical ? (position - info.nPos) * unit : 0);
    } else if (name == "systreeview32" && bar.vertical) {
        HTREEITEM item = TreeView_GetRoot(bar.target);
        for (int i = info.nMin; item && i < position; ++i) {
            const HTREEITEM next = TreeView_GetNextVisible(bar.target, item);
            if (!next)
                break;
            item = next;
        }
        TreeView_Select(bar.target, item, TVGN_FIRSTVISIBLE);
    } else if (name == "listbox") {
        SendMessageW(bar.target, LB_SETTOPINDEX, position, 0);
    } else if (name == "edit" || name.StartsWith("richedit")) {
        if (bar.vertical && name == "edit")
            SendMessageW(bar.target, EM_LINESCROLL, 0, position - info.nPos);
        else
            SendMessageW(bar.target, bar.vertical ? WM_VSCROLL : WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, position), 0);
    } else if (wxWindow* control = wxFindWinFromHandle(bar.target)) {
        for (const wxEventType type : {wxEVT_SCROLLWIN_THUMBTRACK, wxEVT_SCROLLWIN_THUMBRELEASE}) {
            wxScrollWinEvent event(type, position, bar.vertical ? wxVERTICAL : wxHORIZONTAL);
            event.SetEventObject(control);
            control->HandleWindowEvent(event);
        }
    } else {
        SendMessageW(bar.target, bar.vertical ? WM_VSCROLL : WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, position), 0);
    }
    SyncScrollBars(bar.target);
}

LRESULT CALLBACK BarProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    const auto it = g_bars.find(window);
    if (it == g_bars.end())
        return DefWindowProcW(window, message, wParam, lParam);
    Bar& bar = it->second;
    RECT area;
    GetClientRect(window, &area);
    const int track = bar.vertical ? area.bottom : area.right;
    const int at = bar.vertical ? GET_Y_LPARAM(lParam) : GET_X_LPARAM(lParam);

    switch (message) {
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_PAINT: {
            PAINTSTRUCT info;
            const HDC dc = BeginPaint(window, &info);
            PaintBar(window, dc);
            EndPaint(window, &info);
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK: {
            const SCROLLINFO info = InfoOf(bar);
            auto thumb = ThumbOf(info, track, Dip(window, 28));
            if (at < thumb.first || at > thumb.first + thumb.second) {
                // Clicking the track jumps there, which suits the overview marks.
                const int travel = info.nMax - info.nMin + 1 - static_cast<int>(info.nPage);
                ScrollTo(bar, info.nMin + MulDiv(std::max(0, at - thumb.second / 2), travel, std::max(1, track - thumb.second)));
                thumb = ThumbOf(InfoOf(bar), track, Dip(window, 28));
            }
            bar.grab = at - thumb.first;
            bar.dragging = true;
            SetCapture(window);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (!bar.hot) {
                TRACKMOUSEEVENT leave{sizeof leave, TME_LEAVE, window, 0};
                TrackMouseEvent(&leave);
                bar.hot = true;
                InvalidateRect(window, nullptr, FALSE);
            }
            if (bar.dragging) {
                const SCROLLINFO info = InfoOf(bar);
                const auto thumb = ThumbOf(info, track, Dip(window, 28));
                const int travel = info.nMax - info.nMin + 1 - static_cast<int>(info.nPage);
                ScrollTo(bar, info.nMin + MulDiv(std::max(0, at - bar.grab), travel, std::max(1, track - thumb.second)));
            }
            return 0;
        case WM_MOUSELEAVE:
            bar.hot = false;
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP:
            if (bar.dragging)
                ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED:
            bar.dragging = false;
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        case WM_MOUSEWHEEL:
            return SendMessageW(bar.target, message, wParam, lParam);
        case WM_NCDESTROY:
            for (auto& target : g_targets) {
                if (target.second.first == window)
                    target.second.first = nullptr;
                if (target.second.second == window)
                    target.second.second = nullptr;
            }
            g_bars.erase(it);
            break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

HINSTANCE Instance()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&BarProc), &module);
    return module;
}

void SyncOne(HWND target, HWND& window, bool vertical)
{
    SCROLLBARINFO info{};
    info.cbSize = sizeof info;
    const bool visible = CurrentLook().scrollBars && (GetWindowLongPtrW(target, GWL_STYLE) & (vertical ? WS_VSCROLL : WS_HSCROLL)) &&
                         (GetWindowLongPtrW(target, GWL_STYLE) & WS_VISIBLE) &&
                         GetScrollBarInfo(target, vertical ? OBJID_VSCROLL : OBJID_HSCROLL, &info) &&
                         !(info.rgstate[0] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_OFFSCREEN)) &&
                         info.rcScrollBar.right > info.rcScrollBar.left;
    if (!visible) {
        if (window && IsWindowVisible(window))
            ShowWindow(window, SW_HIDE);
        return;
    }
    const HWND parent = GetParent(target);
    RECT place = info.rcScrollBar;
    if (vertical && (GetWindowLongPtrW(target, GWL_STYLE) & WS_HSCROLL)) {
        // Cover the empty corner as well.
        SCROLLBARINFO other{};
        other.cbSize = sizeof other;
        if (GetScrollBarInfo(target, OBJID_HSCROLL, &other) && !(other.rgstate[0] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_OFFSCREEN)))
            place.bottom = std::max(place.bottom, other.rcScrollBar.bottom);
    }
    MapWindowPoints(nullptr, parent, reinterpret_cast<POINT*>(&place), 2);
    if (!window) {
        WNDCLASSW description{};   // registering twice is harmless, and the plugin can be re-enabled
        description.style = CS_DBLCLKS;
        description.lpfnWndProc = BarProc;
        description.hInstance = Instance();
        description.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        description.lpszClassName = BarClass;
        RegisterClassW(&description);
        window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_NOPARENTNOTIFY, BarClass, L"", WS_CHILD | WS_CLIPSIBLINGS,
                                 0, 0, 0, 0, parent, nullptr, Instance(), nullptr);
        if (!window)
            return;
        g_bars[window].target = target;
        g_bars[window].vertical = vertical;
        SetWindowLongPtrW(target, GWL_STYLE, GetWindowLongPtrW(target, GWL_STYLE) | WS_CLIPSIBLINGS);
    }
    if (GetParent(window) != parent)
        SetParent(window, parent);
    Bar& bar = g_bars[window];
    const bool moved = !EqualRect(&bar.place, &place) || !IsWindowVisible(window);
    if (moved || GetWindow(target, GW_HWNDPREV) == nullptr) {
        bar.place = place;
        SetWindowPos(window, HWND_TOP, place.left, place.top, place.right - place.left, place.bottom - place.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    const SCROLLINFO now = InfoOf(bar);
    if (moved || memcmp(&now, &bar.shown, offsetof(SCROLLINFO, nTrackPos)) != 0 ||
        (vertical && dynamic_cast<cbStyledTextCtrl*>(wxFindWinFromHandle(target))))
        InvalidateRect(window, nullptr, FALSE);
}

} // namespace

bool OwnsScrollBars(HWND window) { return g_targets.count(window) != 0; }

void AttachScrollBars(HWND window)
{
    const wxString name = ClassOf(window);
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    const bool candidate = name == "systreeview32" || name == "syslistview32" || name == "listbox" || name == "edit" ||
                           name.StartsWith("richedit") || name.StartsWith("wxwindow");
    if (candidate && (style & WS_CHILD))
        g_targets.insert({window, {nullptr, nullptr}});
}

void SyncScrollBars(HWND window)
{
    const auto it = g_targets.find(window);
    if (it == g_targets.end())
        return;
    static bool busy = false;   // moving a bar makes the target report another change
    if (busy)
        return;
    busy = true;
    SyncOne(window, it->second.first, true);
    SyncOne(window, it->second.second, false);
    busy = false;
}

void ForgetScrollBars(HWND window)
{
    const auto it = g_targets.find(window);
    if (it == g_targets.end())
        return;
    const auto bars = it->second;
    g_targets.erase(it);
    for (HWND bar : {bars.first, bars.second})
        if (bar && IsWindow(bar))
            DestroyWindow(bar);
}

void DetachScrollBars()
{
    const auto bars = g_bars;
    for (const auto& bar : bars)
        DestroyWindow(bar.first);
    g_bars.clear();
    g_targets.clear();
    UnregisterClassW(BarClass, Instance());
}

} // namespace reforged
