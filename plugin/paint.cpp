#include "paint.h"
#include "theme.h"
#include <wx/bmpbndl.h>
#include <wx/icon.h>
#include <wx/image.h>
#include <wx/settings.h>
#include <algorithm>
#include <cmath>
using std::min;
using std::max;
#include <objidl.h>
#include <gdiplus.h>
#include <map>
#include <tuple>

namespace reforged {

namespace {

ULONG_PTR g_token = 0;

Gdiplus::Color Argb(const wxColour& c, int alpha = 255)
{
    return Gdiplus::Color(alpha, c.Red(), c.Green(), c.Blue());
}

void RoundedPath(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float radius)
{
    const float d = min(radius * 2, min(w, h));
    if (d <= 0.5f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}

using IconKey = std::tuple<std::string, int, unsigned, unsigned, unsigned>;
std::map<IconKey, wxBitmap>& IconCache()
{
    static std::map<IconKey, wxBitmap> cache;
    return cache;
}

void Replace(std::string& text, const std::string& from, const std::string& to)
{
    for (size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size())
        text.replace(at, from.size(), to);
}

std::string Hex(const wxColour& c) { return c.GetAsString(wxC2S_HTML_SYNTAX).ToStdString(); }

} // namespace

int Dip(HWND window, int value)
{
    HDC dc = GetDC(window);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(window, dc);
    return MulDiv(value, dpi, 96);
}

bool StartPainting()
{
    Gdiplus::GdiplusStartupInput input;
    return g_token || Gdiplus::GdiplusStartup(&g_token, &input, nullptr) == Gdiplus::Ok;
}

void StopPainting()
{
    ClearIconCache();
    if (g_token)
        Gdiplus::GdiplusShutdown(g_token);
    g_token = 0;
}

bool HasIcon(const std::string& name) { return Library::Get().Icon(name) != nullptr; }
void ClearIconCache() { IconCache().clear(); }

wxBitmap Icon(const std::string& name, int size, const wxColour& ink, const wxColour& accent)
{
    const IconKey key(name, size, ink.GetRGB(), accent.GetRGB(), Current().green.GetRGB());
    auto& cache = IconCache();
    const auto hit = cache.find(key);
    if (hit != cache.end())
        return hit->second;

    const std::string* source = Library::Get().Icon(name);
    if (!source || size <= 0)
        return wxBitmap();
    std::string svg = *source;
    const Theme& t = Current();
    const Look& look = CurrentLook();
    if (look.iconWeight != 1)
        Replace(svg, "stroke-width=\"1.6\"", look.iconWeight ? "stroke-width=\"2.1\"" : "stroke-width=\"1.2\"");
    Replace(svg, "currentColor", Hex(ink));
    Replace(svg, "var(--accent)", Hex(look.plainIcons ? ink : accent));
    Replace(svg, "var(--red)", Hex(t.red));
    Replace(svg, "var(--green)", Hex(t.green));
    Replace(svg, "var(--yellow)", Hex(t.yellow));
    Replace(svg, "var(--blue)", Hex(t.blue));
    const wxSize pixels(size, size);
    const wxBitmap bitmap = wxBitmapBundle::FromSVG(svg.c_str(), pixels).GetBitmap(pixels);
    cache[key] = bitmap;
    return bitmap;
}

wxBitmap ProgramIcon(int size)
{
    static std::map<int, wxBitmap> cache;
    static const wxImage original = [] {
        // The largest version, so that it stays sharp at every size.
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        for (const int wanted : {256, 48, 32}) {
            HICON handle = nullptr;
            UINT id = 0;
            const UINT found = PrivateExtractIconsW(path, 0, wanted, wanted, &handle, &id, 1, 0);
            if (found == 0 || found == UINT_MAX || !handle)
                continue;
            wxIcon icon;
            icon.CreateFromHICON(handle);
            const wxImage image = wxBitmap(icon).ConvertToImage();
            if (image.IsOk())
                return image;
        }
        return wxImage();
    }();
    if (!original.IsOk() || size <= 0)
        return wxBitmap();
    wxBitmap& bitmap = cache[size];
    if (!bitmap.IsOk())
        bitmap = wxBitmap(original.Scale(size, size, wxIMAGE_QUALITY_HIGH));
    return bitmap;
}

wxBitmap Glint(const wxBitmap& picture, double way)
{
    wxImage image = picture.ConvertToImage();
    if (!image.IsOk() || way <= 0 || way >= 1)
        return picture;
    const int width = image.GetWidth(), height = image.GetHeight();
    // A broad band and a thin one behind it, slanted, coming from the upper left.
    const double at = -0.35 + 2.25 * way * way * (3 - 2 * way);
    const auto band = [](double distance, double wide) { return std::exp(-distance * distance / (wide * wide)); };
    unsigned char* pixel = image.GetData();
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const double place = (x + 0.5) / width + 0.55 * (y + 0.5) / height;
            const double light = std::min(1.0, 0.8 * band(place - at, 0.16) + 0.4 * band(place - at + 0.34, 0.05));
            for (int channel = 0; channel < 3; ++channel, ++pixel)
                *pixel = static_cast<unsigned char>(*pixel + (255 - *pixel) * light);
        }
    return wxBitmap(image);
}

const wxFont& UiFont(HWND window, double scale, bool bold)
{
    static std::map<std::tuple<int, int, bool>, wxFont> fonts;
    static wxString face;
    static int size = 100;
    const Look& look = CurrentLook();
    if (face != look.font || size != look.textSize) {
        fonts.clear();
        face = look.font;
        size = look.textSize;
    }
    const int dpi = Dip(window, 96);
    wxFont& font = fonts[{dpi, static_cast<int>(scale * 100), bold}];
    if (!font.IsOk()) {
        font = wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT);
        if (!face.empty())
            font.SetFaceName(face);   // keeps the old one if it is not installed
        font.SetFractionalPointSize(font.GetFractionalPointSize() * scale * size / 100);
        if (bold)
            font.SetWeight(wxFONTWEIGHT_SEMIBOLD);
    }
    return font;
}

Canvas::Canvas(HDC target, const RECT& area, const wxColour& background) { Begin(target, area, background); }
Canvas::Canvas(wxDC& target, const RECT& area, const wxColour& background)
{
    Begin(static_cast<HDC>(target.GetHDC()), area, background);
}
Canvas::Canvas(wxDC& target, const wxRect& area, const wxColour& background)
{
    Begin(static_cast<HDC>(target.GetHDC()), ToRect(area), background);
}

void Canvas::Begin(HDC target, const RECT& area, const wxColour& background)
{
    m_target = target;
    m_area = area;
    const int width = max(1L, area.right - area.left), height = max(1L, area.bottom - area.top);
    m_dc = CreateCompatibleDC(target);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    m_bitmap = CreateDIBSection(target, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    m_oldBitmap = SelectObject(m_dc, m_bitmap);
    // Callers keep using the target's coordinates.
    SetViewportOrgEx(m_dc, -area.left, -area.top, nullptr);
    Fill(area, background);
    m_g = new Gdiplus::Graphics(m_dc);
    m_g->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    m_g->SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
}

Canvas::~Canvas()
{
    delete m_g;
    BitBlt(m_target, m_area.left, m_area.top, m_area.right - m_area.left, m_area.bottom - m_area.top,
           m_dc, m_area.left, m_area.top, SRCCOPY);
    SelectObject(m_dc, m_oldBitmap);
    DeleteObject(m_bitmap);
    DeleteDC(m_dc);
}

void Canvas::Fill(const RECT& r, const wxColour& colour)
{
    if (m_g)
        m_g->Flush(Gdiplus::FlushIntentionSync);
    SetBkColor(m_dc, Rgb(colour));
    ExtTextOutW(m_dc, 0, 0, ETO_OPAQUE, &r, L"", 0, nullptr);
}

void Canvas::Backdrop(HDC picture, int x, int y)
{
    m_g->Flush(Gdiplus::FlushIntentionSync);
    BitBlt(m_dc, m_area.left, m_area.top, m_area.right - m_area.left, m_area.bottom - m_area.top, picture, m_area.left - x, m_area.top - y, SRCCOPY);
}

void Canvas::Box(const RECT& r, double radius, const wxColour& fill, const wxColour& border, int alpha)
{
    if (r.right <= r.left || r.bottom <= r.top)
        return;
    const float inset = border.IsOk() ? 0.5f : 0.0f;
    Gdiplus::GraphicsPath path;
    RoundedPath(path, r.left + inset, r.top + inset, r.right - r.left - 2 * inset, r.bottom - r.top - 2 * inset,
                static_cast<float>(radius));
    if (fill.IsOk()) {
        Gdiplus::SolidBrush brush(Argb(fill, alpha));
        m_g->FillPath(&brush, &path);
    }
    if (border.IsOk()) {
        Gdiplus::Pen pen(Argb(border), 1.0f);
        m_g->DrawPath(&pen, &path);
    }
    m_g->Flush(Gdiplus::FlushIntentionSync);
}

void Canvas::Line(double x1, double y1, double x2, double y2, const wxColour& colour, double width)
{
    Gdiplus::Pen pen(Argb(colour), static_cast<float>(width));
    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    m_g->DrawLine(&pen, float(x1), float(y1), float(x2), float(y2));
    m_g->Flush(Gdiplus::FlushIntentionSync);
}

void Canvas::Dot(double x, double y, double radius, const wxColour& colour)
{
    Gdiplus::SolidBrush brush(Argb(colour));
    m_g->FillEllipse(&brush, float(x - radius), float(y - radius), float(radius * 2), float(radius * 2));
    m_g->Flush(Gdiplus::FlushIntentionSync);
}

void Canvas::Ring(double x, double y, double radius, const wxColour& colour, double width)
{
    Gdiplus::Pen pen(Argb(colour), static_cast<float>(width));
    m_g->DrawEllipse(&pen, float(x - radius), float(y - radius), float(radius * 2), float(radius * 2));
    m_g->Flush(Gdiplus::FlushIntentionSync);
}

void Canvas::Text(const wxString& text, RECT r, HFONT font, const wxColour& colour, UINT flags)
{
    const HGDIOBJ old = SelectObject(m_dc, font);
    SetBkMode(m_dc, TRANSPARENT);
    SetTextColor(m_dc, Rgb(colour));
    DrawTextW(m_dc, text.wc_str(), static_cast<int>(text.length()), &r, flags);
    SelectObject(m_dc, old);
}

SIZE Canvas::Measure(HDC dc, const wxString& text, HFONT font)
{
    const HGDIOBJ old = SelectObject(dc, font);
    RECT r{0, 0, 10000, 1000};
    DrawTextW(dc, text.wc_str(), static_cast<int>(text.length()), &r, DT_CALCRECT | DT_SINGLELINE);
    SelectObject(dc, old);
    return SIZE{r.right, r.bottom};
}

void Canvas::Bitmap(const wxBitmap& bitmap, int x, int y, int alpha)
{
    if (!bitmap.IsOk())
        return;
    m_g->Flush(Gdiplus::FlushIntentionSync);
    HDC source = CreateCompatibleDC(m_dc);
    const HGDIOBJ old = SelectObject(source, reinterpret_cast<HBITMAP>(bitmap.GetHBITMAP()));
    const int w = bitmap.GetWidth(), h = bitmap.GetHeight();
    if (bitmap.HasAlpha()) {
        const BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(alpha), AC_SRC_ALPHA};
        GdiAlphaBlend(m_dc, x, y, w, h, source, 0, 0, w, h, blend);
        SelectObject(source, old);
    } else {
        SelectObject(source, old);
        // Old masked bitmaps: let wxWidgets apply the mask.
        wxBitmap copy(bitmap);
        copy.UseAlpha(false);
        wxImage image = copy.ConvertToImage();
        if (image.IsOk()) {
            if (!image.HasAlpha())
                image.InitAlpha();
            wxBitmap converted(image);
            const HGDIOBJ again = SelectObject(source, reinterpret_cast<HBITMAP>(converted.GetHBITMAP()));
            const BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(alpha), AC_SRC_ALPHA};
            GdiAlphaBlend(m_dc, x, y, w, h, source, 0, 0, w, h, blend);
            SelectObject(source, again);
        }
    }
    DeleteDC(source);
}

void Canvas::Icon(const std::string& name, const RECT& r, int size, const wxColour& ink, const wxColour& accent)
{
    Bitmap(reforged::Icon(name, size, ink, accent), (r.left + r.right - size) / 2, (r.top + r.bottom - size) / 2);
}

} // namespace reforged
