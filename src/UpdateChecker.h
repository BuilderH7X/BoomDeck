#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace bd {

class UpdateChecker {
public:
    UpdateChecker() = default;
    ~UpdateChecker();

    UpdateChecker(const UpdateChecker&) = delete;
    UpdateChecker& operator=(const UpdateChecker&) = delete;

    // Starts (or restarts) a non-blocking check against GitHub Releases.
    void start();

    bool isChecking() const { return m_checking.load(); }
    bool done() const { return m_done.load(); }
    bool hasUpdate() const { return m_hasUpdate.load(); }
    bool failed() const { return m_failed.load(); }

    std::string latestTag() const;
    std::string htmlUrl() const;

    // Returns true if remote > current (strips optional leading 'v', compares dot-separated ints).
    static bool isNewerVersion(const std::string& remoteTag, const std::string& currentVer);

private:
    void run();

    std::thread m_thread;
    std::atomic<bool> m_checking{false};
    std::atomic<bool> m_done{false};
    std::atomic<bool> m_hasUpdate{false};
    std::atomic<bool> m_failed{false};

    mutable std::mutex m_mutex;
    std::string m_latestTag;
    std::string m_htmlUrl;
};

} // namespace bd
