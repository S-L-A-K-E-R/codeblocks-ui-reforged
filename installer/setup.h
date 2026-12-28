// UI Reforged Setup: shared declarations.
#pragma once
#include <windows.h>
#include <string>
#include <vector>

enum class Scope { JustMe, Everyone };

/// A folder that holds (or does not hold) a usable Code::Blocks.
struct Candidate {
    enum State { Missing, WrongVersion, WrongBits, Incompatible, Ready };
    std::wstring folder;
    std::wstring version;
    State state = Missing;
    std::wstring detail;        ///< First missing symbol when Incompatible.
};

struct Request {
    std::wstring folder;        ///< Folder of codeblocks.exe.
    Scope scope = Scope::JustMe;
    std::wstring theme;         ///< Theme id to start with; empty keeps the current one.
};

// locate.cpp
std::vector<std::wstring> FindCodeBlocks();          ///< Every installation worth offering, best first.
Candidate Inspect(const std::wstring& path);         ///< Accepts the folder or codeblocks.exe itself.
bool IsRunning(const std::wstring& folder);
/// Asks Code::Blocks to close (it will offer to save) and waits. False when it is still open.
bool CloseCodeBlocks(const std::wstring& folder, DWORD timeout);

// install.cpp
struct Files { std::wstring library, resources; };
Files TargetFiles(const std::wstring& folder, Scope scope);
bool IsInstalled(const std::wstring& folder, Scope scope);
// The first of each pair may run elevated; the second always runs as the person installing.
bool InstallFiles(const Request& request, std::wstring& error);
void FinishInstall(const Request& request);
bool RemoveFiles(const std::wstring& folder, Scope scope, std::wstring& error);
void FinishRemove();
std::wstring MissingSymbol(const std::wstring& folder);
bool CanWrite(const std::wstring& folder);            ///< False means Windows will ask for permission.
std::string Resource(int id);

// helpers
std::wstring Join(const std::wstring& a, const std::wstring& b);
bool Exists(const std::wstring& path);
std::wstring Environment(const wchar_t* name);
std::wstring WindowsMessage(DWORD error);
bool French();
inline const wchar_t* Tr(const wchar_t* english, const wchar_t* french) { return French() ? french : english; }

// Resource ids, see setup.rc.
enum { IDR_LIBRARY = 101, IDR_RESOURCES = 102, IDR_THEME = 200 };
