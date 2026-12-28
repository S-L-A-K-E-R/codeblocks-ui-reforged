// Theme studio: themes, accent, shape and layout, all applied while you look.
#pragma once
#include <functional>

namespace reforged {
/// `changed` is called after every edit of CurrentLook().
void ShowStudio(const std::function<void()>& changed);
}
