#include "sdk.h"
#include "studio.h"
#include "board.h"
#include "gallery.h"
#include "glass.h"
#include "maker.h"
#include "native.h"
#include <wx/choicdlg.h>
#include <wx/clipbrd.h>
#include <wx/dataobj.h>
#include <wx/dnd.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/fontenum.h>
#include <wx/utils.h>
#include <algorithm>
#include <cmath>

namespace reforged {

namespace {

constexpr int Columns = 4, Rows = 3;

class Studio : public Board {
public:
    enum Tab { Themes, Appearance, Effects, Community };
    enum { EditColours = wxID_HIGHEST + 1 };

    Studio(wxWindow* parent, const std::function<void()>& changed) : Board(parent, "Theme studio", wxSize(800, 588)), m_changed(changed)
    {
        struct Files : wxFileDropTarget {
            explicit Files(Studio* studio) : m_studio(studio) {}
            bool OnDropFiles(wxCoord, wxCoord, const wxArrayString& files) override
            {
                Studio* studio = m_studio;
                studio->CallAfter([studio, files] { studio->Take(files); });
                return true;
            }
            Studio* m_studio;
        };
        Surface()->SetDropTarget(new Files(this));
        m_demo.Jump(1);
        Appear(static_cast<HWND>(GetHandle()));
        Show(Reveal(CurrentLook().theme));
    }

    ~Studio() override
    {
        Gallery::Get().Forget();
        EndTrial();
    }

private:
    void Change(const std::function<void(Look&)>& edit)
    {
        edit(CurrentLook());
        m_changed();
        SetBackgroundColour(Current().panel);
        Repaint();
    }

    const std::vector<Theme>& Shown() const { return m_tab == Community ? Gallery::Get().Themes() : Library::Get().Themes(); }
    int Total() const { return (static_cast<int>(Shown().size()) + Columns - 1) / Columns; }
    void Show(int firstRow)
    {
        m_firstRow = std::max(0, std::min(Total() - Rows, firstRow));
        Repaint();
    }
    void OnWheel(int rows) override { Show(m_firstRow + rows); }

    /// The first row to show so that a theme is in view.
    int Reveal(const wxString& id) const
    {
        const auto& themes = Shown();
        const auto at = std::find_if(themes.begin(), themes.end(), [&](const Theme& theme) { return theme.id == id; });
        const int row = at == themes.end() ? 0 : static_cast<int>(at - themes.begin()) / Columns;
        return row < m_firstRow ? row : row >= m_firstRow + Rows ? row - Rows + 1 : m_firstRow;
    }

    void Open(Tab tab)
    {
        if (tab == m_tab)
            return;
        EndTrial();
        m_tab = tab;
        if (tab == Effects)
            m_demo.Play(0, 1);
        m_firstRow = 0;
        if (tab == Themes)
            m_firstRow = Reveal(CurrentLook().theme);
        if (tab == Community && Gallery::Get().Status() != Gallery::Ready)
            Fetch();
        Repaint();
    }

    void Fetch()
    {
        Gallery::Get().Load([this] { Repaint(); });
        Repaint();
    }

    void Pick(const Theme& theme)
    {
        if (m_tab == Community) {
            // Try it on; it is only kept when the user adds it.
            if (!m_trial) {
                m_trial = true;
                m_before = CurrentLook();
            }
            Library::Get().Put(theme);
        }
        const wxString id = theme.id;
        Change([id](Look& look) { look.theme = id; look.accent.clear(); });
    }

    void EndTrial()
    {
        if (!m_trial)
            return;
        m_trial = false;
        CurrentLook() = m_before;
        Library::Get().Load();
        m_changed();
    }

    void Keep()
    {
        const Theme theme = Current();
        EndTrial();
        const Library::Import result = Library::Get().TakeText(Library::Source(theme), theme.name);
        Open(Themes);
        Report(result);
    }

    void Report(const Library::Import& result)
    {
        Change([&](Look& look) {
            if (!result.themes.empty()) {
                look.theme = result.themes.back();
                look.accent.clear();
            }
        });
        Show(Reveal(CurrentLook().theme));
        if (!result.error.empty())
            wxMessageBox(result.error, "Theme studio", wxOK | wxICON_WARNING, this);
    }

    void Take(const wxArrayString& files)
    {
        EndTrial();
        m_tab = Themes;
        Library::Import all;
        for (const wxString& file : files) {
            const Library::Import one = Library::Get().Take(file);
            all.themes.insert(all.themes.end(), one.themes.begin(), one.themes.end());
            if (!one.error.empty())
                all.error << (all.error.empty() ? "" : "\n") << one.error;
        }
        Report(all);
    }

    void Import()
    {
        wxFileDialog dialog(this, "Import themes", "", "", "Themes and setups (*.theme;*.zip)|*.theme;*.zip", wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
        if (dialog.ShowModal() != wxID_OK)
            return;
        wxArrayString files;
        dialog.GetPaths(files);
        Take(files);
    }

    void Export()
    {
        const Theme theme = Current();
        const wxString id = theme.id;
        wxFileDialog dialog(this, "Export " + theme.name, "", id, "Theme (*.theme)|*.theme|Whole setup: theme, my icons, shape and sizes (*.zip)|*.zip", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (dialog.ShowModal() == wxID_OK && !Library::Get().Export(theme, dialog.GetPath()))
            wxMessageBox("The file could not be written to\n" + dialog.GetPath(), "Theme studio", wxOK | wxICON_ERROR, this);
    }

    void Copy() const
    {
        if (wxTheClipboard->Open()) {
            wxTheClipboard->SetData(new wxTextDataObject(Library::Source(Current())));
            wxTheClipboard->Close();
        }
    }

    void Paste()
    {
        wxTextDataObject text;
        if (!wxTheClipboard->Open())
            return;
        const bool fine = wxTheClipboard->GetData(text);
        wxTheClipboard->Close();
        if (fine) {
            Open(Themes);
            Report(Library::Get().TakeText(text.GetText(), "Pasted theme"));
        }
    }

    const Theme* Own() const
    {
        const Theme* theme = Library::Get().Find(CurrentLook().theme);
        return theme && !theme->path.empty() ? theme : nullptr;
    }

    void Delete()
    {
        const Theme* own = Own();
        if (!own || wxMessageBox("Move \"" + own->name + "\" to the recycle bin?", "Theme studio", wxYES_NO | wxICON_QUESTION, this) != wxYES)
            return;
        const wxString id = own->id;
        if (!Library::Get().Remove(id))
            wxMessageBox("The file could not be removed:\n" + own->path, "Theme studio", wxOK | wxICON_ERROR, this);
        Change([&](Look& look) {
            if (!Library::Get().Find(id))
                look.theme = Library::Get().Themes().front().id;
        });
        Show(Reveal(CurrentLook().theme));
    }

    void Share()
    {
        const Theme* own = Own();
        if (!own)
            return;
        if (own->author.empty() && wxMessageBox("This theme has no author yet. The gallery needs a name or nickname, and everyone can see it.\n\nAdd one now?", "Share a theme",
                                                wxYES_NO | wxICON_QUESTION, this) == wxYES)
            return EndModal(EditColours);
        if (own->author.empty())
            return;
        wxLaunchDefaultBrowser(Gallery::ShareAddress(*own));
    }

    void ChooseFont()
    {
        wxArrayString names = wxFontEnumerator::GetFacenames();
        names.erase(std::remove_if(names.begin(), names.end(), [](const wxString& name) { return name.StartsWith("@"); }), names.end());
        names.Sort();
        names.Insert("The one Windows uses", 0);
        wxSingleChoiceDialog dialog(this, "Font for menus, tabs and panels.\nThe font of your code is in Settings > Editor.", "Interface font", names);
        dialog.SetSelection(std::max(0, names.Index(CurrentLook().font)));
        if (dialog.ShowModal() == wxID_OK) {
            const wxString font = dialog.GetSelection() > 0 ? names[dialog.GetSelection()] : wxString();
            Change([&](Look& look) { look.font = font; });
        }
    }

    void OnKey(wxKeyEvent& event) override
    {
        const int key = event.GetKeyCode();
        if (key == WXK_ESCAPE || key == WXK_RETURN)
            return EndModal(wxID_OK);
        if (event.ControlDown() && key == 'C')
            return Copy();
        if (event.ControlDown() && key == 'V')
            return Paste();
        if (key == WXK_TAB)
            return Open(static_cast<Tab>((m_tab + (event.ShiftDown() ? 3 : 1)) % 4));
        const int step = key == WXK_LEFT ? -1 : key == WXK_RIGHT ? 1 : key == WXK_UP ? -Columns : key == WXK_DOWN ? Columns : 0;
        if (!step || m_tab == Appearance || m_tab == Effects)
            return event.Skip();
        const auto& themes = Shown();
        const auto at = std::find_if(themes.begin(), themes.end(), [](const Theme& theme) { return theme.id == CurrentLook().theme; });
        const int index = at == themes.end() ? 0 : static_cast<int>(at - themes.begin()) + step;
        if (index < 0 || index >= static_cast<int>(themes.size()))
            return;
        const Theme theme = themes[index];
        Pick(theme);
        Show(Reveal(theme.id));
    }

    /// A miniature of the window as the theme would draw it.
    void Card(Canvas& canvas, const Theme& theme, const wxRect& place)
    {
        const Theme& t = Current();
        const bool active = theme.id == CurrentLook().theme, hot = Hot();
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
        wxString label = theme.name;
        if (m_tab == Community && !theme.author.empty())
            label << " by " << theme.author;
        const bool own = !theme.path.empty();
        canvas.Text(label, RECT{p.left + D(2), p.bottom + D(6), p.right - (own ? D(20) : 0), p.bottom + D(26)}, Font(1.0, active),
                    active ? t.text : t.muted, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        if (own)   // one of the user's own files
            canvas.Icon("edit", RECT{p.right - D(18), p.bottom + D(7), p.right - D(2), p.bottom + D(25)}, D(13), t.muted, t.accent);
        Add(place, [this, theme] { Pick(theme); });
    }

    void Grid(Canvas& canvas, const wxSize& size, int y)
    {
        const Theme& t = Current();
        const auto& themes = Shown();
        const int margin = D(26), gap = D(18), card = (size.x - 2 * margin - (Columns - 1) * gap) / Columns, pitch = D(126);
        for (size_t i = m_firstRow * Columns; i < themes.size() && i < static_cast<size_t>((m_firstRow + Rows) * Columns); ++i)
            Card(canvas, themes[i], wxRect(margin + (i % Columns) * (card + gap), y + (i / Columns - m_firstRow) * pitch, card, D(112)));
        if (Total() > Rows) {   // where we are in a long list
            const int length = Rows * pitch - D(14), knob = std::max(D(24), length * Rows / Total());
            const int at = y + (length - knob) * m_firstRow / (Total() - Rows);
            canvas.Box(RECT{size.x - D(12), at, size.x - D(7), at + knob}, CurrentLook().corners == Look::Sharp ? 0 : 2.5, Mix(t.panel, t.text, 0.3));
        }
    }

    void Label(Canvas& canvas, const wxString& text, int x, int y) const
    {
        canvas.Text(text, RECT{x, y, x + D(120), y + D(30)}, Font(), Current().muted, DT_SINGLELINE | DT_VCENTER);
    }

    void DrawAppearance(Canvas& canvas, const wxSize& size, int y)
    {
        const Theme& t = Current();
        const Look& look = CurrentLook();
        const int margin = D(26), gap = D(18), half = (size.x - 2 * margin - gap) / 2, second = margin + half + gap, inset = D(92), step = D(42);

        // Accent: the theme's own, or another of its colours.
        Label(canvas, "Accent", margin, y);
        int x = margin + inset;
        if (const Theme* own = Library::Get().Find(look.theme)) {
            std::vector<wxString> accents = {""};
            for (const wxColour& colour : {own->red, own->yellow, own->green, own->blue, own->keyword, own->type, own->preprocessor})
                if (const wxString value = colour.GetAsString(wxC2S_HTML_SYNTAX); colour != own->accent && std::find(accents.begin(), accents.end(), value) == accents.end())
                    accents.push_back(value);
            for (const wxString& accent : accents) {
                const double cx = x + D(12), cy = y + D(15);
                canvas.Dot(cx, cy, D(8), accent.empty() ? own->accent : wxColour(accent));
                if (accent == look.accent || Hot())
                    canvas.Ring(cx, cy, D(11), accent == look.accent ? t.text : t.line, 1.6);
                Add(wxRect(x, y + D(3), D(24), D(24)), [this, accent] { Change([accent](Look& l) { l.accent = accent; }); });
                x += D(28);
            }
        }
        Label(canvas, "Corners", second, y);
        Segments(canvas, second + inset, y, {"Sharp", "Soft", "Round"}, look.corners, [this](int i) { Change([i](Look& l) { l.corners = i; }); });
        y += step;
        Label(canvas, "Spacing", margin, y);
        Segments(canvas, margin + inset, y, {"Roomy", "Compact"}, look.compact, [this](int i) { Change([i](Look& l) { l.compact = i == 1; }); });
        Label(canvas, "Side rail", second, y);
        Segments(canvas, second + inset, y, {"Left", "Right", "Hidden"}, look.rail, [this](int i) { Change([i](Look& l) { l.rail = i; }); });
        y += step;
        const std::vector<int> sizes = {90, 100, 110, 125};
        Label(canvas, "Text size", margin, y);
        Segments(canvas, margin + inset, y, {"90%", "100%", "110%", "125%"}, std::find(sizes.begin(), sizes.end(), look.textSize) - sizes.begin(),
                 [this, sizes](int i) { Change([&](Look& l) { l.textSize = sizes[i]; }); });
        Label(canvas, "Font", second, y);
        Button(canvas, second + inset, y - D(1), look.font.empty() ? wxString("Choose...") : look.font, true, [this] { ChooseFont(); });
        y += step;
        Label(canvas, "Icon lines", margin, y);
        Segments(canvas, margin + inset, y, {"Fine", "Regular", "Bold"}, look.iconWeight, [this](int i) { Change([i](Look& l) { l.iconWeight = i; }); });
        Label(canvas, "Icon colours", second, y);
        Segments(canvas, second + inset, y, {"Two", "One"}, look.plainIcons, [this](int i) { Change([i](Look& l) { l.plainIcons = i == 1; }); });
        y += step + D(6);
        canvas.Fill(RECT{margin, y, size.x - margin, y + 1}, t.line);
        y += D(12);

        const auto flip = [this](bool Look::*setting) { return [this, setting] { Change([setting](Look& l) { l.*setting = !(l.*setting); }); }; };
        Switch(canvas, margin - D(8), y, half, "Modern layout", "Top bar, activity rail and welcome page", look.shell, flip(&Look::shell));
        Switch(canvas, second - D(8), y, half, "Merge the title bar", "More room for code; needs the modern layout", look.titleBar, flip(&Look::titleBar));
        y += D(48);
        Switch(canvas, margin - D(8), y, half, "Colour source code", "Off: keep your own syntax colours", look.editorColours, flip(&Look::editorColours));
        Switch(canvas, second - D(8), y, half, "Slim scroll bars", "With marks for errors, breakpoints and edits", look.scrollBars, flip(&Look::scrollBars));
        y += D(48);
        Switch(canvas, margin - D(8), y, half, "Use my icons", "SVG files in the icons folder replace ours", look.ownIcons, [this] {
            CurrentLook().ownIcons = !CurrentLook().ownIcons;
            Library::Get().Load();
            Change([](Look&) {});
        });
        Switch(canvas, second - D(8), y, half, "Glint on the logo", "When Code::Blocks opens and when you point at it", look.glint, [this] { Tune([](Look& l) { l.glint = !l.glint; }); });
    }

    /// Nothing on the main window depends on these settings, so there is nothing to apply.
    void Tune(const std::function<void(Look&)>& edit)
    {
        edit(CurrentLook());
        CurrentLook().Save();
        Repaint();
    }

    void Demonstrate()
    {
        m_demo.Play(0, 1);
        Repaint();
    }

    /// A piece of code with a menu over it, made just like the real ones.
    void DrawSample(Canvas& canvas, const wxRect& scene)
    {
        const Theme& t = Current();
        const Look& look = CurrentLook();
        const RECT area = ToRect(scene);
        canvas.Box(area, look.Radius(), t.editor, t.line);
        const wxColour inks[] = {t.keyword, t.function, t.string, t.type, t.number, t.comment};
        const int widths[] = {5, 9, 3, 12, 7, 4, 10, 6, 8, 14, 5, 7, 11, 4, 9, 6};
        for (int row = 0, n = 0; row < 11; ++row) {
            int x = scene.x + D(16) + (row % 4) * D(14);
            for (int part = 0; part < 3 + row % 2; ++part, ++n) {
                const int wide = D(7) * widths[n % 16];
                if (x + wide < scene.GetRight() - D(8))
                    canvas.Box(RECT{x, scene.y + D(14) + row * D(17), x + wide, scene.y + D(22) + row * D(17)}, look.corners == Look::Sharp ? 0 : D(4), inks[(n * 5 + row) % 6]);
                x += wide + D(9);
            }
        }

        const wxSize menu(D(216), D(138));
        const RECT place{scene.x + D(58), scene.y + D(30), scene.x + D(58) + menu.x, scene.y + D(30) + menu.y};
        const wxColour paper = Mix(t.panel, t.raised, 0.45);
        const HDC dc = CreateCompatibleDC(canvas.Dc());
        const HBITMAP picture = NewPicture(menu.x, menu.y, nullptr);
        const HGDIOBJ old = SelectObject(dc, picture);
        {
            Canvas sheet(dc, RECT{0, 0, menu.x, menu.y}, paper);
            if (look.glass)
                sheet.Backdrop(Glass(canvas.Dc(), place, area, paper, look.Radius() ? look.Radius() + D(3) : 0, static_cast<HWND>(GetHandle())).Dc(), 0, 0);
            else
                sheet.Box(RECT{0, 0, menu.x, menu.y}, 0, paper, Mix(t.line, t.muted, 0.25));
            const struct { const char *icon, *label, *keys; } rows[] = {{"build", "Build", "Ctrl+F9"}, {"run", "Run", "Ctrl+F10"}, {"debug", "Debug", "F8"}, {"palette", "Theme", ""}};
            for (int i = 0; i < 4; ++i) {
                const RECT line{D(5), D(7) + i * D(31), menu.x - D(5), D(7) + i * D(31) + D(30)};
                if (i == 1)
                    sheet.Box(line, look.Radius(), t.selection, wxColour(), look.glass ? 205 : 255);
                sheet.Icon(rows[i].icon, RECT{line.left + D(6), line.top, line.left + D(30), line.bottom}, D(16), t.text, t.accent);
                sheet.Text(rows[i].label, RECT{line.left + D(38), line.top, line.right, line.bottom}, Font(), t.text, DT_SINGLELINE | DT_VCENTER);
                sheet.Text(rows[i].keys, RECT{line.left, line.top, line.right - D(10), line.bottom}, Font(), t.muted, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
            }
        }
        const double way = Follow(m_demo);
        const int shift = static_cast<int>(std::lround((way - 1) * (look.motion == Look::Fade ? 0 : look.motion == Look::Spring ? D(26) : D(14))));
        const BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(255 * std::max(0.0, std::min(1.0, way)))), 0};
        GdiAlphaBlend(canvas.Dc(), place.left, place.top + shift, menu.x, menu.y, dc, 0, 0, menu.x, menu.y, blend);
        SelectObject(dc, old);
        DeleteObject(picture);
        DeleteDC(dc);
    }

    void DrawEffects(Canvas& canvas, const wxSize& size, int y)
    {
        const Theme& t = Current();
        const Look& look = CurrentLook();
        const int margin = D(26), gap = D(22), half = (size.x - 2 * margin - gap) / 2, second = margin + half + gap;
        const wxRect scene(second, y, half, D(202));
        DrawSample(canvas, scene);

        Switch(canvas, margin - D(8), y - D(4), half, "Liquid glass", "For all menus and the command palette", look.glass, [this] { Tune([](Look& l) { l.glass = !l.glass; }); });
        const auto slider = [&](int row, const char* label, int Look::*part) {
            Slider(canvas, margin, y + D(46) + row * D(36), half, label, look.*part, look.glass, [this, part](int value) { Tune([&](Look& l) { l.*part = value; }); });
        };
        slider(0, "Transparency", &Look::glassClear);
        slider(1, "Frost", &Look::glassBlur);
        slider(2, "Bent edges", &Look::glassBend);
        canvas.Text("Text stays readable: bright spots behind a menu are toned down.", RECT{margin, y + D(160), margin + half, y + D(200)}, Font(0.9), t.muted, DT_WORDBREAK | DT_NOPREFIX);

        y += D(220);
        canvas.Fill(RECT{margin, y, size.x - margin, y + 1}, t.line);
        y += D(14);
        const bool allowed = WindowsAnimates();
        Label(canvas, "Animation", margin, y);
        Segments(canvas, margin + D(108), y, {"Fade", "Glide", "Spring"}, look.motion, [this](int i) { Tune([i](Look& l) { l.motion = i; }); Demonstrate(); });
        canvas.Text(allowed ? "How things arrive. Pick a speed for each, or switch it off." : "Animations are switched off in the Windows settings.",
                    RECT{second, y, size.x - margin, y + D(30)}, Font(0.9), allowed ? t.muted : Readable(t.yellow, t.panel), DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        const auto speed = [&](int left, int top, const char* label, int Look::*part) {
            Label(canvas, label, left, top);
            // The first label carries the name, so that each row slides on its own.
            m_row = label;
            Segments(canvas, left + D(108), top, {"Off", "Quick", "Normal", "Slow"}, look.*part, [this, part](int i) { Tune([&](Look& l) { l.*part = i; }); if (part == &Look::menuSpeed) Demonstrate(); });
            m_row.clear();
        };
        speed(margin, y + D(40), "Menus", &Look::menuSpeed);
        speed(second, y + D(40), "Windows", &Look::windowSpeed);
        speed(margin, y + D(80), "Panels, themes", &Look::panelSpeed);
        speed(second, y + D(80), "Controls", &Look::controlSpeed);
    }

    void Draw(Canvas& canvas, const wxSize& size) override
    {
        const Theme& t = Current();
        const int margin = D(26), top = D(136), bottom = size.y - D(48);
        Header(canvas, size, t.name, t.author.empty() ? t.tagline : t.tagline + ", by " + t.author);
        Segments(canvas, margin, D(84), {"Themes", "Appearance", "Effects", "Community"}, m_tab, [this](int i) { Open(static_cast<Tab>(i)); });

        int x = margin;
        if (m_tab == Themes) {
            Grid(canvas, size, top);
            x = Button(canvas, x, bottom, "Edit colours", true, [this] { EndModal(EditColours); });
            x = Button(canvas, x, bottom, "Import...", true, [this] { Import(); });
            x = Button(canvas, x, bottom, "Export...", true, [this] { Export(); });
            x = Button(canvas, x, bottom, "Share", Own() != nullptr && !Gallery::ShareAddress(*Own()).empty(), [this] { Share(); });
            Button(canvas, x, bottom, "Delete", Own() != nullptr, [this] { Delete(); });
        } else if (m_tab == Appearance) {
            DrawAppearance(canvas, size, top);
            x = Button(canvas, x, bottom, "Open my themes folder", true, [] {
                wxFileName::Mkdir(Library::Get().UserFolder() + "\\icons", wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
                wxLaunchDefaultApplication(Library::Get().UserFolder());
            });
            Button(canvas, x, bottom, "Reload files", true, [this] { Library::Get().Load(); Change([](Look&) {}); });
        } else if (m_tab == Effects) {
            DrawEffects(canvas, size, top);
            Button(canvas, x, bottom, "Play again", Duration(Motion::Menus) != 0, [this] { Demonstrate(); });
        } else {
            const Gallery& gallery = Gallery::Get();
            const RECT middle{margin, top, size.x - margin, bottom - D(20)};
            if (gallery.Status() == Gallery::Ready && !gallery.Themes().empty())
                Grid(canvas, size, top);
            else
                canvas.Text(gallery.Status() == Gallery::Failed ? "The gallery could not be reached. Check your connection, then press Refresh."
                            : gallery.Status() == Gallery::Ready ? "No themes here yet. Yours could be the first: press Share in the Themes tab."
                                                                 : "Fetching themes from GitHub...",
                            middle, Font(1.1), t.muted, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
            x = Button(canvas, x, bottom, "Add to my themes", m_trial, [this] { Keep(); });
            Button(canvas, x, bottom, "Refresh", gallery.Status() != Gallery::Loading, [this] { EndTrial(); Fetch(); });
        }
        Button(canvas, wxRect(size.x - margin - D(96), bottom, D(96), D(32)), "Done", true, true, [this] { EndModal(wxID_OK); });
    }

    std::function<void()> m_changed;
    Tab m_tab = Themes;
    int m_firstRow = 0;
    bool m_trial = false;
    Tween m_demo{Motion::Menus};
    Look m_before;
};

} // namespace

void ShowStudio(const std::function<void()>& changed)
{
    for (;;) {
        int answer;
        {
            Studio studio(Manager::Get()->GetAppFrame(), changed);
            answer = studio.ShowModal();
        }
        if (answer != Studio::EditColours)
            return;
        const wxString file = ShowMaker(changed);
        if (!file.empty()) {
            Manager::Get()->GetEditorManager()->Open(file);
            return;
        }
    }
}

} // namespace reforged
