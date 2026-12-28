// Colour editor: every colour of a theme, live in the whole window.
#pragma once
#include <functional>
#include <wx/string.h>

namespace reforged {
/// Edits the current theme, or a copy of it if it is a shipped one. `changed` applies CurrentLook().
/// Returns a file to open as text, if that was asked for.
wxString ShowMaker(const std::function<void()>& changed);
}
