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

    // Downloads the latest release zip and launches an in-place updater script.
    void startInstall(const std::string& appDir);

    bool isChecking() const { return m_checking.load(); }
    bool done() const { return m_done.load(); }
    bool hasUpdate() const { return m_hasUpdate.load(); }
    bool failed() const { return m_failed.load(); }

    bool isDownloading() const { return m_downloading.load(); }
    bool installReady() const { return m_installReady.load(); }
    bool installFailed() const { return m_installFailed.load(); }
    float downloadProgress() const { return m_dlProgress.load(); }

    std::string latestTag() const;
    std::string htmlUrl() const;
    std::string releaseNotes() const;
    std::string assetUrl() const;
    std::string installError() const;

    // Returns true if remote > current (strips optional leading 'v', compares dot-separated ints).
    static bool isNewerVersion(const std::string& remoteTag, const std::string& currentVer);

private:
    void run();
    void runInstall(std::string appDir, std::string url);

    std::thread m_thread;
    std::thread m_dlThread;
    std::atomic<bool> m_checking{false};
    std::atomic<bool> m_done{false};
    std::atomic<bool> m_hasUpdate{false};
    std::atomic<bool> m_failed{false};

    std::atomic<bool> m_downloading{false};
    std::atomic<bool> m_installReady{false};
    std::atomic<bool> m_installFailed{false};
    std::atomic<float> m_dlProgress{0.0f};

    mutable std::mutex m_mutex;
    std::string m_latestTag;
    std::string m_htmlUrl;
    std::string m_releaseNotes;
    std::string m_assetUrl;
    std::string m_installError;
};

} // namespace bd
