#include "sdk.h"
#include "motion.h"
#include "glass.h"
#include "theme.h"
#include <commctrl.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <thread>

namespace reforged {

namespace {

const wchar_t* const VeilClass = L"ReforgedVeil";

double Milliseconds()
{
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

HMODULE Stay()
{
    // Threads of ours must never outlive the code they run.
    static const HMODULE module = [] {
        HMODULE found = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&Stay), &found);
        return found;
    }();
    return module;
}

struct Picture {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ old = nullptr;
    uint32_t* pixels = nullptr;
    int width, height;
    Picture(int w, int h) : width(w), height(h)
    {
        dc = CreateCompatibleDC(nullptr);
        bitmap = NewPicture(w, h, &pixels);
        old = SelectObject(dc, bitmap);
    }
    ~Picture()
    {
        SelectObject(dc, old);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
};

} // namespace

bool WindowsAnimates()
{
    BOOL on = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
    return on;
}

int Duration(Motion kind)
{
    static const int milliseconds[] = {0, 110, 190, 340};
    const Look& look = CurrentLook();
    const int speed = kind == Motion::Menus ? look.menuSpeed : kind == Motion::Windows ? look.windowSpeed : kind == Motion::Panels ? look.panelSpeed : look.controlSpeed;
    return speed && WindowsAnimates() ? milliseconds[speed] : 0;
}

double Curve(double time)
{
    if (time >= 1)
        return 1;
    const double left = time - 1;
    if (CurrentLook().motion == Look::Spring)
        return 1 + 2.9 * left * left * left + 1.9 * left * left;
    return 1 + left * left * left;   // quick at first, then easing out
}

void Tween::Go(double value)
{
    if (!m_known)
        return Jump(value);
    if (value == m_to)
        return;
    m_from = Value();
    m_to = value;
    m_start = GetTickCount64();
}

void Tween::Play(double from, double to)
{
    m_from = from;
    m_to = to;
    m_known = true;
    m_start = GetTickCount64();
}

double Tween::Value() const
{
    const int duration = Duration(m_kind);
    const double time = duration && m_from != m_to ? static_cast<double>(GetTickCount64() - m_start) / duration : 1;
    return m_from + (m_to - m_from) * Curve(time);
}

bool Tween::Moving() const { return m_from != m_to && GetTickCount64() - m_start < static_cast<ULONGLONG>(Duration(m_kind)); }

// ---------------------------------------------------------------- windows

namespace {

struct Arrival {
    double start;   ///< 0 until everything in the window is painted.
    int duration, x, y, shift;
    std::shared_ptr<std::atomic<bool>> painted;
};
std::map<HWND, Arrival> g_arrivals;
constexpr UINT_PTR ArrivalId = 0xC4B7;
bool g_moving = false;   ///< The current move is ours.

void MoveTo(HWND window, int x, int y)
{
    g_moving = true;
    SetWindowPos(window, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    g_moving = false;
}

LRESULT CALLBACK ArrivalProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    const auto finish = [&](bool home) {
        KillTimer(window, ArrivalId);
        const auto it = g_arrivals.find(window);
        if (it == g_arrivals.end())
            return;
        const Arrival arrival = it->second;
        g_arrivals.erase(it);
        if (home)
            MoveTo(window, arrival.x, arrival.y);
    };
    if (message == WM_TIMER && wParam == ArrivalId) {
        const auto it = g_arrivals.find(window);
        if (it == g_arrivals.end())
            return 0;
        Arrival& arrival = it->second;
        if (!arrival.start) {
            RedrawWindow(window, nullptr, nullptr, RDW_ALLCHILDREN | RDW_UPDATENOW);
            arrival.start = Milliseconds();
            *arrival.painted = true;
        }
        const double time = (Milliseconds() - arrival.start) / arrival.duration;
        if (time >= 1)
            finish(true);
        else
            MoveTo(window, arrival.x, arrival.y + static_cast<int>(std::lround(arrival.shift * (1 - Curve(time)))));
        return 0;
    }
    if (message == WM_ENTERSIZEMOVE)
        finish(false);   // the user has taken over
    if (message == WM_WINDOWPOSCHANGING) {
        // The program may still be looking for the right place: then that is where we are going.
        const auto it = g_arrivals.find(window);
        auto* place = reinterpret_cast<WINDOWPOS*>(lParam);
        if (it != g_arrivals.end() && !it->second.start && !g_moving && !(place->flags & SWP_NOMOVE)) {
            it->second.x = place->x;
            it->second.y = place->y;
        }
    }
    if (message == WM_WINDOWPOSCHANGING && (reinterpret_cast<const WINDOWPOS*>(lParam)->flags & SWP_HIDEWINDOW)) {
        finish(false);
        Vanish(window, Motion::Windows);
    }
    if (message == WM_NCDESTROY) {
        finish(false);
        RemoveWindowSubclass(window, ArrivalProc, id);
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

} // namespace

void Appear(HWND window)
{
    const int duration = Duration(Motion::Windows);
    if (!duration || g_arrivals.count(window) || IsWindowVisible(window) || IsZoomed(window))
        return;
    RECT place;
    GetWindowRect(window, &place);
    // It stays layered afterwards: taking that back would make the whole window blink.
    SetWindowLongW(window, GWL_EXSTYLE, GetWindowLongW(window, GWL_EXSTYLE) | WS_EX_LAYERED);
    SetLayeredWindowAttributes(window, 0, 0, LWA_ALPHA);
    SetWindowSubclass(window, ArrivalProc, ArrivalId, 0);
    const int style = CurrentLook().motion, shift = style == Look::Fade ? 0 : Dip(window, style == Look::Spring ? 30 : 16);
    auto painted = std::make_shared<std::atomic<bool>>(false);
    g_arrivals[window] = {0, duration, place.left, place.top, shift, painted};
    if (shift)
        MoveTo(window, place.left, place.top + shift);
    SetTimer(window, ArrivalId, 10, nullptr);
    // On a thread of its own, so that a window whose program is busy still becomes visible.
    Stay();
    std::thread([window, duration, painted] {
        for (int waited = 0; !*painted && waited < 800; waited += 5)
            Sleep(5);
        const double start = Milliseconds();
        for (double time = 0; time < 1 && IsWindow(window); Sleep(8)) {
            time = std::min(1.0, (Milliseconds() - start) / (duration * 0.8));
            SetLayeredWindowAttributes(window, 0, static_cast<BYTE>(std::lround(255 * (1 - (1 - time) * (1 - time)))), LWA_ALPHA);
        }
    }).detach();
}

// ---------------------------------------------------------------- pictures that fade away

struct Dissolve::Shared {
    std::unique_ptr<Picture> picture;
    POINT at{};
    int duration = 0;
    HANDLE up = CreateEventW(nullptr, TRUE, FALSE, nullptr), go = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~Shared()
    {
        CloseHandle(up);
        CloseHandle(go);
    }
};

Dissolve::Dissolve(HWND window, Motion kind)
{
    const int duration = Duration(kind);
    RECT place;
    if (!duration || !IsWindowVisible(window) || IsIconic(window) || !GetWindowRect(window, &place) || IsRectEmpty(&place))
        return;
    auto shared = std::make_shared<Shared>();
    shared->picture = std::make_unique<Picture>(place.right - place.left, place.bottom - place.top);
    shared->at = POINT{place.left, place.top};
    shared->duration = duration;
    const HDC screen = GetDC(nullptr);
    BitBlt(shared->picture->dc, 0, 0, shared->picture->width, shared->picture->height, screen, place.left, place.top, ScreenCopy());
    ReleaseDC(nullptr, screen);
    GdiFlush();
    m_shared = shared;

    const HMODULE module = Stay();
    std::thread([shared, module] {
        WNDCLASSW type{};
        type.lpfnWndProc = DefWindowProcW;
        type.hInstance = module;
        type.lpszClassName = VeilClass;
        RegisterClassW(&type);   // fails when it is there already
        const Picture& picture = *shared->picture;
        const HWND veil = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, VeilClass, L"", WS_POPUP,
                                          shared->at.x, shared->at.y, picture.width, picture.height, nullptr, nullptr, module, nullptr);
        const auto show = [&](int alpha) {
            BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(alpha), 0};
            SIZE size{picture.width, picture.height};
            POINT from{0, 0}, to = shared->at;
            UpdateLayeredWindow(veil, nullptr, &to, &size, picture.dc, &from, 0, &blend, ULW_ALPHA);
        };
        const auto pump = [] {
            for (MSG message; PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE);)
                DispatchMessageW(&message);
        };
        show(255);
        ShowWindow(veil, SW_SHOWNOACTIVATE);
        pump();
        SetEvent(shared->up);
        // Never stand in the way for long, whatever the program is doing.
        const double patience = Milliseconds() + 1500;
        while (WaitForSingleObject(shared->go, 10) == WAIT_TIMEOUT && Milliseconds() < patience)
            pump();
        const double start = Milliseconds();
        for (double time = 0; time < 0.97; Sleep(8)) {
            time = std::min(1.0, (Milliseconds() - start) / shared->duration);
            show(static_cast<int>(std::lround(255 * (1 - time) * (1 - time))));
            pump();
        }
        ShowWindow(veil, SW_HIDE);
        pump();
        DestroyWindow(veil);
    }).detach();
    WaitForSingleObject(shared->up, 200);
}

Dissolve::~Dissolve()
{
    if (m_shared)
        SetEvent(m_shared->go);
}

void Vanish(HWND window, Motion kind)
{
    if (Manager::IsAppShuttingDown())
        return;
    Dissolve picture(window, kind);
    if (picture.m_shared)
        picture.m_shared->duration = picture.m_shared->duration * 2 / 3;   // leaving is quicker than arriving
}

// ---------------------------------------------------------------- menus

void Unfold(HWND menu, const Glass& glass)
{
    const int duration = Duration(Motion::Menus), width = glass.Width(), height = glass.Height();
    if (!duration)
        return;
    Picture finished(width, height), frame(width, height);
    SendMessageW(menu, WM_PRINT, reinterpret_cast<WPARAM>(finished.dc), PRF_NONCLIENT | PRF_CLIENT | PRF_ERASEBKGND);
    GdiFlush();
    const auto& behind = glass.Behind();
    const int style = CurrentLook().motion, travel = style == Look::Fade ? 0 : Dip(menu, style == Look::Spring ? 26 : 14);
    // A new press counts; letting go of the button that opened the menu does not.
    const int keys[] = {VK_LBUTTON, VK_RBUTTON, VK_ESCAPE, VK_RETURN, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT};
    unsigned held = ~0u;
    const auto hurry = [&] {
        unsigned down = 0;
        for (size_t i = 0; i < std::size(keys); ++i)
            if (GetAsyncKeyState(keys[i]) < 0)
                down |= 1u << i;
        const bool pressed = down & ~held;
        held = down;
        return pressed;
    };
    hurry();
    const HDC dc = GetWindowDC(menu);
    const double start = Milliseconds();
    for (double time = 0; time < 1;) {
        time = std::min(1.0, (Milliseconds() - start) / duration);
        const int shift = static_cast<int>(std::lround(travel * (Curve(time) - 1)));   // comes down from above
        const uint32_t alpha = static_cast<uint32_t>(256 * std::min(1.0, 1 - (1 - time) * (1 - time)));
        for (int y = 0; y < height; ++y) {
            const uint32_t* below = &behind[y * width];
            uint32_t* out = frame.pixels + y * width;
            const int from = y - shift;
            if (from < 0 || from >= height) {
                std::copy_n(below, width, out);
                continue;
            }
            const uint32_t* above = finished.pixels + from * width;
            for (int x = 0; x < width; ++x) {
                const uint32_t a = above[x], b = below[x];
                const uint32_t odd = ((a & 0xFF00FF) * alpha + (b & 0xFF00FF) * (256 - alpha)) >> 8 & 0xFF00FF;
                const uint32_t even = ((a & 0x00FF00) * alpha + (b & 0x00FF00) * (256 - alpha)) >> 8 & 0x00FF00;
                out[x] = odd | even;
            }
        }
        BitBlt(dc, 0, 0, width, height, frame.dc, 0, 0, SRCCOPY);
        GdiFlush();
        // Whoever already knows where to click is not kept waiting.
        if (hurry())
            break;
        Sleep(7);
    }
    BitBlt(dc, 0, 0, width, height, finished.dc, 0, 0, SRCCOPY);
    ReleaseDC(menu, dc);
}

} // namespace reforged
