#include "sdk.h"
#include "editor.h"
#include "paint.h"
#include "theme.h"
#include <cbcolourmanager.h>
#include <cbstyledtextctrl.h>
#include <editorcolourset.h>
#include <loggers.h>
#include <logmanager.h>
#include <wx/fontenum.h>
#include <wx/settings.h>
#include <wx/textctrl.h>
#include <map>
#include <tuple>
#include <vector>

namespace reforged {

struct EditorTheme::Registry {
    std::map<wxString, wxColour> values;    ///< what the user had
    std::map<wxString, wxColour> applied;   ///< what we put there
};

namespace {

// Virtual styles of Code::Blocks lexers.
constexpr int BreakpointLine = -2, DebugLine = -3, ErrorLine = -4;

/// Lexer files name their styles in plain English and mostly agree with each other,
/// so one table covers some sixty languages. The first match wins.
wxColour ColourFor(wxString name, const Theme& t)
{
    name.MakeLower();
    const std::pair<const char*, const wxColour*> rules[] = {
        {"comment keyword", &t.doc}, {"documentation", &t.doc}, {"doxygen", &t.doc}, {"comment", &t.comment},
        {"preprocessor", &t.preprocessor}, {"directive", &t.preprocessor}, {"decorator", &t.preprocessor},
        {"macro", &t.preprocessor}, {"section", &t.preprocessor}, {"attribute", &t.preprocessor},
        {"unterminated", &t.red}, {"wrong", &t.red}, {"error", &t.red}, {"unknown", &t.red},
        {"string", &t.string}, {"quote", &t.string}, {"here ", &t.string}, {"backtick", &t.string},
        {"verbatim", &t.string}, {"regex", &t.string}, {"cdata", &t.string},
        {"character", &t.character}, {"entity", &t.character}, {"uuid", &t.character},
        {"number", &t.number}, {"date", &t.number}, {"checksum", &t.number},
        {"user keyword", &t.function}, {"function", &t.function}, {"command", &t.function},
        {"instruction", &t.function}, {"library", &t.function}, {"builtin", &t.function}, {"definiton", &t.function},
        {"class", &t.type}, {"type", &t.type}, {"variable", &t.type}, {"register", &t.type},
        {"package", &t.type}, {"parameter", &t.type}, {"address", &t.type},
        {"keyword", &t.keyword}, {"word", &t.keyword}, {"tag", &t.keyword}, {"record", &t.keyword},
        {"operator", &t.op}, {"symbol", &t.op}, {"brace", &t.op},
    };
    for (const auto& rule : rules)
        if (name.Contains(rule.first))
            return *rule.second;
    return t.text;
}

void Recolour(EditorColourSet& set, const Theme& t)
{
    std::vector<HighlightLanguage> languages = {HL_NONE};   // stands for plain text, which the list below leaves out
    for (const wxString& name : set.GetAllHighlightLanguages())
        languages.push_back(set.GetHighlightLanguage(name));
    for (const HighlightLanguage& id : languages) {
        for (int i = 0; i < set.GetOptionCount(id); ++i) {
            OptionColour* option = set.GetOptionByIndex(id, i);
            if (!option)
                continue;
            switch (option->value) {
                case cbSELECTION:
                    option->back = t.selection;
                    option->fore = wxNullColour;
                    continue;
                case cbHIGHLIGHT_LINE:
                    option->back = Mix(t.editor, t.text, 0.055);
                    continue;
                case BreakpointLine: option->back = Mix(t.editor, t.red, 0.28); continue;
                case DebugLine:      option->back = Mix(t.editor, t.yellow, 0.30); continue;
                case ErrorLine:      option->back = Mix(t.editor, t.red, 0.38); continue;
                case wxSCI_STYLE_BRACELIGHT:
                    option->fore = t.accent;
                    option->back = Mix(t.editor, t.accent, 0.2);
                    option->bold = true;
                    continue;
                case wxSCI_STYLE_BRACEBAD:
                    option->fore = t.red;
                    option->back = Mix(t.editor, t.red, 0.2);
                    option->bold = true;
                    continue;
            }
            const wxString name = option->name.Lower();
            const bool inactive = name.Contains("inactive");
            const wxColour ink = ColourFor(option->name, t);
            option->fore = inactive ? Mix(ink, t.editor, 0.55) : ink;
            option->back = name.StartsWith("default") ? t.editor : wxNullColour;
            option->bold = false;
        }
    }
}

const wxString& CodeFont()
{
    static const wxString face = [] {
        for (const char* name : {"Cascadia Code", "Cascadia Mono", "Consolas"})
            if (wxFontEnumerator::IsValidFacename(name))
                return wxString(name);
        return wxString();
    }();
    return face;
}

void StyleControl(cbStyledTextCtrl* control)
{
    if (!control)
        return;
    const Theme& t = Current();
    const bool ownFont = !Manager::Get()->GetConfigManager("editor")->Read("/font", wxEmptyString).empty();
    if (!ownFont && !CodeFont().empty()) {
        // Code::Blocks starts out with Courier New; anyone who picked a font keeps it.
        for (int style = 0; style < 128; ++style)
            control->StyleSetFaceName(style, CodeFont());
    }
    control->SetExtraAscent(CurrentLook().compact ? 0 : 2);
    control->SetExtraDescent(CurrentLook().compact ? 0 : 2);
    control->SetMarginLeft(control->FromDIP(8));
    control->SetCaretLineVisible(true);
    control->SetCaretForeground(t.accent);
    control->SetCaretWidth(2);
    control->SetIndentationGuides(wxSCI_IV_LOOKBOTH);
    control->StyleSetForeground(wxSCI_STYLE_INDENTGUIDE, Mix(t.editor, t.text, 0.14));
    control->StyleSetBackground(wxSCI_STYLE_INDENTGUIDE, t.editor);
    control->StyleSetForeground(wxSCI_STYLE_LINENUMBER, Mix(t.muted, t.editor, 0.35));
    control->StyleSetBackground(wxSCI_STYLE_LINENUMBER, t.editor);
    control->SetFoldMarginColour(true, t.editor);
    control->SetFoldMarginHiColour(true, t.editor);
    control->SetEdgeColour(t.line);

    // Folding: a chevron where a block starts, nothing where it merely continues.
    const int size = control->FromDIP(14);
    control->RGBAImageSetWidth(size);
    control->RGBAImageSetHeight(size);
    const auto chevron = [&](const char* icon, std::initializer_list<int> markers) {
        const wxImage image = Icon(icon, size, t.muted, t.muted).ConvertToImage();
        if (!image.IsOk() || !image.HasAlpha())
            return;
        std::vector<unsigned char> pixels;
        for (int i = 0; i < size * size; ++i) {
            pixels.insert(pixels.end(), image.GetData() + 3 * i, image.GetData() + 3 * i + 3);
            pixels.push_back(image.GetAlpha()[i]);
        }
        for (const int marker : markers)
            control->MarkerDefineRGBAImage(marker, pixels.data());
    };
    chevron("chevron-down", {wxSCI_MARKNUM_FOLDEROPEN, wxSCI_MARKNUM_FOLDEROPENMID});
    chevron("chevron-right", {wxSCI_MARKNUM_FOLDER, wxSCI_MARKNUM_FOLDEREND});
    for (const int marker : {wxSCI_MARKNUM_FOLDERSUB, wxSCI_MARKNUM_FOLDERTAIL, wxSCI_MARKNUM_FOLDERMIDTAIL})
        control->MarkerDefine(marker, wxSCI_MARK_EMPTY);

    // Marker numbers from cbeditor.cpp in Code::Blocks 25.03: bookmark, error, debugger, warning.
    const std::tuple<int, int, wxColour> signs[] = {
        {4, wxSCI_MARK_BOOKMARK, t.blue}, {5, wxSCI_MARK_ROUNDRECT, t.red}, {6, wxSCI_MARK_SHORTARROW, t.yellow}, {8, wxSCI_MARK_ROUNDRECT, t.yellow}};
    for (const auto& sign : signs) {
        control->MarkerDefine(std::get<0>(sign), std::get<1>(sign));
        control->MarkerSetForeground(std::get<0>(sign), std::get<2>(sign));
        control->MarkerSetBackground(std::get<0>(sign), std::get<2>(sign));
    }
}

} // namespace

namespace {

/// The loggers keep one style per message level in a protected member.
template <class Base> struct Styles : Base {
    static auto Of(Base& logger) -> decltype((logger.*(&Styles::style))) { return logger.*(&Styles::style); }
    static bool Fixed(Base& logger) { return logger.*(&Styles::fixed); }
    static auto Control(Base& logger) { return logger.*(&Styles::control); }
};

wxFont LogFont(bool fixed)
{
    wxFont font = UiFont(nullptr);
    if (fixed && !CodeFont().empty())
        font.SetFaceName(CodeFont());
    return font;
}

} // namespace

void DressLogs()
{
    LogManager* logs = Manager::Get()->GetLogManager();
    for (int i = LogManager::app_log; i < LogManager::max_logs; ++i) {
        Logger* logger = logs->Slot(i).GetLogger();
        if (!logger)
            continue;
        logger->UpdateSettings();
        if (auto* text = dynamic_cast<TextCtrlLogger*>(logger)) {
            const wxFont font = LogFont(Styles<TextCtrlLogger>::Fixed(*text));
            for (wxTextAttr& style : Styles<TextCtrlLogger>::Of(*text))
                style.SetFont(font);
            // Rich text remembers how each line was written, so old lines are repainted as well.
            if (wxTextCtrl* control = Styles<TextCtrlLogger>::Control(*text)) {
                control->SetFont(font);
                control->SetStyle(0, control->GetLastPosition(), wxTextAttr(Current().text, Current().editor, font));
            }
        } else if (auto* list = dynamic_cast<ListCtrlLogger*>(logger)) {
            for (auto& style : Styles<ListCtrlLogger>::Of(*list))
                style.font = LogFont(Styles<ListCtrlLogger>::Fixed(*list));
        }
    }
}

void UndressLogs()
{
    LogManager* logs = Manager::Get()->GetLogManager();
    for (int i = LogManager::app_log; i < LogManager::max_logs; ++i)
        if (Logger* logger = logs->Slot(i).GetLogger())
            logger->UpdateSettings();
    // Lines already written keep their colours in rich text, so repaint those by hand.
    std::vector<wxWindow*> pending = {Manager::Get()->GetAppFrame()};
    while (!pending.empty()) {
        wxWindow* window = pending.back();
        pending.pop_back();
        auto* text = dynamic_cast<wxTextCtrl*>(window);
        if (text && text->IsMultiLine())
            text->SetStyle(0, text->GetLastPosition(), wxTextAttr(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT), wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW)));
        for (wxWindow* child : window->GetChildren())
            pending.push_back(child);
    }
}

EditorTheme::EditorTheme() : m_registry(new Registry) {}
EditorTheme::~EditorTheme() = default;

void EditorTheme::ApplyColourManager()
{
    const Theme& t = Current();
    const std::map<wxString, wxColour> colours = {
        {"changebar_unsaved", t.yellow}, {"changebar_saved", t.green}, {"editor_caret", t.accent},
        {"editor_gutter", t.line}, {"editor_linenumbers_fg", Mix(t.muted, t.editor, 0.35)},
        {"editor_linenumbers_bg", t.editor}, {"editor_margin_chrome", t.editor},
        {"editor_margin_chrome_highlight", t.editor}, {"editor_whitespace", Mix(t.editor, t.text, 0.25)},
        {"editor_highlight_occurrence", t.accent}, {"editor_highlight_occurrence_text", t.text},
        {"editor_highlight_occurrence_permanently", t.green}, {"editor_highlight_occurrence_permanently_text", t.text},
        {"cc_tips_back", t.raised}, {"cc_tips_fore", t.text}, {"cc_tips_highlight", Readable(t.accent, t.raised)},
        {"cc_docs_back", t.raised}, {"cc_docs_fore", t.text}, {"cc_docs_link", Readable(t.accent, t.raised)},
        {"logs_success_text", t.green}, {"logs_warning_text", t.yellow}, {"logs_error_text", t.red},
        {"logs_critical_text", Readable(*wxWHITE, t.red)}, {"logs_critical_back", t.red},
        {"logs_critical_text_listctrl", t.red}, {"logs_failure_text", t.red},
        {"dbg_watches_changed", t.red}, {"dbg_threads_active_text", t.text}, {"dbg_threads_active_back", t.selection},
        {"dbg_backtrace_active_foreground", t.text}, {"dbg_backtrace_active_background", t.selection},
        {"project_tree_non_source_files", t.muted}, {"start_here_background", t.editor},
        {"start_here_link", Readable(t.accent, t.editor)}, {"start_here_text", t.text},
    };
    ColourManager* manager = Manager::Get()->GetColourManager();
    const auto& known = manager->GetColourDefinitions();
    for (const auto& entry : colours) {
        const auto it = known.find(entry.first);
        if (it == known.end())
            continue;   // that plugin is not installed
        m_registry->values.insert({entry.first, it->second.value});   // keeps the first, original value
        m_registry->applied[entry.first] = entry.second;
        manager->SetColour(entry.first, entry.second);
    }
}

void EditorTheme::Reconcile()
{
    ColourManager* manager = Manager::Get()->GetColourManager();
    for (auto& entry : m_registry->values) {
        const wxColour now = manager->GetColour(entry.first);
        if (now != m_registry->applied[entry.first])
            entry.second = now;
        manager->SetColour(entry.first, entry.second);
    }
    manager->Save();
    // The editor settings dialog may have loaded another scheme.
    EditorColourSet* set = Manager::Get()->GetEditorManager()->GetColourSet();
    if (set->GetName() != "Reforged")
        m_original.reset(new EditorColourSet(*set));
}

void EditorTheme::Apply()
{
    ApplyColourManager();
    if (!CurrentLook().editorColours) {
        RestoreCode();
        return;
    }
    EditorManager* editors = Manager::Get()->GetEditorManager();
    if (!m_original)
        m_original.reset(new EditorColourSet(*editors->GetColourSet()));
    EditorColourSet set(*m_original);
    set.SetName("Reforged");
    Recolour(set, Current());
    m_active = true;
    editors->SetColourSet(&set);
    for (int i = 0; i < editors->GetEditorsCount(); ++i)
        Style(editors->GetBuiltinEditor(i));
}

void EditorTheme::Style(cbEditor* editor)
{
    if (!editor || !CurrentLook().editorColours)
        return;
    StyleControl(editor->GetLeftSplitViewControl());
    StyleControl(editor->GetRightSplitViewControl());
}

void EditorTheme::RestoreCode()
{
    if (!m_active || !m_original)
        return;
    m_active = false;
    EditorManager* editors = Manager::Get()->GetEditorManager();
    editors->SetColourSet(m_original.get());
    for (int i = 0; i < editors->GetEditorsCount(); ++i)
        if (cbEditor* editor = editors->GetBuiltinEditor(i))
            editor->SetEditorStyle();
}

void EditorTheme::Restore()
{
    ColourManager* manager = Manager::Get()->GetColourManager();
    for (const auto& entry : m_registry->values)
        manager->SetColour(entry.first, entry.second);
    m_registry->values.clear();
    RestoreCode();
}

} // namespace reforged
