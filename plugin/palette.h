// Command palette: every menu command, open file, project file and theme, one search away.
#pragma once
#include <wx/string.h>
#include <functional>

namespace reforged {
void ShowPalette(const std::function<void(const wxString&)>& pickTheme);
}
