// Liquid glass: what lies behind a menu, blurred, bent at the edges and tinted with the theme.
#pragma once
#include "paint.h"
#include "theme.h"
#include <cstdint>
#include <vector>

namespace reforged {

class Glass {
public:
    /// Takes the picture behind `area` from `source`. `bounds` is the part of the source that holds one.
    Glass(HDC source, const RECT& area, const RECT& bounds, const wxColour& tint, int radius, HWND scale);
    ~Glass();
    Glass(const Glass&) = delete;
    Glass& operator=(const Glass&) = delete;

    /// For a window that is about to appear at `area` of the screen.
    static Glass* BehindWindow(const RECT& area, const wxColour& tint, int radius, HWND scale);

    HDC Dc() const { return m_dc; }
    int Width() const { return m_width; }
    int Height() const { return m_height; }
    /// Fills any part of the window with the right part of the picture; valid while the glass is.
    HBRUSH Brush(int left, int top);
    /// The untouched picture from before the window appeared.
    const std::vector<uint32_t>& Behind() const { return m_behind; }

private:
    int m_width, m_height;
    HDC m_dc = nullptr;
    HBITMAP m_bitmap = nullptr;
    HGDIOBJ m_old = nullptr;
    uint32_t* m_pixels = nullptr;
    HBRUSH m_brush = nullptr;
    std::vector<uint32_t> m_behind;
};

/// A top-down 32-bit picture in memory.
HBITMAP NewPicture(int width, int height, uint32_t** pixels);
/// True if a dialog with its own transparency is up, which a plain copy of the screen could miss.
DWORD ScreenCopy();

} // namespace reforged
