#include "sdk.h"
#include "maker.h"
#include "board.h"
#include <wx/image.h>
#include <wx/textctrl.h>
#include <wx/timer.h>
#include <algorithm>
#include <cmath>

namespace reforged {

namespace {

const wxString DraftId = "reforged-draft";

struct Hsv { double h = 0, s = 0, v = 0; };

wxColour FromHsv(const Hsv& c)
{
    const auto channel = [&](double n) {
        const double k = std::fmod(n + c.h * 6, 6.0);
        return static_cast<unsigned char>(std::lround(255 * c.v * (1 - c.s * std::max(0.0, std::min({k, 4 - k, 1.0})))));
    };
    return wxColour(channel(5), channel(3), channel(1));
}

Hsv ToHsv(const wxColour& colour, double hueIfGray)
{
    const double r = colour.Red() / 255.0, g = colour.Green() / 255.0, b = colour.Blue() / 255.0;
    const double high = std::max({r, g, b}), span = high - std::min({r, g, b});
    Hsv c;
    c.v = high;
    c.s = high == 0 ? 0 : span / high;
    c.h = span == 0 ? hueIfGray : (high == r ? std::fmod((g - b) / span + 6, 6.0) : high == g ? (b - r) / span + 2 : (r - g) / span + 4) / 6;
    return c;
}

class Maker : public Board {
public:
    Maker(wxWindow* parent, const std::function<void()>& changed) : Board(parent, "Edit colours", wxSize(724, 588)), m_changed(changed), m_before(CurrentLook())
    {
        const Theme* original = Library::Get().Find(m_before.theme);
        m_path = original ? original->path : wxString();
        m_draft = Current();   // with the chosen accent, if there is one
        m_draft.id = DraftId;
        m_draft.path.clear();
        m_draft.order = 2000;
        if (m_path.empty()) {
            m_draft.name = "My " + m_draft.name;
            m_draft.author.clear();
            m_draft.tagline = "Based on " + Current().name;
        }
        m_name = Input(m_draft.name);
        m_author = Input(m_draft.author);
        m_hex = Input("");
        m_name->SetHint("Name");
        m_author->SetHint("Author, shown when you share it");
        m_name->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { m_draft.name = m_name->GetValue().Trim().Trim(false).Left(60); Repaint(); });
        m_author->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { m_draft.author = m_author->GetValue().Trim().Trim(false).Left(60); });
        m_hex->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
            wxString value = m_hex->GetValue().Trim().Trim(false);
            if (!value.StartsWith("#"))
                value = "#" + value;
            wxColour colour;
            if (!m_filling && value.length() == 7 && colour.Set(value)) {
                Set(colour);
                m_hsv = ToHsv(colour, m_hsv.h);
            }
        });
        m_apply.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { Apply(); });
        const wxRect frame = parent->GetScreenRect();
        SetPosition(wxPoint(std::max(frame.x, frame.GetRight() - GetSize().x - D(28)), std::max(frame.y, std::min(frame.y + D(84), frame.GetBottom() - GetSize().y))));
        Appear(static_cast<HWND>(GetHandle()));
        Pick(7);   // the accent: the one people come for
        Apply();
    }

    /// Puts everything back unless the theme was saved.
    void Finish()
    {
        m_apply.Stop();
        Library::Get().Load();
        if (!m_saved)
            CurrentLook() = m_before;
        m_changed();
    }
    const wxString& OpenAsText() const { return m_openAsText; }

private:
    wxTextCtrl* Input(const wxString& value)
    {
        auto* input = new wxTextCtrl(Surface(), wxID_ANY, value, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
        input->SetFont(UiFont(static_cast<HWND>(GetHandle())));
        input->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
            if (event.GetKeyCode() == WXK_ESCAPE)
                EndModal(wxID_CANCEL);
            else
                event.Skip();
        });
        return input;
    }

    wxColour& Colour() { return m_draft.*Fields()[m_field].colour; }

    void Pick(int field)
    {
        m_field = field;
        m_hsv = ToHsv(Colour(), m_hsv.h);
        ShowHex();
        Repaint();
    }

    void ShowHex()
    {
        m_filling = true;
        m_hex->ChangeValue(Colour().GetAsString(wxC2S_HTML_SYNTAX).Lower());
        m_filling = false;
    }

    /// One step back per gesture, not per mouse movement.
    void Remember(int field)
    {
        const wxLongLong now = wxGetLocalTimeMillis();
        if (field != m_lastField || now - m_lastEdit > 700)
            m_history.push_back(m_draft);
        if (m_history.size() > 100)
            m_history.erase(m_history.begin());
        m_lastField = field;
        m_lastEdit = now;
    }

    void Set(const wxColour& colour)
    {
        if (colour == Colour())
            return;
        Remember(m_field);
        Colour() = colour;
        Touch();
    }

    void Touch()
    {
        m_draft.dark = Contrast(m_draft.editor, *wxWHITE) > 4.5;
        if (!m_apply.IsRunning())
            m_apply.StartOnce(50);
        Repaint();
    }

    void Apply()
    {
        Library::Get().Put(m_draft);
        CurrentLook().theme = DraftId;
        CurrentLook().accent.clear();
        m_changed();
        for (wxTextCtrl* input : {m_name, m_author, m_hex}) {
            input->SetBackgroundColour(Current().editor);
            input->SetForegroundColour(Current().text);
            input->Refresh();
        }
        Repaint();
    }

    void Undo()
    {
        if (m_history.empty())
            return;
        const wxString name = m_draft.name, author = m_draft.author;
        m_draft = m_history.back();
        m_draft.name = name;
        m_draft.author = author;
        m_history.pop_back();
        m_lastField = -1;
        Pick(m_field);
        Touch();
    }

    void Save(bool asText)
    {
        if (m_draft.name.empty()) {
            m_name->SetFocus();
            return;
        }
        Theme theme = m_draft;
        theme.path = m_path;
        if (!m_path.empty())
            theme.id = m_before.theme;
        if (!Library::Get().Save(theme)) {
            wxMessageBox("The theme could not be written to\n" + Library::Get().UserFolder(), "Edit colours", wxOK | wxICON_ERROR, this);
            return;
        }
        CurrentLook().theme = theme.id;
        CurrentLook().accent.clear();
        m_saved = true;
        if (asText)
            m_openAsText = theme.path;
        EndModal(wxID_OK);
    }

    void OnKey(wxKeyEvent& event) override
    {
        const int count = Fields().size();
        if (event.GetKeyCode() == WXK_ESCAPE)
            EndModal(wxID_CANCEL);
        else if (event.GetKeyCode() == WXK_RETURN)
            Save(false);
        else if (event.GetKeyCode() == 'Z' && event.ControlDown())
            Undo();
        else if (event.GetKeyCode() == WXK_DOWN)
            Pick((m_field + 1) % count);
        else if (event.GetKeyCode() == WXK_UP)
            Pick((m_field + count - 1) % count);
        else
            event.Skip();
    }

    /// Below what is needed to read it comfortably?
    bool Weak(const Field& field, double& ratio) const
    {
        const Demand demand = DemandFor(field);
        if (!demand.ratio)
            return false;
        ratio = Contrast(m_draft.*field.colour, m_draft.*demand.paper);
        return ratio < demand.ratio - 0.05;
    }

    void Row(Canvas& canvas, int index, int x, int y, int width)
    {
        const Theme& t = Current();
        const Field& field = Fields()[index];
        const wxRect place(x, y, width, D(24));
        const bool on = index == m_field;
        const wxColour face = on ? t.selection : Hot() ? Mix(t.panel, t.text, 0.06) : t.panel;
        if (on || Hot())
            canvas.Box(ToRect(place), std::min(5, CurrentLook().Radius()), face);
        canvas.Box(RECT{x + D(7), y + D(5), x + D(27), y + D(19)}, std::min(3, CurrentLook().Radius()), m_draft.*field.colour, Mix(face, t.text, 0.3));
        canvas.Text(field.label, RECT{x + D(36), y, x + width - D(24), y + D(24)}, Font(), Readable(t.text, face), DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
        double ratio = 0;
        if (Weak(field, ratio))
            canvas.Icon("warning", RECT{x + width - D(24), y, x + width - D(4), y + D(24)}, D(14), t.yellow, t.yellow);
        Add(place, [this, index] { Pick(index); });
    }

    void Frame(Canvas& canvas, wxTextCtrl* input, const wxRect& place)
    {
        const Theme& t = Current();
        canvas.Box(ToRect(place), std::min(5, CurrentLook().Radius()), t.editor, input->HasFocus() ? t.accent : Mix(t.line, t.muted, 0.3));
        const int height = input->GetBestSize().y;
        const wxRect inner(place.x + D(9), place.y + (place.height - height) / 2, place.width - D(18), height);
        if (input->GetRect() != inner)
            input->SetSize(inner);
    }

    void Draw(Canvas& canvas, const wxSize& size) override
    {
        const Theme& t = Current();
        Header(canvas, size, m_draft.name.empty() ? wxString("Give it a name") : m_draft.name, "The window behind this one shows every change.");
        const int margin = D(26);
        Frame(canvas, m_name, wxRect(margin, D(84), D(206), D(30)));
        Frame(canvas, m_author, wxRect(margin + D(214), D(84), D(206), D(30)));

        const int top = D(126), column = D(206);
        int y[2] = {top, top};
        wxString group;
        for (size_t i = 0; i < Fields().size(); ++i) {
            const Field& field = Fields()[i];
            const int side = wxString(field.group) == "Window" ? 0 : 1;
            const int x = margin - D(7) + side * (column + D(8));
            if (group != field.group) {
                if (y[side] > top)
                    y[side] += D(10);
                group = field.group;
                canvas.Text(group, RECT{x + D(7), y[side], x + column, y[side] + D(22)}, Font(0.9, true), t.muted, DT_SINGLELINE | DT_VCENTER);
                y[side] += D(24);
            }
            Row(canvas, i, x, y[side], column);
            y[side] += D(25);
        }

        // The rest from two colours.
        const int offer = y[0] + D(12);
        canvas.Text("Short on time?", RECT{margin, offer, margin + column, offer + D(20)}, Font(1.0, true), t.text, DT_SINGLELINE | DT_VCENTER);
        canvas.Text("Set the code background and the accent, then let the others follow.", RECT{margin, offer + D(20), margin + column - D(12), offer + D(62)},
                    Font(0.9), t.muted, DT_WORDBREAK | DT_NOPREFIX);
        Button(canvas, wxRect(margin, offer + D(66), D(150), D(30)), "Fill in the rest", false, true, [this] {
            Remember(-2);
            Derive(m_draft);
            Pick(m_field);
            Touch();
        });

        // Picker.
        const int left = margin + 2 * column + D(26), wide = size.x - left - margin, tall = D(168);
        const Field& field = Fields()[m_field];
        canvas.Text(field.label, RECT{left, D(84), left + wide, D(114)}, Font(1.15, true), t.text, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        const wxRect area(left, top, wide, tall), hue(left, top + tall + D(12), wide, D(16));
        if (!m_shades.IsOk() || m_shadesHue != m_hsv.h || m_shades.GetSize() != area.GetSize()) {
            wxImage image(area.GetSize(), false);
            unsigned char* pixel = image.GetData();
            for (int row = 0; row < area.height; ++row)
                for (int col = 0; col < area.width; ++col) {
                    const wxColour c = FromHsv({m_hsv.h, col / (area.width - 1.0), 1 - row / (area.height - 1.0)});
                    *pixel++ = c.Red(); *pixel++ = c.Green(); *pixel++ = c.Blue();
                }
            m_shades = wxBitmap(image, 24);
            m_shadesHue = m_hsv.h;
        }
        canvas.Bitmap(m_shades, area.x, area.y);
        for (int col = 0; col < hue.width; ++col)
            canvas.Fill(RECT{hue.x + col, hue.y, hue.x + col + 1, hue.GetBottom() + 1}, FromHsv({col / static_cast<double>(hue.width), 0.85, 0.95}));
        const double px = area.x + m_hsv.s * (area.width - 1), py = area.y + (1 - m_hsv.v) * (area.height - 1);
        canvas.Ring(px, py, D(6), *wxBLACK, 3.4);
        canvas.Ring(px, py, D(6), *wxWHITE, 1.8);
        const int hx = hue.x + static_cast<int>(m_hsv.h * (hue.width - 1));
        canvas.Box(RECT{hx - D(4), hue.y - D(3), hx + D(4), hue.y + hue.height + D(3)}, 3, FromHsv({m_hsv.h, 0.85, 0.95}), *wxWHITE);
        canvas.Box(RECT{hx - D(5), hue.y - D(4), hx + D(5), hue.y + hue.height + D(4)}, 4, wxColour(), *wxBLACK);
        const auto part = [](int at, int from, int length) { return std::max(0.0, std::min(1.0, (at - from) / (length - 1.0))); };
        Add(area, {}, [this, area, part](const wxPoint& at) {
            m_hsv.s = part(at.x, area.x, area.width);
            m_hsv.v = 1 - part(at.y, area.y, area.height);
            Set(FromHsv(m_hsv));
            ShowHex();
        });
        Add(wxRect(hue.x, hue.y - D(4), hue.width, hue.height + D(8)), {}, [this, hue, part](const wxPoint& at) {
            m_hsv.h = std::min(0.9999, part(at.x, hue.x, hue.width));
            Set(FromHsv(m_hsv));
            ShowHex();
            Repaint();
        });

        int below = hue.GetBottom() + D(16);
        canvas.Box(RECT{left, below, left + D(44), below + D(30)}, std::min(5, CurrentLook().Radius()), Colour(), Mix(t.panel, t.text, 0.3));
        Frame(canvas, m_hex, wxRect(left + D(52), below, D(96), D(30)));
        // Dropper: Windows only reports the mouse outside our windows while a button is held.
        const wxRect dropper(left + D(156), below, wide - D(156), D(30));
        canvas.Box(ToRect(dropper), CurrentLook().Radius(), Hot() ? Mix(t.raised, t.text, 0.1) : t.raised, Mix(t.line, t.muted, 0.2));
        canvas.Icon("target", ToRect(dropper), D(17), t.text, t.accent);
        Add(dropper, {}, [this, dropper](const wxPoint& at) {
            if (dropper.Contains(at))
                return;
            const wxPoint screen = Surface()->ClientToScreen(at);
            const HDC dc = GetDC(nullptr);
            const COLORREF pixel = GetPixel(dc, screen.x, screen.y);
            ReleaseDC(nullptr, dc);
            if (pixel == CLR_INVALID)
                return;
            Set(wxColour(GetRValue(pixel), GetGValue(pixel), GetBValue(pixel)));
            m_hsv = ToHsv(Colour(), m_hsv.h);
            ShowHex();
        });
        below += D(38);
        canvas.Text("Drag the target onto any colour on your screen.", RECT{left, below, left + wide, below + D(34)}, Font(0.9), t.muted, DT_WORDBREAK);
        below += D(42);
        const Demand demand = DemandFor(field);
        if (demand.ratio) {
            double ratio = 0;
            const bool weak = Weak(field, ratio);
            canvas.Text(wxString::Format("Contrast %.1f on %s", ratio, demand.where), RECT{left, below, left + wide, below + D(20)}, Font(), t.text, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
            canvas.Text(weak ? wxString::Format("Hard to read. Aim for %.1f or more.", demand.ratio) : wxString("Easy to read."), RECT{left, below + D(20), left + wide, below + D(40)},
                        Font(), Readable(weak ? t.yellow : t.green, t.panel), DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
            if (weak)
                Button(canvas, wxRect(left, below + D(48), D(110), D(30)), "Fix it for me", false, true, [this, demand] {
                    Set(Readable(Colour(), m_draft.*demand.paper, demand.ratio));
                    Pick(m_field);
                });
        }

        const int bottom = size.y - D(48);
        const int next = Button(canvas, margin, bottom, "Undo", !m_history.empty(), [this] { Undo(); });
        Button(canvas, next, bottom, "Save and edit as text", !m_draft.name.empty(), [this] { Save(true); });
        Button(canvas, wxRect(size.x - margin - D(200), bottom, D(96), D(32)), "Cancel", false, true, [this] { EndModal(wxID_CANCEL); });
        Button(canvas, wxRect(size.x - margin - D(96), bottom, D(96), D(32)), "Save", true, !m_draft.name.empty(), [this] { Save(false); });
    }

    std::function<void()> m_changed;
    const Look m_before;
    Theme m_draft;
    wxString m_path, m_openAsText;   ///< The user's own file, if there is one already.
    std::vector<Theme> m_history;
    wxTextCtrl *m_name = nullptr, *m_author = nullptr, *m_hex = nullptr;
    wxTimer m_apply;
    wxBitmap m_shades;
    double m_shadesHue = -1;
    Hsv m_hsv;
    int m_field = 0, m_lastField = -1;
    wxLongLong m_lastEdit = 0;
    bool m_filling = false, m_saved = false;
};

} // namespace

wxString ShowMaker(const std::function<void()>& changed)
{
    Maker maker(Manager::Get()->GetAppFrame(), changed);
    maker.ShowModal();
    maker.Finish();
    return maker.OpenAsText();
}

} // namespace reforged
