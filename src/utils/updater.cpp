#include "updater.h"
#include "../version.h"

#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <fstream>
#include <vector>
#include <array>

namespace hud {

namespace {

std::wstring Utf8ToW(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

std::string ExtractJsonString(const std::string& json, const std::string& key, size_t startPos = 0) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle, startPos);
    if (pos == std::string::npos) return {};
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return {};
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return {};
    ++pos;
    std::string out;
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '\\' && pos < json.size()) {
            char n = json[pos++];
            if (n == '/' || n == '"' || n == '\\') out.push_back(n);
            else if (n == 'n') out.push_back('\n');
        } else if (c == '"') {
            break;
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string FindSetupDownloadUrl(const std::string& json) {
    size_t pos = 0;
    while (true) {
        size_t found = json.find("\"browser_download_url\"", pos);
        if (found == std::string::npos) break;
        std::string url = ExtractJsonString(json, "browser_download_url", found);
        pos = found + 22;
        if (url.find("Setup.exe") != std::string::npos || url.find("setup.exe") != std::string::npos) {
            return url;
        }
    }
    return {};
}

std::array<int, 3> ParseVer(const std::wstring& raw) {
    std::array<int, 3> v{0, 0, 0};
    size_t i = 0;
    if (!raw.empty() && (raw[0] == L'v' || raw[0] == L'V')) i = 1;
    int part = 0;
    while (i < raw.size() && part < 3) {
        if (raw[i] >= L'0' && raw[i] <= L'9') {
            v[part] = v[part] * 10 + (raw[i] - L'0');
        } else if (raw[i] == L'.') {
            ++part;
        } else {
            break;
        }
        ++i;
    }
    return v;
}

bool HttpGetToBuffer(const std::wstring& fullUrl, std::vector<char>& outData, DWORD& outStatus) {
    outData.clear();
    outStatus = 0;

    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {};
    wchar_t path[1024] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = _countof(host);
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = _countof(path);

    if (!WinHttpCrackUrl(fullUrl.c_str(), static_cast<DWORD>(fullUrl.size()), 0, &uc)) {
        return false;
    }

    HINTERNET hSession = WinHttpOpen(L"IslandPerfHud/" HUD_VERSION_STR_W,
                                     WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;

    WinHttpSetTimeouts(hSession, 5000, 6000, 8000, 15000);

    HINTERNET hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path, nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    // Follow redirects (needed for GitHub Release asset downloads via objects.githubusercontent.com)
    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

    bool ok = false;
    if (WinHttpSendRequest(hRequest, L"Accept: application/vnd.github+json\r\n", -1L, nullptr, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD statusSize = sizeof(outStatus);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &outStatus, &statusSize, WINHTTP_NO_HEADER_INDEX);

        if (outStatus >= 200 && outStatus < 300) {
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                size_t prev = outData.size();
                if (prev + avail > 64 * 1024 * 1024) break; // 64 MB safety cap
                outData.resize(prev + avail);
                DWORD readBytes = 0;
                if (!WinHttpReadData(hRequest, outData.data() + prev, avail, &readBytes)) {
                    outData.resize(prev);
                    break;
                }
                outData.resize(prev + readBytes);
            }
            ok = true;
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}

} // namespace

int CompareSemVer(const std::wstring& a, const std::wstring& b) {
    auto va = ParseVer(a);
    auto vb = ParseVer(b);
    for (int i = 0; i < 3; ++i) {
        if (va[i] != vb[i]) return (va[i] > vb[i]) ? 1 : -1;
    }
    return 0;
}

bool CheckForGitHubUpdate(UpdateInfo& out) {
    out = UpdateInfo{};
    out.currentVersion = HUD_VERSION_STR_W;
    out.releaseUrl = L"https://github.com/" HUD_GITHUB_OWNER_W L"/" HUD_GITHUB_REPO_W L"/releases/latest";

    std::wstring apiUrl = L"https://api.github.com/repos/" HUD_GITHUB_OWNER_W L"/" HUD_GITHUB_REPO_W L"/releases/latest";
    std::vector<char> body;
    DWORD status = 0;
    if (!HttpGetToBuffer(apiUrl, body, status)) {
        out.checked = true;
        out.networkError = (status != 404);
        return false;
    }

    std::string json(body.begin(), body.end());
    std::string tag = ExtractJsonString(json, "tag_name");
    std::string htmlUrl = ExtractJsonString(json, "html_url");
    std::string setupUrl = FindSetupDownloadUrl(json);

    out.checked = true;
    out.networkError = false;
    if (!tag.empty()) {
        std::wstring wtag = Utf8ToW(tag);
        if (!wtag.empty() && (wtag[0] == L'v' || wtag[0] == L'V')) {
            wtag = wtag.substr(1);
        }
        out.latestVersion = wtag;
        if (!htmlUrl.empty()) out.releaseUrl = Utf8ToW(htmlUrl);
        if (!setupUrl.empty()) out.installerUrl = Utf8ToW(setupUrl);
        out.updateAvailable = (CompareSemVer(out.latestVersion, out.currentVersion) > 0);
        return true;
    }
    return false;
}

bool LaunchUpdateAction(const UpdateInfo& info, bool& launchedInstaller) {
    launchedInstaller = false;
    if (!info.installerUrl.empty()) {
        std::vector<char> exeData;
        DWORD status = 0;
        if (HttpGetToBuffer(info.installerUrl, exeData, status) && exeData.size() > 64 * 1024) {
            wchar_t tmpDir[MAX_PATH] = {};
            GetTempPathW(MAX_PATH, tmpDir);
            std::wstring setupPath = std::wstring(tmpDir) + L"IslandPerfHud-Setup-Update.exe";
            HANDLE hf = CreateFileW(setupPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hf != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                BOOL ok = WriteFile(hf, exeData.data(), static_cast<DWORD>(exeData.size()), &written, nullptr);
                CloseHandle(hf);
                if (ok && written == exeData.size()) {
                    HINSTANCE h = ShellExecuteW(nullptr, L"open", setupPath.c_str(), L"--update", nullptr, SW_SHOWNORMAL);
                    if (reinterpret_cast<intptr_t>(h) > 32) {
                        launchedInstaller = true;
                        return true;
                    }
                }
            }
        }
    }

    // Fallback: open GitHub Release page
    std::wstring url = info.releaseUrl.empty()
        ? (L"https://github.com/" HUD_GITHUB_OWNER_W L"/" HUD_GITHUB_REPO_W L"/releases/latest")
        : info.releaseUrl;
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return true;
}

} // namespace hud
