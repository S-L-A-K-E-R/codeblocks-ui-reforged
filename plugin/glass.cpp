#include "sdk.h"
#include "glass.h"
#include <algorithm>
#include <cmath>

namespace reforged {

namespace {

struct Pixel { float r, g, b; };

Pixel Unpack(uint32_t p) { return {float((p >> 16) & 255), float((p >> 8) & 255), float(p & 255)}; }
uint32_t Pack(const Pixel& p)
{
    const auto part = [](float v) { return static_cast<uint32_t>(std::max(0.0f, std::min(255.0f, v)) + 0.5f); };
    return 0xFF000000u | part(p.r) << 16 | part(p.g) << 8 | part(p.b);
}
Pixel Blend(const Pixel& a, const Pixel& b, float amount)
{
    return {a.r + (b.r - a.r) * amount, a.g + (b.g - a.g) * amount, a.b + (b.b - a.b) * amount};
}
Pixel Of(const wxColour& c) { return {float(c.Red()), float(c.Green()), float(c.Blue())}; }
wxColour ToColour(const Pixel& p) { const uint32_t v = Pack(p); return wxColour((v >> 16) & 255, (v >> 8) & 255, v & 255); }

/// One direction of a box blur; `step` is 1 for rows and the width for columns.
void BlurLine(const uint32_t* in, uint32_t* out, int count, int step, int radius)
{
    int r = 0, g = 0, b = 0;
    const int size = 2 * radius + 1;
    const auto at = [&](int i) { return in[std::max(0, std::min(count - 1, i)) * step]; };
    const auto add = [&](uint32_t p, int sign) { r += sign * int((p >> 16) & 255); g += sign * int((p >> 8) & 255); b += sign * int(p & 255); };
    for (int i = -radius; i <= radius; ++i)
        add(at(i), 1);
    for (int i = 0; i < count; ++i) {
        out[i * step] = 0xFF000000u | uint32_t(r / size) << 16 | uint32_t(g / size) << 8 | uint32_t(b / size);
        add(at(i + radius + 1), 1);
        add(at(i - radius), -1);
    }
}

/// Three box blurs in a row are as good as a Gaussian one.
void Blur(std::vector<uint32_t>& picture, int width, int height, int radius)
{
    if (radius < 1)
        return;
    std::vector<uint32_t> other(picture.size());
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < height; ++y)
            BlurLine(&picture[y * width], &other[y * width], width, 1, radius);
        for (int x = 0; x < width; ++x)
            BlurLine(&other[x], &picture[x], height, width, radius);
    }
}

} // namespace

HBITMAP NewPicture(int width, int height, uint32_t** pixels)
{
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (pixels)
        *pixels = static_cast<uint32_t*>(bits);
    return bitmap;
}

DWORD ScreenCopy()
{
    // Asking for layered windows can make the mouse pointer blink, so only when there may be one.
    bool layered = false;
    EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM found) -> BOOL {
        if (IsWindowVisible(window) && (GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_LAYERED))
            *reinterpret_cast<bool*>(found) = true;
        return TRUE;
    }, reinterpret_cast<LPARAM>(&layered));
    return layered ? SRCCOPY | CAPTUREBLT : SRCCOPY;
}

Glass* Glass::BehindWindow(const RECT& area, const wxColour& tint, int radius, HWND scale)
{
    const int left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const RECT bounds{left, top, left + GetSystemMetrics(SM_CXVIRTUALSCREEN), top + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    const HDC screen = GetDC(nullptr);
    auto* glass = new Glass(screen, area, bounds, tint, radius, scale);
    ReleaseDC(nullptr, screen);
    return glass;
}

Glass::Glass(HDC source, const RECT& area, const RECT& bounds, const wxColour& tint, int radius, HWND scale)
    : m_width(std::max(1L, area.right - area.left)), m_height(std::max(1L, area.bottom - area.top))
{
    const Look& look = CurrentLook();
    const Theme& t = Current();
    m_dc = CreateCompatibleDC(source);
    m_bitmap = NewPicture(m_width, m_height, &m_pixels);
    m_old = SelectObject(m_dc, m_bitmap);

    // The surroundings come along: light from there is bent into the edges.
    const int blur = Dip(scale, 14) * look.glassBlur / 100, reach = Dip(scale, 34) * look.glassBend / 100;
    const int margin = reach + 3 * blur + 2, wide = m_width + 2 * margin, tall = m_height + 2 * margin;
    uint32_t* taken = nullptr;
    const HDC copy = CreateCompatibleDC(source);
    const HBITMAP picture = NewPicture(wide, tall, &taken);
    const HGDIOBJ old = SelectObject(copy, picture);
    RECT want{area.left - margin, area.top - margin, area.left - margin + wide, area.top - margin + tall}, have;
    IntersectRect(&have, &want, &bounds);
    BitBlt(copy, have.left - want.left, have.top - want.top, have.right - have.left, have.bottom - have.top, source, have.left, have.top, ScreenCopy());
    GdiFlush();
    std::vector<uint32_t> sharp(wide * tall);
    const int x0 = have.left - want.left, x1 = have.right - want.left - 1, y0 = have.top - want.top, y1 = have.bottom - want.top - 1;
    for (int y = 0; y < tall; ++y)   // beyond the screen, repeat its edge
        for (int x = 0; x < wide; ++x)
            sharp[y * wide + x] = taken[std::max(y0, std::min(y1, y)) * wide + std::max(x0, std::min(x1, x))] | 0xFF000000u;
    SelectObject(copy, old);
    DeleteObject(picture);
    DeleteDC(copy);
    m_behind.resize(m_width * m_height);
    for (int y = 0; y < m_height; ++y)
        std::copy_n(&sharp[(y + margin) * wide + margin], m_width, &m_behind[y * m_width]);
    std::vector<uint32_t> soft = sharp;
    Blur(soft, wide, tall, blur);

    // As clear as asked for, but never so clear that text gets lost: each brightness that would
    // leave too little contrast is covered a bit more.
    const Pixel paper = Of(tint);
    const float asked = 1 - 0.92f * look.glassClear / 100;
    float covers[256];
    for (int light = 0; light < 256; ++light) {
        float cover = asked;
        for (; cover < 1; cover += 0.02f) {
            const wxColour ground = ToColour(Blend({float(light), float(light), float(light)}, paper, cover));
            if (Contrast(t.text, ground) >= 4.5 && Contrast(t.muted, ground) >= 3)
                break;
        }
        covers[light] = std::min(1.0f, cover);
    }

    const auto sample = [&](float x, float y, float sharpness) {
        x = std::max(0.0f, std::min(wide - 2.0f, x + margin));
        y = std::max(0.0f, std::min(tall - 2.0f, y + margin));
        const int ix = int(x), iy = int(y);
        const float fx = x - ix, fy = y - iy;
        const auto from = [&](const std::vector<uint32_t>& p) {
            const uint32_t* at = &p[iy * wide + ix];
            return Blend(Blend(Unpack(at[0]), Unpack(at[1]), fx), Blend(Unpack(at[wide]), Unpack(at[wide + 1]), fx), fy);
        };
        const Pixel blurred = from(soft);
        return sharpness > 0 ? Blend(blurred, from(sharp), sharpness) : blurred;
    };

    const float r = std::min<float>(radius, std::min(m_width, m_height) / 2.0f), cx = m_width / 2.0f, cy = m_height / 2.0f;
    const float band = std::max<float>(1, Dip(scale, 20)), shine = t.dark ? 0.34f : 0.75f;
    const Pixel white{255, 255, 255}, edge = Of(Mix(t.line, t.dark ? *wxBLACK : t.muted, 0.35));
    for (int y = 0; y < m_height; ++y)
        for (int x = 0; x < m_width; ++x) {
            const float px = x + 0.5f - cx, py = y + 0.5f - cy;
            const float qx = std::fabs(px) - (cx - r), qy = std::fabs(py) - (cy - r);
            const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f), corner = std::sqrt(ox * ox + oy * oy);
            const float depth = r - corner - std::min(std::max(qx, qy), 0.0f);   // distance to the edge, inwards
            uint32_t& out = m_pixels[y * m_width + x];
            const uint32_t outside = m_behind[y * m_width + x];
            if (depth <= -0.5f) {
                out = outside;
                continue;
            }
            // Which way is out?
            float nx = 0, ny = 0;
            if (corner > 0 && qx > 0 && qy > 0) { nx = std::copysign(ox / corner, px); ny = std::copysign(oy / corner, py); }
            else if (qx > qy) nx = std::copysign(1.0f, px);
            else ny = std::copysign(1.0f, py);

            Pixel p;
            if (depth < band && reach > 0) {
                const float k = 1 - depth / band, shift = reach * k * k, sharpness = 0.45f * k;
                // The colours bend by slightly different amounts, as in real glass.
                const Pixel red = sample(x + nx * shift * 1.12f, y + ny * shift * 1.12f, sharpness);
                const Pixel green = sample(x + nx * shift, y + ny * shift, sharpness);
                const Pixel blue = sample(x + nx * shift * 0.88f, y + ny * shift * 0.88f, sharpness);
                p = {red.r, green.g, blue.b};
            } else {
                p = Unpack(soft[(y + margin) * wide + x + margin]);
            }
            const float gray = 0.3f * p.r + 0.6f * p.g + 0.1f * p.b;
            p = Blend({gray, gray, gray}, p, 1.35f);
            p = Blend(p, paper, covers[std::max(0, std::min(255, int(gray)))]);

            // Light from the upper left: a thin rim, and a soft glow along the inside.
            const float facing = 0.5f - 0.5f * (nx * 0.6f + ny * 0.8f), back = 1 - facing;
            const float glow = std::max(0.0f, 1 - depth / band);
            p = Blend(p, white, shine * 0.16f * glow * glow * facing);
            const float rim = std::max(0.0f, 1 - std::fabs(depth - 1.5f));
            p = Blend(p, white, rim * shine * (0.25f + 0.75f * facing * facing + 0.35f * back * back));
            p = Blend(p, edge, std::max(0.0f, 1 - std::fabs(depth - 0.5f)) * 0.8f);
            out = depth < 0.5f ? Pack(Blend(Unpack(outside), p, depth + 0.5f)) : Pack(p);
        }
}

Glass::~Glass()
{
    if (m_brush)
        DeleteObject(m_brush);
    SelectObject(m_dc, m_old);
    DeleteObject(m_bitmap);
    DeleteDC(m_dc);
}

HBRUSH Glass::Brush(int left, int top)
{
    if (!m_brush) {
        // Brushes start at the corner of the client area, which lies inside the border.
        const HDC dc = CreateCompatibleDC(m_dc);
        const HBITMAP part = NewPicture(std::max(1, m_width - left), std::max(1, m_height - top), nullptr);
        const HGDIOBJ old = SelectObject(dc, part);
        BitBlt(dc, 0, 0, m_width - left, m_height - top, m_dc, left, top, SRCCOPY);
        SelectObject(dc, old);
        m_brush = CreatePatternBrush(part);
        DeleteObject(part);
        DeleteDC(dc);
    }
    return m_brush;
}

} // namespace reforged
