#include "sdk.h"
#include "board.h"
#include <wx/dcclient.h>
#include <algorithm>
#include <cmath>

namespace reforged {

Board::Board(wxWindow* parent, const wxString& title, const wxSize& dips)
    : wxDialog(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxCLIP_CHILDREN)
{
    m_canvas = new wxWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxWANTS_CHARS | wxCLIP_CHILDREN);
    m_canvas->SetBackgroundStyle(wxBG_STYLE_PAINT);
    m_canvas->Bind(wxEVT_PAINT, &Board::OnPaint, this);
    m_canvas->Bind(wxEVT_MOTION, &Board::OnMove, this);
    m_canvas->Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { SetHot(-1); });
    m_canvas->Bind(wxEVT_LEFT_DOWN, &Board::OnPress, this);
    m_canvas->Bind(wxEVT_LEFT_DCLICK, &Board::OnPress, this);
    m_canvas->Bind(wxEVT_LEFT_UP, [this](wxMouseEvent&) {
        m_drag = {};
        if (m_canvas->HasCapture())
            m_canvas->ReleaseMouse();
    });
    m_canvas->Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) { m_drag = {}; });
    m_canvas->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) { OnKey(event); });
    m_canvas->Bind(wxEVT_MOUSEWHEEL, [this](wxMouseEvent& event) { OnWheel(event.GetWheelRotation() > 0 ? -1 : 1); });
    Bind(wxEVT_SIZE, [this](wxSizeEvent& event) { m_canvas->SetSize(GetClientSize()); event.Skip(); });
    // Never larger than the screen's working area.
    const wxSize room = wxGetClientDisplayRect().GetSize();
    SetClientSize(std::min(room.x, D(dips.x)), std::min(room.y, D(dips.y)));
    m_canvas->SetSize(GetClientSize());
    CentreOnParent();
    m_canvas->SetFocus();
    m_clock.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { m_canvas->Refresh(); });
}

double Board::Follow(const Tween& tween)
{
    if (tween.Moving() && !m_clock.IsRunning())
        m_clock.StartOnce(12);
    return tween.Value();
}

double Board::Glide(const wxString& key, double target)
{
    Tween& tween = m_tweens[key];
    tween.Go(target);
    return Follow(tween);
}

void Board::OnPaint(wxPaintEvent&)
{
    wxPaintDC paint(m_canvas);
    const Theme& t = Current();
    const wxSize size = m_canvas->GetClientSize();
    Canvas canvas(paint, wxRect(size), t.panel);
    m_items.clear();
    Draw(canvas, size);
    const wxColour edge = Mix(t.line, t.muted, 0.3);
    canvas.Fill(RECT{0, 0, size.x, 1}, edge);
    canvas.Fill(RECT{0, size.y - 1, size.x, size.y}, edge);
    canvas.Fill(RECT{0, 0, 1, size.y}, edge);
    canvas.Fill(RECT{size.x - 1, 0, size.x, size.y}, edge);
}

void Board::OnPress(wxMouseEvent& event)
{
    m_canvas->SetFocus();
    const int index = HitTest(event.GetPosition());
    if (index >= 0) {
        const Item item = m_items[index];   // running it may redraw and replace the list
        if (item.drag) {
            m_drag = item.drag;
            if (!m_canvas->HasCapture())
                m_canvas->CaptureMouse();
            m_drag(event.GetPosition());
        } else if (item.run) {
            item.run();
        }
    } else if (event.GetY() < D(84)) {
        // No title bar of its own: the heading is the handle.
        ReleaseCapture();
        SendMessageW(static_cast<HWND>(GetHandle()), WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
}

void Board::OnMove(wxMouseEvent& event)
{
    if (m_drag && event.LeftIsDown())
        m_drag(event.GetPosition());
    else
        SetHot(HitTest(event.GetPosition()));
}

int Board::HitTest(const wxPoint& at) const
{
    for (size_t i = 0; i < m_items.size(); ++i)
        if (m_items[i].place.Contains(at))
            return static_cast<int>(i);
    return -1;
}

void Board::SetHot(int index)
{
    if (index != m_hot) {
        m_hot = index;
        m_canvas->Refresh();
    }
}

void Board::Header(Canvas& canvas, const wxSize& size, const wxString& title, const wxString& detail)
{
    const Theme& t = Current();
    const int margin = D(26);
    const wxRect close(size.x - D(48), D(14), D(30), D(30));
    if (Hot())
        canvas.Box(ToRect(close), CurrentLook().Radius(), Mix(t.panel, t.text, 0.1));
    canvas.Icon("close", ToRect(close), D(16), Hot() ? t.text : t.muted, t.accent);
    Add(close, [this] { EndModal(wxID_CANCEL); });
    canvas.Text(title, RECT{margin, D(16), size.x - D(60), D(50)}, Font(1.9, true), t.text, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    canvas.Text(detail, RECT{margin, D(50), size.x - margin, D(72)}, Font(1.05), t.muted, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
}

void Board::Button(Canvas& canvas, const wxRect& place, const wxString& label, bool primary, bool enabled, std::function<void()> run)
{
    const Theme& t = Current();
    wxColour face = primary && enabled ? t.accent : t.raised;
    if (Hot() && enabled)
        face = Mix(face, t.text, 0.1);
    if (!enabled)
        face = Mix(face, t.panel, 0.6);
    canvas.Box(ToRect(place), CurrentLook().Radius(), face, primary && enabled ? face : Mix(t.line, enabled ? t.muted : t.panel, 0.2));
    canvas.Text(label, ToRect(place), Font(), !enabled ? Mix(t.muted, t.panel, 0.35) : primary ? Readable(t.onAccent, face) : t.text,
                DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
    Add(place, enabled ? std::move(run) : std::function<void()>());
}

int Board::Button(Canvas& canvas, int x, int y, const wxString& label, bool enabled, std::function<void()> run)
{
    const int width = Canvas::Measure(canvas.Dc(), label, Font()).cx + D(26);
    Button(canvas, wxRect(x, y, width, D(32)), label, false, enabled, std::move(run));
    return x + width + D(8);
}

int Board::Segments(Canvas& canvas, int x, int y, const std::vector<wxString>& labels, int active, const std::function<void(int)>& pick)
{
    const Theme& t = Current();
    int width = 0;
    std::vector<int> widths;
    for (const wxString& label : labels) {
        widths.push_back(Canvas::Measure(canvas.Dc(), label, Font()).cx + D(24));
        width += widths.back();
    }
    const int radius = CurrentLook().Radius();
    canvas.Box(RECT{x, y, x + width + D(4), y + D(30)}, radius, t.editor, t.line);
    if (active >= 0 && active < static_cast<int>(labels.size())) {   // the mark slides from one to the next
        int left = x + D(2);
        for (int i = 0; i < active; ++i)
            left += widths[i];
        const wxString key = m_row + labels.front() + labels.back();
        const int from = static_cast<int>(std::lround(Glide(key + "<", left))), to = static_cast<int>(std::lround(Glide(key + ">", left + widths[active])));
        canvas.Box(RECT{std::max(x + D(1), from), y + D(2), std::min(x + width + D(3), to), y + D(28)}, std::max(0, radius - 2), t.accent);
    }
    int at = x + D(2);
    for (size_t i = 0; i < labels.size(); ++i) {
        const wxRect cell(at, y + D(2), widths[i], D(26));
        const bool on = static_cast<int>(i) == active;
        if (!on && Hot())
            canvas.Box(ToRect(cell), std::max(0, radius - 2), Mix(t.editor, t.text, 0.07));
        canvas.Text(labels[i], ToRect(cell), Font(), on ? t.onAccent : t.text, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
        Add(cell, [pick, i] { pick(static_cast<int>(i)); });
        at += widths[i];
    }
    return x + width + D(4);
}

void Board::Switch(Canvas& canvas, int x, int y, int width, const wxString& label, const wxString& detail, bool on, std::function<void()> toggle)
{
    const Theme& t = Current();
    const wxRect place(x, y, width, D(42));
    if (Hot())
        canvas.Box(ToRect(place), CurrentLook().Radius(), Mix(t.panel, t.text, 0.05));
    const int w = D(34), h = D(18), left = x + D(8), top = y + D(12);
    const bool sharp = CurrentLook().corners == Look::Sharp;
    const double moved = Glide(label, on ? 1 : 0), lit = std::max(0.0, std::min(1.0, moved));
    canvas.Box(RECT{left, top, left + w, top + h}, sharp ? 0 : h / 2.0, Mix(t.editor, t.accent, lit), Mix(Mix(t.line, t.muted, 0.5), t.accent, lit));
    const double knob = left + h / 2.0 + (w - h) * std::max(-0.1, std::min(1.1, moved));
    if (sharp)
        canvas.Fill(RECT{int(knob) - D(5), top + D(4), int(knob) + D(5), top + h - D(4)}, on ? t.onAccent : t.muted);
    else
        canvas.Dot(knob, top + h / 2.0, D(6), on ? t.onAccent : t.muted);
    canvas.Text(label, RECT{left + w + D(12), y + D(4), x + width, y + D(23)}, Font(), t.text, DT_SINGLELINE | DT_VCENTER);
    canvas.Text(detail, RECT{left + w + D(12), y + D(22), x + width - D(4), y + D(40)}, Font(0.88), t.muted, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    Add(place, std::move(toggle));
}

void Board::Slider(Canvas& canvas, int x, int y, int width, const wxString& label, int value, bool enabled, const std::function<void(int)>& change)
{
    const Theme& t = Current();
    const wxRect track(x + D(108), y, width - D(108) - D(48), D(30));
    const wxColour quiet = Mix(t.muted, t.panel, 0.45);
    canvas.Text(label, RECT{x, y, track.x, y + D(30)}, Font(), enabled ? t.muted : quiet, DT_SINGLELINE | DT_VCENTER);
    canvas.Text(wxString::Format("%d%%", value), RECT{track.GetRight() + D(8), y, x + width, y + D(30)}, Font(), enabled ? t.text : quiet, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
    const int middle = y + D(15), thick = D(4), at = track.x + (track.width - 1) * value / 100;
    const double radius = CurrentLook().corners == Look::Sharp ? 0 : thick / 2.0;
    canvas.Box(RECT{track.x, middle - thick / 2, track.x + track.width, middle + thick - thick / 2}, radius, Mix(t.line, t.muted, 0.35));
    canvas.Box(RECT{track.x, middle - thick / 2, at, middle + thick - thick / 2}, radius, enabled ? t.accent : quiet);
    canvas.Dot(at, middle, D(Hot() && enabled ? 9 : 8), t.panel);
    canvas.Dot(at, middle, D(Hot() && enabled ? 8 : 7), enabled ? t.accent : quiet);
    if (enabled)
        Add(track.Inflate(D(8), 0), {}, [change, track](const wxPoint& mouse) {
            change(std::max(0, std::min(100, static_cast<int>(std::lround(100.0 * (mouse.x - track.x) / (track.width - 1))))));
        });
    else
        Add(track, {});
}

} // namespace reforged
