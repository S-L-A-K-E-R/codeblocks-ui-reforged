// Source code colours, for every language Code::Blocks knows.
#pragma once
#include <memory>
class cbEditor;
class EditorColourSet;

namespace reforged {

/// Applies the current theme to all editors, logs, call tips and debugger colours.
/// The user's own colour scheme is never written to; Restore() brings it back.
class EditorTheme {
public:
    EditorTheme();
    ~EditorTheme();
    void Apply();
    void Restore();
    /// Settings dialogs edit the shared colours while ours are in place: learn what the user
    /// changed, and make sure only the user's values reach the configuration file.
    void Reconcile();
    void Style(cbEditor* editor);
private:
    void ApplyColourManager();
    void RestoreCode();
    std::unique_ptr<EditorColourSet> m_original;
    struct Registry;
    std::unique_ptr<Registry> m_registry;
    bool m_active = false;
};

/// Colours and fonts of every log page, old lines included where possible.
void DressLogs();
void UndressLogs();

} // namespace reforged
