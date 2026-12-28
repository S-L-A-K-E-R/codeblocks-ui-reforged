#include "sdk.h"
#include "studio.h"
#include "native.h"
#include "paint.h"
#include "theme.h"
#include <wx/dcclient.h>
#include <wx/dialog.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/sizer.h>
#include <wx/utils.h>
#include <algorithm>

namespace reforged {

namespace {

class Studio : public wxDialog {
public:
    Studio(wxWindow* parent, const std::function<void()>& changed)
        : wxDialog(parent, wxID_ANY, "Theme studio", wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxCLIP_CHILDREN), m_changed(changed)
    {
        const HWND window = static_cast<HWND>(GetHandle());
        m_canvas = new wxWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxWANTS_CHARS);
        m_canvas->SetBackgroundStyle(wxBG_STYLE_PAINT);
        m_canvas->Bind(wxEVT_PAINT, &Studio::OnPaint, this);
        m_canvas->Bind(wxEVT_MOTION, [this](wxMouseEvent& event) { SetHot(HitTest(event.GetPosition())); });
        m_canvas->Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { SetHot(-1); });
        m_canvas->Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
            m_canvas->SetFocus();
            const int index = HitTest(event.GetPosition());
            if (index >= 0) {
                std::function<void()>(m_items[index].run)();
            } else if (event.GetY() < D(84)) {
                // No title bar of its own: the heading is the handle.
                ReleaseCapture();
                SendMessageW(static_cast<HWND>(GetHandle()), WM_NCLBUTTONDOWN, HTCAPTION, 0);
            }
        });
        m_canvas->Bind(wxEVT_KEY_DOWN, &Studio::OnKey, this);
        m_canvas->Bind(wxEVT_MOUSEWHEEL, [this](wxMouseEvent& event) { Scroll(event.GetWheelRotation() > 0 ? -1 : 1); });
        const int themes = Library::Get().Themes().size();
        m_visibleRows = std::min(3, (themes + 3) / 4);
        SetClientSize(Dip(window, 800), Dip(window, 104 + 122 * m_visibleRows + 236));
        m_canvas->SetSize(GetClientSize());
        Bind(wxEVT_SIZE, [this](wxSizeEvent& event) { m_canvas->SetSize(GetClientSize()); event.Skip(); });
        CentreOnParent();
        m_canvas->SetFocus();
    }

private:
    struct Item { wxRect place; std::function<void()> run; };

    int D(int value) const { return Dip(static_cast<HWND>(GetHandle()), value); }

    void Change(const std::function<void(Look&)>& edit)
    {
        edit(CurrentLook());
        m_changed();
        SetBackgroundColour(Current().panel);
        m_canvas->Refresh();
    }

    void Scroll(int rows)
    {
        const int total = (static_cast<int>(Library::Get().Themes().size()) + 3) / 4;
        m_firstRow = std::max(0, std::min(total - m_visibleRows, m_firstRow + rows));
        m_canvas->Refresh();
    }

    void OnKey(wxKeyEvent& event)
    {
        const auto& themes = Library::Get().Themes();
        int index = 0;
        for (size_t i = 0; i < themes.size(); ++i)
            if (themes[i].id == Current().id)
                index = i;
        switch (event.GetKeyCode()) {
            case WXK_LEFT:  --index; break;
            case WXK_RIGHT: ++index; break;
            case WXK_UP:    index -= 4; break;
            case WXK_DOWN:  index += 4; break;
            case WXK_ESCAPE:
            case WXK_RETURN: EndModal(wxID_OK); return;
            default: event.Skip(); return;
        }
        if (index < 0 || index >= static_cast<int>(themes.size()))
            return;
        const wxString id = themes[index].id;
        if (index / 4 < m_firstRow || index / 4 >= m_firstRow + m_visibleRows)
            Scroll(index / 4 < m_firstRow ? -1 : 1);
        Change([id](Look& look) { look.theme = id; look.accent.clear(); });
    }

    bool Hot() const { return static_cast<int>(m_items.size()) == m_hot; }
    void Add(const wxRect& place, std::function<void()> run) { m_items.push_back({place, std::move(run)}); }

    /// A miniature of the window as the theme would draw it.
    void Card(Canvas& canvas, const Theme& theme, const wxRect& place)
    {
        const Theme& t = Current();
        const bool active = theme.id == t.id, hot = Hot();
        const int radius = CurrentLook().Radius();
        const wxRect preview(place.x, place.y, place.width, place.height - D(26));
        const RECT p = ToRect(preview);
        canvas.Box(p, radius, theme.editor, Mix(t.line, t.muted, 0.3));
        const RECT inner = Inset(p, 1, 1);
        const int bar = D(13), rail = D(13), side = D(38);
        canvas.Box(RECT{inner.left, inner.top, inner.right, inner.top + bar}, std::max(0, radius - 1), theme.chrome);
        canvas.Fill(RECT{inner.left, inner.top + bar / 2, inner.right, inner.top + bar}, theme.chrome);
        canvas.Fill(RECT{inner.left, inner.top + bar, inner.left + rail, inner.bottom - D(3)}, theme.chrome);
        canvas.Fill(RECT{inner.left + rail, inner.top + bar, inner.left + rail + side, inner.bottom - D(3)}, theme.panel);
        for (int i = 0; i < 3; ++i) {
            const int y = inner.top + bar + D(7) + i * D(11);
            canvas.Dot(inner.left + rail / 2.0, y + D(2), D(2) + 0.5, i ? theme.ChromeMuted() : theme.ChromeAccent());
            canvas.Box(RECT{inner.left + rail + D(6), y, inner.left + rail + D(i == 1 ? 32 : 26), y + D(3)}, 1, i == 1 ? theme.text : theme.muted);
        }
        const wxColour* const lines[4][3] = {{&theme.preprocessor, &theme.string, nullptr}, {&theme.keyword, &theme.function, &theme.op},
                                             {&theme.type, &theme.text, &theme.number}, {&theme.comment, nullptr, nullptr}};
        const int widths[4][3] = {{22, 30, 0}, {14, 26, 8}, {18, 24, 12}, {52, 0, 0}};
        for (int row = 0; row < 4; ++row) {
            int x = inner.left + rail + side + D(row == 0 || row == 1 ? 9 : 17);
            const int y = inner.top + bar + D(9) + row * D(12);
            for (int part = 0; part < 3 && lines[row][part]; ++part) {
                canvas.Box(RECT{x, y, x + D(widths[row][part]), y + D(4)}, 1.5, *lines[row][part]);
                x += D(widths[row][part] + 5);
            }
        }
        canvas.Fill(RECT{inner.left + rail + side, inner.top + bar, inner.left + rail + side + D(26), inner.top + bar + std::max(1, D(2))}, theme.accent);
        if (active)
            canvas.Box(Inset(p, -D(3), -D(3)), radius + 3, wxColour(), t.accent);
        else if (hot)
            canvas.Box(Inset(p, -D(3), -D(3)), radius + 3, wxColour(), t.muted);
        canvas.Text(theme.name, RECT{p.left + D(2), p.bottom + D(6), p.right, p.bottom + D(26)}, FontOf(UiFont(static_cast<HWND>(GetHandle()), 1.0, active)),
                    active ? t.text : t.muted, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        const wxString id = theme.id;
        Add(place, [this, id] { Change([id](Look& look) { look.theme = id; look.accent.clear(); }); });
    }

    int Segments(Canvas& canvas, int x, int y, const std::vector<wxString>& labels, int active, const std::function<void(int)>& pick)
    {
        const Theme& t = Current();
        const HFONT font = FontOf(UiFont(static_cast<HWND>(GetHandle())));
        int width = 0;
        std::vector<int> widths;
        for (const wxString& label : labels) {
            widths.push_back(Canvas::Measure(canvas.Dc(), label, font).cx + D(24));
            width += widths.back();
        }
        const int radius = CurrentLook().Radius();
        canvas.Box(RECT{x, y, x + width + D(4), y + D(30)}, radius, t.editor, t.line);
        int at = x + D(2);
        for (size_t i = 0; i < labels.size(); ++i) {
            const wxRect cell(at, y + D(2), widths[i], D(26));
            const bool on = static_cast<int>(i) == active;
            if (on || Hot())
                canvas.Box(ToRect(cell), std::max(0, radius - 2), on ? t.accent : Mix(t.editor, t.text, 0.07));
            canvas.Text(labels[i], ToRect(cell), font, on ? t.onAccent : t.text, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
            Add(cell, [pick, i] { pick(static_cast<int>(i)); });
            at += widths[i];
        }
        return x + width + D(4);
    }

    void Switch(Canvas& canvas, int x, int y, int width, const wxString& label, const wxString& detail, bool on, const std::function<void(Look&)>& toggle)
    {
        const Theme& t = Current();
        const HWND window = static_cast<HWND>(GetHandle());
        const wxRect place(x, y, width, D(42));
        if (Hot())
            canvas.Box(ToRect(place), CurrentLook().Radius(), Mix(t.panel, t.text, 0.05));
        const int w = D(34), h = D(18), left = x + D(8), top = y + D(12);
        const double round = CurrentLook().corners == Look::Sharp ? 0 : h / 2.0;
        canvas.Box(RECT{left, top, left + w, top + h}, round, on ? t.accent : t.editor, on ? t.accent : Mix(t.line, t.muted, 0.5));
        const double knob = on ? left + w - h / 2.0 : left + h / 2.0;
        if (CurrentLook().corners == Look::Sharp)
            canvas.Fill(RECT{int(knob) - D(5), top + D(4), int(knob) + D(5), top + h - D(4)}, on ? t.onAccent : t.muted);
        else
            canvas.Dot(knob, top + h / 2.0, D(6), on ? t.onAccent : t.muted);
        canvas.Text(label, RECT{left + w + D(12), y + D(4), x + width, y + D(23)}, FontOf(UiFont(window)), t.text, DT_SINGLELINE | DT_VCENTER);
        canvas.Text(detail, RECT{left + w + D(12), y + D(22), x + width - D(4), y + D(40)}, FontOf(UiFont(window, 0.88)), t.muted, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        Add(place, [this, toggle] { Change(toggle); });
    }

    void Button(Canvas& canvas, const wxRect& place, const wxString& label, bool primary, std::function<void()> run)
    {
        const Theme& t = Current();
        wxColour face = primary ? t.accent : t.raised;
        if (Hot())
            face = Mix(face, t.text, 0.1);
        canvas.Box(ToRect(place), CurrentLook().Radius(), face, primary ? face : Mix(t.line, t.muted, 0.2));
        canvas.Text(label, ToRect(place), FontOf(UiFont(static_cast<HWND>(GetHandle()))), primary ? Readable(t.onAccent, face) : t.text, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        Add(place, std::move(run));
    }

    void OnPaint(wxPaintEvent&)
    {
        wxPaintDC paint(m_canvas);
        const Theme& t = Current();
        const HWND window = static_cast<HWND>(GetHandle());
        const wxRect area(m_canvas->GetClientSize());
        Canvas canvas(paint, area, t.panel);
        m_items.clear();
        const auto& themes = Library::Get().Themes();
        const wxColour edge = Mix(t.line, t.muted, 0.3);
        canvas.Fill(RECT{0, 0, area.width, 1}, edge);
        canvas.Fill(RECT{0, area.height - 1, area.width, area.height}, edge);
        canvas.Fill(RECT{0, 0, 1, area.height}, edge);
        canvas.Fill(RECT{area.width - 1, 0, area.width, area.height}, edge);
        const int margin = D(26);
        const wxRect close(area.width - D(48), D(14), D(30), D(30));
        if (Hot())
            canvas.Box(ToRect(close), CurrentLook().Radius(), Mix(t.panel, t.text, 0.1));
        canvas.Icon("close", ToRect(close), D(16), Hot() ? t.text : t.muted, t.accent);
        Add(close, [this] { EndModal(wxID_OK); });
        canvas.Text(t.name, RECT{margin, D(18), area.width, D(52)}, FontOf(UiFont(window, 1.9, true)), t.text, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        canvas.Text(t.tagline, RECT{margin, D(52), area.width - margin, D(74)}, FontOf(UiFont(window, 1.05)), t.muted, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

        const int gap = D(18), card = (area.width - 2 * margin - 3 * gap) / 4, tall = D(108);
        int y = D(92);
        for (size_t i = m_firstRow * 4; i < themes.size() && i < static_cast<size_t>((m_firstRow + m_visibleRows) * 4); ++i) {
            const int column = i % 4, row = i / 4 - m_firstRow;
            Card(canvas, themes[i], wxRect(margin + column * (card + gap), y + row * D(122), card, tall));
        }
        y += m_visibleRows * D(122) + D(10);
        canvas.Fill(RECT{margin, y, area.width - margin, y + 1}, t.line);
        y += D(16);

        const HFONT font = FontOf(UiFont(window));
        // Accent: the theme's own, or any other theme's.
        canvas.Text("Accent", RECT{margin, y, margin + D(60), y + D(30)}, font, t.muted, DT_SINGLELINE | DT_VCENTER);
        int x = margin + D(62);
        std::vector<wxString> accents = {""};
        if (const Theme* own = Library::Get().Find(CurrentLook().theme))
            for (const wxColour& colour : {own->red, own->yellow, own->green, own->blue, own->keyword, own->type, own->preprocessor})
                if (const wxString value = colour.GetAsString(wxC2S_HTML_SYNTAX);
                    colour != own->accent && std::find(accents.begin(), accents.end(), value) == accents.end())
                    accents.push_back(value);
        for (const wxString& accent : accents) {
            const Theme* own = Library::Get().Find(CurrentLook().theme);
            const wxColour colour = accent.empty() && own ? own->accent : wxColour(accent);
            const wxRect cell(x, y + D(3), D(24), D(24));
            const double cx = x + D(12), cy = y + D(15);
            canvas.Dot(cx, cy, D(8), colour);
            if (accent == CurrentLook().accent || Hot())
                canvas.Ring(cx, cy, D(11), accent == CurrentLook().accent ? t.text : t.line, 1.6);
            Add(cell, [this, accent] { Change([accent](Look& look) { look.accent = accent; }); });
            x += D(28);
        }
        x += D(22);
        canvas.Text("Corners", RECT{x, y, x + D(60), y + D(30)}, font, t.muted, DT_SINGLELINE | DT_VCENTER);
        x = Segments(canvas, x + D(58), y, {"Sharp", "Soft", "Round"}, CurrentLook().corners, [this](int i) { Change([i](Look& look) { look.corners = i; }); });
        x += D(22);
        Segments(canvas, x, y, {"Roomy", "Compact"}, CurrentLook().compact, [this](int i) { Change([i](Look& look) { look.compact = i == 1; }); });

        y += D(44);
        const int half = (area.width - 2 * margin - gap) / 2, second = margin + half + gap;
        const Look& look = CurrentLook();
        Switch(canvas, margin - D(8), y, half, "Modern layout", "Top bar, activity rail and welcome page", look.shell, [](Look& l) { l.shell = !l.shell; });
        Switch(canvas, second - D(8), y, half, "Merge the title bar", "More room for code; needs the modern layout", look.titleBar, [](Look& l) { l.titleBar = !l.titleBar; });
        y += D(46);
        Switch(canvas, margin - D(8), y, half, "Colour source code", "Off: keep your own syntax colours", look.editorColours, [](Look& l) { l.editorColours = !l.editorColours; });
        Switch(canvas, second - D(8), y, half, "Slim scroll bars", "With marks for errors, breakpoints and edits", look.scrollBars, [](Look& l) { l.scrollBars = !l.scrollBars; });

        const int bottom = area.height - D(48);
        Button(canvas, wxRect(margin, bottom, D(150), D(32)), "Make my own theme", false, [this] { Duplicate(); });
        Button(canvas, wxRect(margin + D(160), bottom, D(130), D(32)), "Reload themes", false, [this] { Library::Get().Load(); Change([](Look&) {}); });
        Button(canvas, wxRect(area.width - margin - D(96), bottom, D(96), D(32)), "Done", true, [this] { EndModal(wxID_OK); });
    }

    /// Writes a copy of the current theme to the user's folder and opens it in the editor.
    void Duplicate()
    {
        const Theme& t = Current();
        const wxString folder = Library::Get().UserFolder();
        wxFileName::Mkdir(folder, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
        wxString path;
        int number = 1;
        do
            path = wxString::Format("%s\\my-theme-%d.theme", folder, number++);
        while (wxFileExists(path));
        const auto hex = [](const wxColour& c) { return c.GetAsString(wxC2S_HTML_SYNTAX); };
        wxString text;
        text << "# My theme, based on " << t.name << ".\n# Save this file, then choose Reload themes in the theme studio.\n\n[theme]\n"
             << "name    = My theme " << (number - 1) << "\nauthor  = " << wxGetUserName() << "\ntagline = Based on " << t.name << "\nkind    = " << (t.dark ? "dark" : "light")
             << "\n\n# Window, from the outside in\n[ui]\nchrome     = " << hex(t.chrome) << "\npanel      = " << hex(t.panel) << "\neditor     = " << hex(t.editor)
             << "\nraised     = " << hex(t.raised) << "\nline       = " << hex(t.line) << "\ntext       = " << hex(t.text) << "\nmuted      = " << hex(t.muted)
             << "\naccent     = " << hex(t.accent) << "\non_accent  = " << hex(t.onAccent) << "\nselection  = " << hex(t.selection)
             << "\n\n# Errors, success, warnings, information\n[signals]\nred        = " << hex(t.red) << "\ngreen      = " << hex(t.green) << "\nyellow     = " << hex(t.yellow) << "\nblue       = " << hex(t.blue)
             << "\n\n[syntax]\ncomment      = " << hex(t.comment) << "\ndoc          = " << hex(t.doc) << "\nkeyword      = " << hex(t.keyword) << "\ntype         = " << hex(t.type)
             << "\nstring       = " << hex(t.string) << "\ncharacter    = " << hex(t.character) << "\nnumber       = " << hex(t.number)
             << "\npreprocessor = " << hex(t.preprocessor) << "\noperator     = " << hex(t.op) << "\nfunction     = " << hex(t.function) << "\n";
        wxFFile file(path, "w");
        if (file.IsOpened() && file.Write(text)) {
            file.Close();
            Library::Get().Load();
            const wxString id = wxFileName(path).GetName();
            Change([id](Look& look) { look.theme = id; look.accent.clear(); });
            EndModal(wxID_OK);
            Manager::Get()->GetAppFrame()->CallAfter([path] { Manager::Get()->GetEditorManager()->Open(path); });
        } else {
            wxMessageBox("The theme file could not be written to\n" + folder, "Theme studio", wxOK | wxICON_ERROR, this);
        }
    }

    int HitTest(const wxPoint& at) const
    {
        for (size_t i = 0; i < m_items.size(); ++i)
            if (m_items[i].place.Contains(at))
                return static_cast<int>(i);
        return -1;
    }

    void SetHot(int index)
    {
        if (index != m_hot) {
            m_hot = index;
            m_canvas->Refresh();
        }
    }

    std::function<void()> m_changed;
    wxWindow* m_canvas;
    std::vector<Item> m_items;
    int m_hot = -1, m_firstRow = 0, m_visibleRows = 2;
};

} // namespace

void ShowStudio(const std::function<void()>& changed)
{
    Studio studio(Manager::Get()->GetAppFrame(), changed);
    studio.ShowModal();
}

} // namespace reforged
