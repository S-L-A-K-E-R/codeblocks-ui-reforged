// A dialog without a frame whose controls are drawn, for the theme studio and the colour editor.
#pragma once
#include "paint.h"
#include "theme.h"
#include <wx/dialog.h>
#include <functional>
#include <vector>

namespace reforged {

class Board : public wxDialog {
public:
    Board(wxWindow* parent, const wxString& title, const wxSize& dips);

protected:
    /// Draws everything and calls Add() for whatever can be clicked.
    virtual void Draw(Canvas& canvas, const wxSize& size) = 0;
    virtual void OnKey(wxKeyEvent& event) { event.Skip(); }
    virtual void OnWheel(int) {}

    int D(int value) const { return Dip(static_cast<HWND>(GetHandle()), value); }
    HFONT Font(double scale = 1.0, bool bold = false) const { return FontOf(UiFont(static_cast<HWND>(GetHandle()), scale, bold)); }
    /// True while drawing the item that the next Add() will describe, if the mouse is on it.
    bool Hot() const { return static_cast<int>(m_items.size()) == m_hot; }
    /// `run` is called on a click; `drag`, if given, also while the mouse moves with the button down.
    void Add(const wxRect& place, std::function<void()> run, std::function<void(const wxPoint&)> drag = {}) { m_items.push_back({place, std::move(run), std::move(drag)}); }
    void Repaint() { m_canvas->Refresh(); }
    wxWindow* Surface() const { return m_canvas; }

    void Header(Canvas& canvas, const wxSize& size, const wxString& title, const wxString& detail);
    void Button(Canvas& canvas, const wxRect& place, const wxString& label, bool primary, bool enabled, std::function<void()> run);
    /// Draws a button as wide as its label and returns where the next one can start.
    int Button(Canvas& canvas, int x, int y, const wxString& label, bool enabled, std::function<void()> run);
    int Segments(Canvas& canvas, int x, int y, const std::vector<wxString>& labels, int active, const std::function<void(int)>& pick);
    void Switch(Canvas& canvas, int x, int y, int width, const wxString& label, const wxString& detail, bool on, std::function<void()> toggle);

private:
    struct Item { wxRect place; std::function<void()> run; std::function<void(const wxPoint&)> drag; };
    void OnPaint(wxPaintEvent& event);
    void OnPress(wxMouseEvent& event);
    void OnMove(wxMouseEvent& event);
    int HitTest(const wxPoint& at) const;
    void SetHot(int index);
    wxWindow* m_canvas;
    std::vector<Item> m_items;
    std::function<void(const wxPoint&)> m_drag;
    int m_hot = -1;
};

} // namespace reforged
