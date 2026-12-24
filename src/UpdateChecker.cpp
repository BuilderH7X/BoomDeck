#include "UpdateChecker.h"
#include "Types.h"
#include "json.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cctype>
#include <vector>

using json = nlohmann::json;

namespace bd {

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
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void UpdateChecker::start() {
    if (m_checking.load()) return;
    if (m_thread.joinable()) {
        m_thread.join();
    }
    m_checking.store(true);
    m_done.store(false);
    m_hasUpdate.store(false);
    m_failed.store(false);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_latestTag.clear();
        m_htmlUrl.clear();
    }
    m_thread = std::thread([this]() { run(); });
}

std::string UpdateChecker::latestTag() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_latestTag;
}

std::string UpdateChecker::htmlUrl() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_htmlUrl;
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
            if (!tag.empty()) {
                {
                    std::lock_guard<std::mutex> lock(m_mutex);
                    m_latestTag = tag;
                    m_htmlUrl = url;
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

} // namespace bd
