// Restyles every native window in the process: controls, dialogs, menus and frames.
#pragma once
#include <wx/colour.h>
#include <wx/msw/wrapwin.h>
#include <wx/msw/wrapcctl.h>
#include <uxtheme.h>
#include <string>
#include <vector>

// From <windowsx.h>, whose other macros clash with wxWidgets.
#ifndef GET_X_LPARAM
    #define GET_X_LPARAM(lp) (static_cast<int>(static_cast<short>(LOWORD(lp))))
    #define GET_Y_LPARAM(lp) (static_cast<int>(static_cast<short>(HIWORD(lp))))
#endif

namespace reforged {

/// Starts following window creation and system colour queries. Safe to call twice.
void InstallHooks();
void RemoveHooks();
/// Makes sure `window` hears WM_SHOWWINDOW before it appears, even when it appears maximised.
void AwaitFirstShow(HWND window);
/// Plugins loaded later need the colour hook too.
void PatchModules();

/// Styles a window and everything inside it; does nothing for windows already styled.
void AttachTree(HWND root);
/// Repaints everything after a theme or look change.
void RestyleAll();

HBRUSH BrushFor(const wxColour& colour);
wxColour SystemColour(int index);   ///< What the theme answers to GetSysColor(index).
/// Background the parent paints behind a control.
wxColour PaperOf(HWND control);

/// Title bar, border and corner colours for a top-level window.
void StyleFrame(HWND window);

/// Icon name for a command id, or "" when it has none.
std::string IconForCommand(int id);
std::string IconForStockId(const std::string& stockId);

// dialogs.cpp
void AdoptPage(HWND window);     ///< Recolours an HTML panel whenever its text has changed.
void AdoptDialog(HWND window);   ///< Once per dialog, right before it shows.
/// Lets a new window fade in once it is shown, if it turns out to be a dialog.
void GreetDialog(HWND window);

// menus.cpp
bool HandleMenuMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result);
void AfterMenuPopup(HWND window, HMENU menu);
void CoverMenuLine(HWND window);      ///< Hides the bright line under a native menu bar.
void DetachMenuWindows();
void AttachMenuWindow(HWND window);   ///< Recolours the frame Windows draws around popup menus.

// scrollbars.cpp
void AttachScrollBars(HWND window);
void ForgetScrollBars(HWND window);
void DetachScrollBars();
bool OwnsScrollBars(HWND window);
void SyncScrollBars(HWND window);

/// Hides TaskDialogIndirect from wxWidgets: it cannot be themed, the classic message box can.
FARPROC WINAPI HookedGetProcAddress(HMODULE module, LPCSTR name);

/// True for windows living inside the main frame rather than in a dialog.
bool InMainFrame(HWND window);

} // namespace reforged
