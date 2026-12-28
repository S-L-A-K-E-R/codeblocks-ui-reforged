// Themes shared by other people, read from a text file on GitHub.
#pragma once
#include "theme.h"
#include <functional>
#include <memory>
#include <vector>

namespace reforged {

class Gallery {
public:
    enum State { Empty, Loading, Ready, Failed };
    static Gallery& Get();
    /// Fetches the list in the background. `done` runs on the main thread unless Forget() came first.
    void Load(std::function<void()> done);
    void Forget() { *m_done = {}; }
    State Status() const { return m_state; }
    const std::vector<Theme>& Themes() const { return m_themes; }
    /// "owner/name" on GitHub, or the address of a gallery file.
    static wxString Source();
    /// The GitHub page that offers `theme` as a new file for the gallery; empty if there is none.
    static wxString ShareAddress(const Theme& theme);
private:
    void Read(const wxString& text);
    State m_state = Empty;
    std::vector<Theme> m_themes;
    std::shared_ptr<std::function<void()>> m_done = std::make_shared<std::function<void()>>();
};

} // namespace reforged
