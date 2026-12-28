#include "sdk.h"
#include "palette.h"
#include "art.h"
#include "native.h"
#include "glass.h"
#include "motion.h"
#include "paint.h"
#include <wx/timer.h>
#include <cmath>
#include <memory>
#include "shell.h"
#include "theme.h"
#include <wx/dcclient.h>
#include <wx/dialog.h>
#include <wx/filename.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/textctrl.h>
#include <algorithm>
#include <set>

namespace reforged {

namespace {

struct Entry {
    wxString title, detail, shortcut;
    std::string icon;
    std::function<void()> run;
    bool enabled = true;
    int bias = 0;   ///< Breaks ties: commands before files before themes.
};

/// Letters must appear in order; runs and word starts score higher. -1: no match.
int Score(const wxString& query, const wxString& text)
{
    if (query.empty())
        return 0;
    const wxString q = query.Lower(), t = text.Lower();
    const int exact = t.Find(q);
    if (exact != wxNOT_FOUND)
        return 1000 - exact + (exact == 0 || !wxIsalnum(t[exact - 1]) ? 300 : 0) - static_cast<int>(t.length());
    int score = 0, last = -2;
    size_t at = 0;
    for (size_t i = 0; i < q.length(); ++i) {
        if (q[i] == ' ')
            continue;
        while (at < t.length() && t[at] != q[i])
            ++at;
        if (at == t.length())
            return -1;
        score += static_cast<int>(at) == last + 1 ? 12 : at == 0 || !wxIsalnum(t[at - 1]) ? 10 : 1;
        last = static_cast<int>(at++);
    }
    return score - static_cast<int>(t.length()) / 8;
}

void CollectMenu(const wxMenu* menu, const wxString& path, std::vector<Entry>& entries)
{
    for (const wxMenuItem* item : menu->GetMenuItems()) {
        if (item->IsSeparator())
            continue;
        const wxString label = item->GetItemLabelText();
        if (item->IsSubMenu()) {
            CollectMenu(item->GetSubMenu(), path + " > " + label, entries);
            continue;
        }
        Entry entry;
        entry.title = label;
        entry.detail = path;
        item->GetItemLabel().BeforeFirst('\t', &entry.shortcut);
        const int id = item->GetId();
        entry.icon = IconForCommand(id);
        if (entry.icon.empty())
            entry.icon = "command";
        entry.enabled = item->IsEnabled();
        entry.run = [id] { RunCommand(id); };
        entry.bias = 60;
        entries.push_back(entry);
    }
}

std::vector<Entry> Collect(const std::function<void(const wxString&)>& pickTheme)
{
    std::vector<Entry> entries;
    if (const wxMenuBar* bar = Manager::Get()->GetAppFrame()->GetMenuBar())
        for (size_t i = 0; i < bar->GetMenuCount(); ++i)
            CollectMenu(bar->GetMenu(i), bar->GetMenuLabelText(i), entries);

    std::set<wxString> seen;
    const auto addFile = [&](const wxString& path, const wxString& where) {
        if (!seen.insert(path.Lower()).second)
            return;
        Entry entry;
        entry.title = wxFileName(path).GetFullName();
        entry.detail = where;
        entry.icon = IconForFile(entry.title);
        entry.run = [path] { Manager::Get()->GetEditorManager()->Open(path); };
        entry.bias = 30;
        entries.push_back(entry);
    };
    EditorManager* editors = Manager::Get()->GetEditorManager();
    for (int i = 0; i < editors->GetEditorsCount(); ++i)
        if (const cbEditor* editor = editors->GetBuiltinEditor(i))
            addFile(editor->GetFilename(), "Open file");
    if (const ProjectsArray* projects = Manager::Get()->GetProjectManager()->GetProjects())
        for (size_t p = 0; p < projects->GetCount(); ++p)
            for (const ProjectFile* file : projects->Item(p)->GetFilesList())
                addFile(file->file.GetFullPath(), projects->Item(p)->GetTitle());

    for (const Theme& theme : Library::Get().Themes()) {
        Entry entry;
        entry.title = "Theme: " + theme.name;
        entry.detail = theme.tagline;
        entry.icon = "palette";
        const wxString id = theme.id;
        entry.run = [pickTheme, id] { pickTheme(id); };
        entries.push_back(entry);
    }
    return entries;
}

class Palette;
Palette* g_palette = nullptr;

class Palette : public wxDialog {
public:
    Palette(wxWindow* parent, const std::function<void(const wxString&)>& pickTheme)
        : wxDialog(parent, wxID_ANY, "Command palette", wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxCLIP_CHILDREN),
          m_all(Collect(pickTheme))
    {
        const HWND window = static_cast<HWND>(GetHandle());
        SetBackgroundColour(Paper());
        m_rowHeight = Dip(window, 40);
        m_header = Dip(window, 52);
        const int width = std::min(Dip(window, 620), parent->GetClientSize().x - Dip(window, 40));
        SetClientSize(width, m_header + Rows * m_rowHeight + Dip(window, 8));

        m_input = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxTE_PROCESS_ENTER);
        m_input->SetFont(UiFont(window, 1.25));
        m_input->SetBackgroundColour(Paper());
        m_input->SetForegroundColour(Current().text);
        const int inputHeight = m_input->GetBestSize().y;
        m_input->SetSize(Dip(window, 50), (m_header - inputHeight) / 2, width - Dip(window, 66), inputHeight);

        m_list = new wxWindow(this, wxID_ANY, wxPoint(1, m_header), wxSize(width - 2, Rows * m_rowHeight + Dip(window, 7)), wxBORDER_NONE);
        m_list->SetBackgroundStyle(wxBG_STYLE_PAINT);
        m_list->Bind(wxEVT_PAINT, &Palette::OnPaintList, this);
        m_list->Bind(wxEVT_MOTION, [this](wxMouseEvent& event) { Select(m_top + event.GetY() / m_rowHeight, false); });
        m_list->Bind(wxEVT_LEFT_UP, [this](wxMouseEvent&) { Run(); });
        m_list->Bind(wxEVT_MOUSEWHEEL, &Palette::OnWheel, this);
        m_input->Bind(wxEVT_MOUSEWHEEL, &Palette::OnWheel, this);
        m_input->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { Filter(); });
        m_input->Bind(wxEVT_KEY_DOWN, &Palette::OnKey, this);
        Bind(wxEVT_PAINT, &Palette::OnPaint, this);
        Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& event) {
            if (!event.GetActive() && !m_closing)
                CallAfter([this] { Dismiss(); });
            event.Skip();
        });

        m_clock.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { m_list->Refresh(); });
        const wxPoint at = parent->ClientToScreen(wxPoint((parent->GetClientSize().x - width) / 2, Dip(window, 52)));
        SetPosition(at);
        Filter();
        g_palette = this;
    }

    ~Palette() override { g_palette = nullptr; }

    /// Takes the picture behind the palette; call this just before it is shown.
    void Prepare()
    {
        const HWND window = static_cast<HWND>(GetHandle());
        RECT area;
        GetWindowRect(window, &area);
        if (CurrentLook().glass)
            m_glass.reset(Glass::BehindWindow(area, Paper(), CurrentLook().Radius() ? CurrentLook().Radius() + Dip(window, 4) : 0, window));
        Appear(window);
    }

    void Dismiss()
    {
        if (m_closing)
            return;
        m_closing = true;
        Hide();
        Destroy();
    }

    void FocusInput() { m_input->SetFocus(); }

private:
    static constexpr int Rows = 9;
    static wxColour Paper() { return Mix(Current().panel, Current().raised, 0.4); }

    void Filter()
    {
        const wxString query = m_input->GetValue().Trim().Trim(false);
        std::vector<std::pair<int, size_t>> ranked;
        for (size_t i = 0; i < m_all.size(); ++i) {
            int score = Score(query, m_all[i].title);
            if (score < 0)
                score = Score(query, m_all[i].detail + " " + m_all[i].title) - 200;
            if (score > -200)
                ranked.push_back({-(score + m_all[i].bias + (m_all[i].enabled ? 0 : -400)), i});
        }
        std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        m_shown.clear();
        for (const auto& entry : ranked)
            m_shown.push_back(entry.second);
        m_top = 0;
        m_selected = 0;
        m_list->Refresh();
    }

    void Select(int index, bool scroll = true)
    {
        if (m_shown.empty())
            return;
        index = std::max(0, std::min<int>(index, m_shown.size() - 1));
        if (scroll) {
            if (index < m_top)
                m_top = index;
            else if (index >= m_top + Rows)
                m_top = index - Rows + 1;
        }
        if (index != m_selected || scroll) {
            m_selected = index;
            m_list->Refresh();
        }
    }

    void Run()
    {
        if (m_selected >= static_cast<int>(m_shown.size()) || !m_all[m_shown[m_selected]].enabled)
            return;
        const std::function<void()> run = m_all[m_shown[m_selected]].run;
        Dismiss();
        Manager::Get()->GetAppFrame()->CallAfter([run] { run(); });
    }

    void OnKey(wxKeyEvent& event)
    {
        switch (event.GetKeyCode()) {
            case WXK_ESCAPE:       Dismiss(); break;
            case WXK_RETURN:
            case WXK_NUMPAD_ENTER: Run(); break;
            case WXK_DOWN:         Select(m_selected + 1); break;
            case WXK_UP:           Select(m_selected - 1); break;
            case WXK_PAGEDOWN:     Select(m_selected + Rows); break;
            case WXK_PAGEUP:       Select(m_selected - Rows); break;
            default:               event.Skip();
        }
    }

    void OnWheel(wxMouseEvent& event)
    {
        const int last = std::max<int>(0, static_cast<int>(m_shown.size()) - Rows);
        m_top = std::max(0, std::min(last, m_top - (event.GetWheelRotation() > 0 ? 3 : -3)));
        m_list->Refresh();
    }

    void OnPaint(wxPaintEvent&)
    {
        wxPaintDC paint(this);
        const Theme& t = Current();
        const HWND window = static_cast<HWND>(GetHandle());
        const wxRect area(GetClientSize());
        Canvas canvas(paint, area, Paper());
        if (m_glass) {
            canvas.Backdrop(m_glass->Dc(), 0, 0);
            const wxRect field = m_input->GetRect().Inflate(Dip(window, 7), Dip(window, 4));   // text boxes cannot be clear
            canvas.Box(ToRect(field), CurrentLook().Radius(), Paper());
        } else {
            canvas.Box(ToRect(area), 0, wxColour(), t.line);
        }
        canvas.Icon("find", RECT{Dip(window, 14), 0, Dip(window, 42), m_header}, Dip(window, 19), t.muted, t.accent);
        canvas.Fill(RECT{1, m_header - 1, area.width - 1, m_header}, m_glass ? Mix(Paper(), t.text, 0.2) : t.line);
    }

    void OnPaintList(wxPaintEvent&)
    {
        wxPaintDC paint(m_list);
        const Theme& t = Current();
        const HWND window = static_cast<HWND>(GetHandle());
        const wxRect area(m_list->GetClientSize());
        Canvas canvas(paint, area, Paper());
        if (m_glass)
            canvas.Backdrop(m_glass->Dc(), -m_list->GetPosition().x, -m_list->GetPosition().y);
        if (m_shown.empty()) {
            canvas.Text("Nothing matches. Try part of a command or file name.", RECT{Dip(window, 18), 0, area.width, m_rowHeight + Dip(window, 8)},
                        FontOf(UiFont(window)), t.muted, DT_SINGLELINE | DT_VCENTER);
            return;
        }
        const int margin = Dip(window, 5), offset = Dip(window, 4);
        m_mark.Go((m_selected - m_top) * m_rowHeight + offset);
        const int mark = static_cast<int>(std::lround(m_mark.Value()));
        canvas.Box(RECT{margin, mark, area.width - margin, mark + m_rowHeight}, CurrentLook().Radius(), t.selection, wxColour(), m_glass ? 205 : 255);
        if (m_mark.Moving())
            m_clock.StartOnce(12);
        for (int row = 0; row < Rows && m_top + row < static_cast<int>(m_shown.size()); ++row) {
            const int index = m_top + row;
            const Entry& entry = m_all[m_shown[index]];
            const int y = row * m_rowHeight + Dip(window, 4);
            const RECT line{Dip(window, 5), y, area.width - Dip(window, 5), y + m_rowHeight};
            const bool selected = index == m_selected;
            const wxColour face = selected ? t.selection : Paper();
            const wxColour ink = entry.enabled ? t.text : t.muted;
            canvas.Icon(entry.icon, RECT{line.left + Dip(window, 8), y, line.left + Dip(window, 34), line.bottom}, Dip(window, 17), ink, entry.enabled ? t.accent : ink);
            const HFONT font = FontOf(UiFont(window)), small = FontOf(UiFont(window, 0.9));
            int right = line.right - Dip(window, 12);
            if (!entry.shortcut.empty()) {
                const int wide = Canvas::Measure(canvas.Dc(), entry.shortcut, small).cx + Dip(window, 14);
                const RECT key{right - wide, y + Dip(window, 9), right, line.bottom - Dip(window, 9)};
                canvas.Box(key, std::min(4, CurrentLook().Radius()), Mix(face, t.text, 0.09));
                canvas.Text(entry.shortcut, key, small, Mix(t.muted, t.text, 0.3), DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
                right -= wide + Dip(window, 10);
            }
            const int left = line.left + Dip(window, 42);
            const int title = std::min<int>(Canvas::Measure(canvas.Dc(), entry.title, font).cx, right - left);
            canvas.Text(entry.title, RECT{left, y, left + title + 2, line.bottom}, font, ink, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
            canvas.Text(entry.detail, RECT{left + title + Dip(window, 12), y, right, line.bottom}, small, Mix(t.muted, face, selected ? 0.0 : 0.1),
                        DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    }

    std::vector<Entry> m_all;
    std::vector<size_t> m_shown;
    wxTextCtrl* m_input;
    wxWindow* m_list;
    std::unique_ptr<Glass> m_glass;
    Tween m_mark;
    wxTimer m_clock;
    int m_rowHeight = 0, m_header = 0, m_top = 0, m_selected = 0;
    bool m_closing = false;
};

} // namespace

void ShowPalette(const std::function<void(const wxString&)>& pickTheme)
{
    if (g_palette) {
        g_palette->Dismiss();
        return;
    }
    auto* palette = new Palette(Manager::Get()->GetAppFrame(), pickTheme);
    palette->Prepare();
    palette->Show();
    palette->FocusInput();
}

} // namespace reforged
