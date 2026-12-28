// Code::Blocks' own dialogs hard-code a few colours and use large 3D pictures in the settings
// windows. Both are replaced when a dialog opens.
#include "sdk.h"
#include "motion.h"
#include "native.h"
#include "paint.h"
#include "theme.h"
#include <wx/dialog.h>
#include <wx/html/htmlwin.h>
#include <wx/imaglist.h>
#include <wx/listbook.h>
#include <wx/listctrl.h>
#include <wx/msw/private.h>
#include <wx/regex.h>
#include <set>

namespace reforged {

namespace {

const wxColour OldHeader(0, 64, 128);   ///< The blue band above every settings page.

/// Settings pages by the words in their title; the first match wins.
std::string IconForPage(const wxString& title)
{
    static const std::pair<const char*, const char*> icons[] = {
        {"syntax", "palette"}, {"folding", "chevron-right"}, {"margin", "selection"}, {"abbrev", "case"},
        {"autosave", "file-save"}, {"completion", "idea"}, {"default code", "file-source"}, {"formatter", "menu"},
        {"to-do", "check"}, {"todo", "check"}, {"view", "windows"}, {"notebook", "open-files"}, {"dialog", "question"},
        {"network", "target"}, {"compiler", "build"}, {"batch", "rebuild"}, {"debugger", "debug"}, {"search", "find"},
        {"doxy", "info"}, {"help", "question"}, {"browse", "goto"}, {"occurrence", "highlight"}, {"extension", "files"},
        {"keyboard", "command"}, {"shortcut", "command"}, {"spell", "case"}, {"environment", "gear"}, {"general", "gear"},
        {"profil", "target"}, {"symbols", "symbols"}, {"cscope", "find-files"}, {"wxsmith", "edit"}, {"tools", "build"}};
    const wxString text = title.Lower();
    for (const auto& icon : icons)
        if (text.Contains(icon.first))
            return icon.second;
    return "plug";
}

void ReplacePictures(wxListbook* book)
{
    const wxImageList* old = book->GetImageList();
    if (!old || book->GetPageCount() == 0)
        return;
    const Theme& t = Current();
    const HWND window = static_cast<HWND>(book->GetHandle());
    const int size = Dip(window, 28);
    // The dialogs keep pairs of pictures, selected and not, in page order.
    auto* images = new wxImageList(size, size, true, old->GetImageCount());
    for (int i = 0; i < old->GetImageCount(); ++i) {
        const wxString title = i / 2 < static_cast<int>(book->GetPageCount()) ? book->GetPageText(i / 2) : wxString();
        const bool selected = i % 2 == 0;
        const wxColour ink = selected ? t.text : t.muted;
        images->Add(Icon(IconForPage(title), size, ink, selected ? t.accent : ink));
    }
    book->AssignImageList(images);
    if (wxListView* list = book->GetListView()) {
        const HWND handle = static_cast<HWND>(list->GetHandle());
        ListView_SetIconSpacing(handle, list->GetClientSize().x - Dip(handle, 4), size + Dip(handle, 44));
        list->Arrange();
    }
}

/// wxHtmlWindow always starts out with black text, and pages bring their own blues and whites.
void RecolourPage(wxHtmlWindow* page)
{
    const Theme& t = Current();
    const wxString mark = "<!--reforged " + t.id + t.accent.GetAsString(wxC2S_HTML_SYNTAX) + "-->";
    const wxString* source = page->GetParser()->GetSource();
    if (!source || source->empty() || source->StartsWith(mark))
        return;
    const auto html = [](const wxColour& c) { return c.GetAsString(wxC2S_HTML_SYNTAX); };
    wxString result, rest = *source;
    if (rest.StartsWith("<!--reforged "))   // coloured for another theme: drop our own first line
        rest = rest.AfterFirst('\n');
    wxRegEx attribute("(bgcolor|text|link|color)(=['\"]?)(#?[A-Za-z0-9]+)", wxRE_ADVANCED | wxRE_ICASE);
    while (attribute.Matches(rest)) {
        size_t start = 0, length = 0;
        attribute.GetMatch(&start, &length);
        const wxString name = attribute.GetMatch(rest, 1).Lower();
        wxString value = attribute.GetMatch(rest, 3);
        const wxColour given(value);
        const bool body = rest.Left(start).AfterLast('<').Lower().StartsWith("body");
        if (given.IsOk())
            value = html(name == "bgcolor" ? (body || Contrast(given, *wxWHITE) < 1.3 ? t.editor : Mix(t.editor, given, 0.2)) : Readable(given, t.editor));
        result << rest.Left(start) << attribute.GetMatch(rest, 1) << attribute.GetMatch(rest, 2) << value;
        rest = rest.Mid(start + length);
    }
    result << rest;
    page->SetPage(mark + wxString::Format("<body bgcolor=\"%s\" text=\"%s\" link=\"%s\">\n", html(t.editor), html(t.text), html(Readable(t.accent, t.editor))) + result);
}

void Adopt(wxWindow* window)
{
    const Theme& t = Current();
    if (window->UseBgCol()) {
        const wxColour paper = window->GetBackgroundColour();
        if (paper == OldHeader) {
            window->SetBackgroundColour(Mix(t.panel, t.raised, 0.6));
            window->SetForegroundColour(t.text);
            window->Refresh();
        } else if (paper == *wxWHITE) {
            window->SetBackgroundColour(t.editor);
            window->SetForegroundColour(t.text);
            window->Refresh();
        }
    }
    if (auto* book = dynamic_cast<wxListbook*>(window))
        ReplacePictures(book);
    for (wxWindow* child : window->GetChildren())
        Adopt(child);
}

} // namespace

void AdoptPage(HWND window)
{
    auto* page = dynamic_cast<wxHtmlWindow*>(wxFindWinFromHandle(window));
    // Code completion takes its colours from the registry in editor.cpp. The start page is only
    // seen in the classic layout, and was made before we had a say.
    const auto* editor = page ? dynamic_cast<EditorBase*>(page->GetParent()) : nullptr;
    const bool startPage = editor && !editor->IsBuiltinEditor() && !CurrentLook().shell;
    if (page && (startPage || (!InMainFrame(window) && dynamic_cast<wxDialog*>(wxGetTopLevelParent(page)))))
        RecolourPage(page);
}

void AdoptDialog(HWND window)
{
    auto* dialog = dynamic_cast<wxDialog*>(wxFindWinFromHandle(window));
    if (dialog)
        Adopt(dialog);
}

namespace {

LRESULT CALLBACK GreetProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    if (message == WM_SHOWWINDOW && wParam && !lParam && dynamic_cast<wxDialog*>(wxFindWinFromHandle(window)))
        Appear(window);   // not on the screen yet
    if (message == WM_NCDESTROY)
        RemoveWindowSubclass(window, GreetProc, id);
    return DefSubclassProc(window, message, wParam, lParam);
}

} // namespace

void GreetDialog(HWND window)
{
    wchar_t name[8] = L"";
    GetClassNameW(window, name, 8);
    if ((wcsncmp(name, L"wx", 2) == 0 || wcscmp(name, L"#32770") == 0) && !(GetWindowLongW(window, GWL_STYLE) & WS_CHILD))
        SetWindowSubclass(window, GreetProc, 0xC4B8, 0);
}

} // namespace reforged
