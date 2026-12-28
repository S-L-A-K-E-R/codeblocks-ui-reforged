#include "sdk.h"
#include "gallery.h"
#include <wx/app.h>
#include <wx/filename.h>
#include <wx/tokenzr.h>
#include <windows.h>
#include <winhttp.h>
#include <thread>

namespace reforged {

namespace {

constexpr char Home[] = "S-L-A-K-E-R/codeblocks-ui-reforged";
constexpr size_t MostBytes = 4 * 1024 * 1024;

struct Handle {
    HINTERNET value;
    ~Handle() { if (value) WinHttpCloseHandle(value); }
    explicit operator bool() const { return value != nullptr; }
};

/// Runs on its own thread. Uses the proxy and certificates that Windows is set up with.
bool Fetch(const std::wstring& address, std::string& content)
{
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof parts;
    parts.dwHostNameLength = parts.dwUrlPathLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(address.c_str(), 0, 0, &parts))
        return false;
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength), path(parts.lpszUrlPath);
    Handle session{WinHttpOpen(L"UIReforged", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session)   // Windows before 8.1
        session.value = WinHttpOpen(L"UIReforged", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
        return false;
    WinHttpSetTimeouts(session.value, 8000, 8000, 8000, 12000);
    const Handle connection{WinHttpConnect(session.value, host.c_str(), parts.nPort, 0)};
    if (!connection)
        return false;
    const Handle request{WinHttpOpenRequest(connection.value, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)};
    DWORD status = 0, size = sizeof status;
    if (!request || !WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.value, nullptr)
        || !WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX)
        || status != 200)
        return false;
    char buffer[8192];
    for (DWORD read = 0; WinHttpReadData(request.value, buffer, sizeof buffer, &read); content.append(buffer, read)) {
        if (!read)
            return true;
        if (content.size() > MostBytes)
            return false;
    }
    return false;
}

wxString Escape(const wxString& text)
{
    wxString result;
    const wxScopedCharBuffer bytes = text.utf8_str();
    for (size_t i = 0; i < bytes.length(); ++i) {
        const unsigned char c = bytes[i];
        if (c < 128 && (isalnum(c) || c == '-' || c == '_' || c == '.'))
            result << static_cast<char>(c);
        else
            result << wxString::Format("%%%02X", c);
    }
    return result;
}

} // namespace

Gallery& Gallery::Get()
{
    static Gallery gallery;
    return gallery;
}

wxString Gallery::Source()
{
    return Manager::Get()->GetConfigManager("reforged")->Read("/gallery", Home);
}

void Gallery::Load(std::function<void()> done)
{
    *m_done = std::move(done);
    if (m_state == Loading)
        return;
    m_state = Loading;
    const wxString source = Source();
    const std::wstring address = (source.Contains("://") ? source : "https://raw.githubusercontent.com/" + source + "/gallery/themes.txt").ToStdWstring();
    // The library stays in memory once it has a thread of its own.
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&Fetch), &module);
    std::thread([this, address] {
        auto content = std::make_shared<std::string>();
        const bool fine = Fetch(address, *content);
        if (Manager::IsAppShuttingDown() || !wxTheApp)
            return;
        wxTheApp->CallAfter([this, content, fine] {
            m_state = fine ? Ready : Failed;
            if (fine)
                Read(wxString::FromUTF8(content->data(), content->size()));
            if (*m_done)
                (*m_done)();
        });
    }).detach();
}

void Gallery::Read(const wxString& text)
{
    // "=== file-name", then the theme as it is in the file, for every theme.
    m_themes.clear();
    wxString id, source;
    const auto finish = [&] {
        Theme theme;
        if (!id.empty() && Library::Parse("gallery-" + id, source, theme))
            m_themes.push_back(theme);
        source.clear();
    };
    wxStringTokenizer lines(text, "\n");
    while (lines.HasMoreTokens()) {
        const wxString line = lines.GetNextToken();
        if (line.StartsWith("=== ")) {
            finish();
            id = line.Mid(4).Trim();
        } else {
            source << line << '\n';
        }
    }
    finish();
}

wxString Gallery::ShareAddress(const Theme& theme)
{
    const wxString source = Source();
    if (source.Contains("://"))
        return wxString();
    // GitHub makes the copy of the project and the pull request that a contribution needs.
    return "https://github.com/" + source + "/new/main/community?filename=" + Escape(wxFileName(theme.path).GetFullName()) + "&value=" + Escape(Library::Source(theme));
}

} // namespace reforged
