#include "UpdateChecker.h"
#include "Types.h"
#include "json.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <objbase.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace bd {

static std::wstring UpdUtf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(sz > 0 ? sz - 1 : 0, L'\0');
    if (sz > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), sz);
    return out;
}

static std::vector<int> ParseVersionParts(const std::string& raw) {
    std::string s = raw;
    if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s.erase(s.begin());
    std::vector<int> parts;
    size_t i = 0;
    while (i < s.size() && parts.size() < 4) {
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) break;
        int val = 0;
        while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) {
            val = val * 10 + (s[i] - '0');
            ++i;
        }
        parts.push_back(val);
        if (i < s.size() && s[i] == '.') ++i;
        else break;
    }
    return parts;
}

bool UpdateChecker::isNewerVersion(const std::string& remoteTag, const std::string& currentVer) {
    auto r = ParseVersionParts(remoteTag);
    auto c = ParseVersionParts(currentVer);
    if (r.empty() || c.empty()) return false;
    size_t n = std::max(r.size(), c.size());
    r.resize(n, 0);
    c.resize(n, 0);
    for (size_t i = 0; i < n; ++i) {
        if (r[i] != c[i]) return r[i] > c[i];
    }
    return false;
}

UpdateChecker::~UpdateChecker() {
    if (m_thread.joinable()) m_thread.join();
    if (m_dlThread.joinable()) m_dlThread.join();
}

void UpdateChecker::start() {
    if (m_checking.load()) return;
    if (m_thread.joinable()) m_thread.join();
    m_checking.store(true);
    m_done.store(false);
    m_hasUpdate.store(false);
    m_failed.store(false);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_latestTag.clear();
        m_htmlUrl.clear();
        m_releaseNotes.clear();
        m_assetUrl.clear();
    }
    m_thread = std::thread([this]() { run(); });
}

void UpdateChecker::startInstall(const std::string& appDir) {
    if (m_downloading.load() || m_installReady.load()) return;
    std::string url = assetUrl();
    if (url.empty()) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_installError = "No Windows zip asset found on this release.";
        m_installFailed.store(true);
        return;
    }
    if (m_dlThread.joinable()) m_dlThread.join();
    m_downloading.store(true);
    m_installReady.store(false);
    m_installFailed.store(false);
    m_dlProgress.store(0.0f);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_installError.clear();
    }
    m_dlThread = std::thread([this, appDir, url]() { runInstall(appDir, url); });
}

std::string UpdateChecker::latestTag() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_latestTag;
}

std::string UpdateChecker::htmlUrl() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_htmlUrl;
}

std::string UpdateChecker::releaseNotes() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_releaseNotes;
}

std::string UpdateChecker::assetUrl() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_assetUrl;
}

std::string UpdateChecker::installError() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_installError;
}

void UpdateChecker::run() {
    bool ok = false;
    std::string body;

    HINTERNET hSession = WinHttpOpen(L"BoomDeck",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (hSession) {
        WinHttpSetTimeouts(hSession, 4000, 4000, 4000, 4000);
        HINTERNET hConnect = WinHttpConnect(hSession, L"api.github.com",
                                            INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (hConnect) {
            HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET",
                                                L"/repos/BuilderH7X/BoomDeck/releases/latest",
                                                nullptr, WINHTTP_NO_REFERER,
                                                WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                WINHTTP_FLAG_SECURE);
            if (hReq) {
                const wchar_t* headers = L"User-Agent: BoomDeck\r\nAccept: application/vnd.github+json\r\n";
                if (WinHttpSendRequest(hReq, headers, static_cast<DWORD>(-1L),
                                       WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                    WinHttpReceiveResponse(hReq, nullptr)) {
                    DWORD statusCode = 0;
                    DWORD statusSize = sizeof(statusCode);
                    if (WinHttpQueryHeaders(hReq,
                                            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                            WINHTTP_HEADER_NAME_BY_INDEX,
                                            &statusCode, &statusSize,
                                            WINHTTP_NO_HEADER_INDEX) &&
                        statusCode == 200) {
                        DWORD avail = 0;
                        while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                            if (body.size() > 256 * 1024) break;
                            std::string chunk(avail, '\0');
                            DWORD read = 0;
                            if (!WinHttpReadData(hReq, chunk.data(), avail, &read) || read == 0) break;
                            chunk.resize(read);
                            body += chunk;
                        }
                        ok = !body.empty();
                    }
                }
                WinHttpCloseHandle(hReq);
            }
            WinHttpCloseHandle(hConnect);
        }
        WinHttpCloseHandle(hSession);
    }

    if (ok) {
        auto parsed = json::parse(body, nullptr, false);
        if (parsed.is_object()) {
            std::string tag = parsed.value("tag_name", "");
            std::string url = parsed.value("html_url", "");
            std::string notes = parsed.value("body", "");
            std::string zipUrl;
            if (parsed.contains("assets") && parsed["assets"].is_array()) {
                for (const auto& a : parsed["assets"]) {
                    std::string name = a.value("name", "");
                    std::string dl = a.value("browser_download_url", "");
                    std::string lower = name;
                    std::transform(lower.begin(), lower.end(), lower.begin(),
                                   [](unsigned char ch) { return (char)std::tolower(ch); });
                    if (lower.size() > 4 && lower.substr(lower.size() - 4) == ".zip" && !dl.empty()) {
                        zipUrl = dl;
                        if (lower.find("win64") != std::string::npos) break;
                    }
                }
            }
            if (!tag.empty()) {
                {
                    std::lock_guard<std::mutex> lock(m_mutex);
                    m_latestTag = tag;
                    m_htmlUrl = url;
                    m_releaseNotes = notes;
                    m_assetUrl = zipUrl;
                }
                m_hasUpdate.store(isNewerVersion(tag, kAppVersion));
                m_failed.store(false);
                m_done.store(true);
                m_checking.store(false);
                return;
            }
        }
    }

    m_failed.store(true);
    m_done.store(true);
    m_checking.store(false);
}

void UpdateChecker::runInstall(std::string appDir, std::string url) {
    auto fail = [&](const std::string& msg) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_installError = msg;
        }
        m_installFailed.store(true);
        m_downloading.store(false);
    };

    std::wstring urlW = UpdUtf8ToWide(url);
    URL_COMPONENTSW uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[2048]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(urlW.c_str(), 0, 0, &uc)) {
        fail("Invalid download URL.");
        return;
    }

    wchar_t tempDirW[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDirW);
    fs::path tempDir(tempDirW);
    fs::path zipPath = tempDir / "BoomDeck_update.zip";
    fs::path stageDir = tempDir / "boomdeck_upd_stage";
    fs::path batPath = tempDir / "boomdeck_updater.bat";

    bool downloaded = false;
    HINTERNET hSession = WinHttpOpen(L"BoomDeck",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (hSession) {
        WinHttpSetTimeouts(hSession, 8000, 8000, 15000, 30000);
        DWORD redirPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
        WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redirPolicy, sizeof(redirPolicy));
        HINTERNET hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
        if (hConnect) {
            DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
            HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", path,
                                                nullptr, WINHTTP_NO_REFERER,
                                                WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
            if (hReq) {
                const wchar_t* headers = L"User-Agent: BoomDeck\r\n";
                if (WinHttpSendRequest(hReq, headers, static_cast<DWORD>(-1L),
                                       WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                    WinHttpReceiveResponse(hReq, nullptr)) {
                    DWORD statusCode = 0;
                    DWORD statusSize = sizeof(statusCode);
                    if (WinHttpQueryHeaders(hReq,
                                            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                            WINHTTP_HEADER_NAME_BY_INDEX,
                                            &statusCode, &statusSize,
                                            WINHTTP_NO_HEADER_INDEX) &&
                        statusCode == 200) {
                        DWORD contentLen = 0;
                        DWORD clSize = sizeof(contentLen);
                        WinHttpQueryHeaders(hReq,
                                            WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                            WINHTTP_HEADER_NAME_BY_INDEX,
                                            &contentLen, &clSize,
                                            WINHTTP_NO_HEADER_INDEX);

                        std::ofstream out(zipPath, std::ios::binary | std::ios::trunc);
                        if (out) {
                            DWORD totalRead = 0;
                            DWORD avail = 0;
                            while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                                std::vector<char> buf(avail);
                                DWORD read = 0;
                                if (!WinHttpReadData(hReq, buf.data(), avail, &read) || read == 0) break;
                                out.write(buf.data(), read);
                                totalRead += read;
                                if (contentLen > 0) {
                                    m_dlProgress.store(std::clamp(static_cast<float>(totalRead) / static_cast<float>(contentLen), 0.f, 1.f));
                                }
                            }
                            out.close();
                            downloaded = (totalRead > 1024);
                        }
                    }
                }
                WinHttpCloseHandle(hReq);
            }
            WinHttpCloseHandle(hConnect);
        }
        WinHttpCloseHandle(hSession);
    }

    if (!downloaded) {
        fail("Download failed. Try opening GitHub instead.");
        return;
    }

    // Write in-place updater script: waits for current PID to exit, removes old exe,
    // copies new exe + assets into the exact same folder (preserving boomdeck_data.json,
    // sounds\, covers\), relaunches BoomDeck.exe, and deletes temp files + itself.
    DWORD myPid = GetCurrentProcessId();
    std::ofstream bat(batPath, std::ios::trunc);
    if (!bat) {
        fail("Could not create updater script.");
        return;
    }
    bat << "@echo off\r\n"
        << "setlocal\r\n"
        << "set \"PID=" << myPid << "\"\r\n"
        << "set \"ZIP=" << zipPath.string() << "\"\r\n"
        << "set \"STAGE=" << stageDir.string() << "\"\r\n"
        << "set \"APPDIR=" << appDir << "\"\r\n"
        << ":waitloop\r\n"
        << "tasklist /FI \"PID eq %PID%\" 2>nul | find \"%PID%\" >nul\r\n"
        << "if not errorlevel 1 (\r\n"
        << "  timeout /t 1 /nobreak >nul\r\n"
        << "  goto waitloop\r\n"
        << ")\r\n"
        << "if exist \"%STAGE%\" rmdir /s /q \"%STAGE%\"\r\n"
        << "powershell -NoProfile -ExecutionPolicy Bypass -Command \"Expand-Archive -Path '%ZIP%' -DestinationPath '%STAGE%' -Force\"\r\n"
        << "if exist \"%STAGE%\\BoomDeck.exe\" (\r\n"
        << "  if exist \"%APPDIR%\\BoomDeck.exe\" del /f /q \"%APPDIR%\\BoomDeck.exe\"\r\n"
        << "  copy /y \"%STAGE%\\BoomDeck.exe\" \"%APPDIR%\\BoomDeck.exe\" >nul\r\n"
        << ")\r\n"
        << "if exist \"%STAGE%\\assets\" xcopy /y /e /i /q \"%STAGE%\\assets\" \"%APPDIR%\\assets\" >nul\r\n"
        << "if exist \"%STAGE%\\README.md\" copy /y \"%STAGE%\\README.md\" \"%APPDIR%\\README.md\" >nul\r\n"
        << "if exist \"%STAGE%\\LICENSE\" copy /y \"%STAGE%\\LICENSE\" \"%APPDIR%\\LICENSE\" >nul\r\n"
        << "if exist \"%ZIP%\" del /f /q \"%ZIP%\"\r\n"
        << "if exist \"%STAGE%\" rmdir /s /q \"%STAGE%\"\r\n"
        << "start \"\" \"%APPDIR%\\BoomDeck.exe\"\r\n"
        << "(goto) 2>nul & del \"%~f0\"\r\n";
    bat.close();

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    HINSTANCE res = ShellExecuteW(nullptr, L"open", batPath.c_str(), nullptr, tempDirW, SW_HIDE);
    CoUninitialize();
    if (reinterpret_cast<INT_PTR>(res) <= 32) {
        fail("Failed to launch updater script.");
        return;
    }

    m_dlProgress.store(1.0f);
    m_downloading.store(false);
    m_installReady.store(true);
}

} // namespace bd
