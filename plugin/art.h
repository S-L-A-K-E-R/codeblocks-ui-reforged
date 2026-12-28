// Docking, tab and icon art handed to wxWidgets.
#pragma once
#include <wx/artprov.h>
#include <wx/aui/auibook.h>
#include <wx/aui/dockart.h>
#include <wx/aui/tabart.h>

namespace reforged {

class DockArt : public wxAuiDefaultDockArt {
public:
    wxAuiDockArt* Clone() override { return new DockArt(*this); }
    int GetMetric(int id) override;
    wxColour GetColour(int id) override;
    void DrawSash(wxDC& dc, wxWindow* window, int orientation, const wxRect& rect) override;
    void DrawBackground(wxDC& dc, wxWindow* window, int orientation, const wxRect& rect) override;
    void DrawCaption(wxDC& dc, wxWindow* window, const wxString& text, const wxRect& rect, wxAuiPaneInfo& pane) override;
    void DrawGripper(wxDC& dc, wxWindow* window, const wxRect& rect, wxAuiPaneInfo& pane) override;
    void DrawBorder(wxDC& dc, wxWindow* window, const wxRect& rect, wxAuiPaneInfo& pane) override;
    void DrawPaneButton(wxDC& dc, wxWindow* window, int button, int state, const wxRect& rect, wxAuiPaneInfo& pane) override;
};

class TabArt : public wxAuiGenericTabArt {
public:
    enum Role { Editors, Panels };
    explicit TabArt(Role role) : m_role(role) {}
    wxAuiTabArt* Clone() override { return new TabArt(*this); }
    void DrawBorder(wxDC& dc, wxWindow* window, const wxRect& rect) override;
    void DrawBackground(wxDC& dc, wxWindow* window, const wxRect& rect) override;
    void DrawTab(wxDC& dc, wxWindow* window, const wxAuiNotebookPage& page, const wxRect& in, int closeState,
                 wxRect* outTab, wxRect* outButton, int* extent) override;
    void DrawButton(wxDC& dc, wxWindow* window, const wxRect& in, int id, int state, int orientation, wxRect* out) override;
    wxSize GetTabSize(wxDC& dc, wxWindow* window, const wxString& caption, const wxBitmapBundle& bitmap, bool active,
                      int closeState, int* extent) override;
    int GetIndentSize() override { return 0; }
    int GetBorderWidth(wxWindow*) override { return 0; }
    int GetAdditionalBorderSpace(wxWindow*) override { return 0; }
    int GetBestTabCtrlSize(wxWindow* window, const wxAuiNotebookPageArray& pages, const wxSize& bitmap) override;
private:
    wxColour Paper() const;
    Role m_role;
};

class ArtProvider : public wxArtProvider {
protected:
    wxBitmap CreateBitmap(const wxArtID& id, const wxArtClient& client, const wxSize& size) override;
    wxBitmapBundle CreateBitmapBundle(const wxArtID& id, const wxArtClient& client, const wxSize& size) override;
};

/// "main.c" -> "file-source", used by editor tabs and the project tree.
std::string IconForFile(const wxString& name);

} // namespace reforged
