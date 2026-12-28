// Double-buffered, antialiased drawing on plain Windows device contexts.
#pragma once
#include <wx/bitmap.h>
#include <wx/colour.h>
#include <wx/dc.h>
#include <wx/font.h>
#include <wx/msw/wrapwin.h>
#include <string>

namespace Gdiplus { class Graphics; }

namespace reforged {

inline COLORREF Rgb(const wxColour& c) { return RGB(c.Red(), c.Green(), c.Blue()); }
/// Scales a 96 dpi length to the window's monitor.
int Dip(HWND window, int value);

bool StartPainting();   ///< Starts GDI+; call once.
void StopPainting();

/// A cached icon in two inks, `size` pixels square.
wxBitmap Icon(const std::string& name, int size, const wxColour& ink, const wxColour& accent);
bool HasIcon(const std::string& name);
/// Code::Blocks' own logo, taken from the running program.
wxBitmap ProgramIcon(int size);
/// The picture with a band of light on its way across; `way` goes from 0 to 1. The picture itself stays as it is.
wxBitmap Glint(const wxBitmap& picture, double way);
void ClearIconCache();

/// Draws into an off-screen bitmap and copies it to the target when destroyed.
class Canvas {
public:
    Canvas(HDC target, const RECT& area, const wxColour& background);
    Canvas(wxDC& target, const RECT& area, const wxColour& background);
    Canvas(wxDC& target, const wxRect& area, const wxColour& background);
    ~Canvas();
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    HDC Dc() const { return m_dc; }
    void Fill(const RECT& r, const wxColour& colour);
    /// Covers the canvas with a picture; `x` and `y` are where its corner lies on the target.
    void Backdrop(HDC picture, int x, int y);
    void Box(const RECT& r, double radius, const wxColour& fill, const wxColour& border = wxColour(), int alpha = 255);
    void Line(double x1, double y1, double x2, double y2, const wxColour& colour, double width = 1);
    void Dot(double x, double y, double radius, const wxColour& colour);
    void Ring(double x, double y, double radius, const wxColour& colour, double width);
    void Text(const wxString& text, RECT r, HFONT font, const wxColour& colour, UINT flags);
    static SIZE Measure(HDC dc, const wxString& text, HFONT font);
    /// Centres an icon in `r`.
    void Icon(const std::string& name, const RECT& r, int size, const wxColour& ink, const wxColour& accent);
    void Bitmap(const wxBitmap& bitmap, int x, int y, int alpha = 255);

private:
    void Begin(HDC target, const RECT& area, const wxColour& background);
    HDC m_target = nullptr, m_dc = nullptr;
    HBITMAP m_bitmap = nullptr;
    HGDIOBJ m_oldBitmap = nullptr;
    RECT m_area{};
    Gdiplus::Graphics* m_g = nullptr;
};

inline RECT ToRect(const wxRect& r) { return RECT{r.x, r.y, r.x + r.width, r.y + r.height}; }
inline RECT Inset(RECT r, int dx, int dy) { InflateRect(&r, -dx, -dy); return r; }
inline HFONT FontOf(const wxFont& f) { return reinterpret_cast<HFONT>(f.GetHFONT()); }

/// The UI font in the sizes the shell uses.
const wxFont& UiFont(HWND window, double scale = 1.0, bool bold = false);

} // namespace reforged
