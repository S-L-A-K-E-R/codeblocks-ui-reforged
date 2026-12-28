// Theme studio: choose, edit, import and share themes, and shape the rest of the look.
#pragma once
#include <functional>

namespace reforged {
/// `changed` is called after every edit of CurrentLook().
void ShowStudio(const std::function<void()>& changed);
}
