#pragma once

#include <string>

namespace hud {

struct UpdateInfo {
    bool checked = false;
    bool networkError = false;
    bool updateAvailable = false;
    std::wstring currentVersion;
    std::wstring latestVersion;
    std::wstring releaseUrl;
    std::wstring installerUrl;
};

// Synchronously queries GitHub Releases API for latest version (run on background thread).
bool CheckForGitHubUpdate(UpdateInfo& out);

// Downloads IslandPerfHud-Setup.exe (if available) to %TEMP% and launches it,
// or opens the GitHub Release page in the default browser.
// Returns true if installer was launched (caller may exit so update replaces .exe cleanly).
bool LaunchUpdateAction(const UpdateInfo& info, bool& launchedInstaller);

// Semantic version comparison (returns >0 if a > b, 0 if equal, <0 if a < b).
int CompareSemVer(const std::wstring& a, const std::wstring& b);

} // namespace hud
