#pragma once

#include "java/Type.h"
#include "platform/Mutex.h"

#include <atomic>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Minecraft;
class PlatformThread;

// Restores premium Minecraft skins by username (Mojang profile + texture URL)
// for the local player and other players in a multiplayer session. Downloads
// run on a worker thread, results are cached on disk, and the main thread
// applies 64x64 modern skins with the right slim/classic model (or 64x32
// legacy skins with the classic model).
class SkinRestorer
{
public:
    static SkinRestorer &instance();

    struct Status
    {
        bool supported = false;
        bool masterEnabled = false;
        bool preferPremium = false;
        bool selfResolved = false;
        bool selfPending = false;
        bool selfNegative = false;
        bool selfModern = false;
        bool selfSlim = false;
        int selfWidth = 0;
        int selfHeight = 0;
        bool selfApplied = false;
        int restoredPlayers = 0;
        int pendingCount = 0;
        int cacheCount = 0;
        std::string selfError;
    };

    bool platformSupported() const;
    void tick(Minecraft *mc, bool inMultiplayerSession, bool masterEnabled, bool preferPremium);
    void requestImmediate();
    void requestRefresh();
    void revertAll(Minecraft *mc);
    void shutdown();
    Status status(const std::string &selfUsername) const;

private:
    struct Entry
    {
        std::string key;
        std::string lookupName;
        std::string displayName;
        bool loaded = false;
        bool found = false;
        bool modern = false;
        bool slim = false;
        int width = 0;
        int height = 0;
        std::string rawPath;
        std::string error;
        long long fetchedAtMs = 0;
        long long nextAttemptMs = 0;
        bool queued = false;
        bool inFlight = false;
        bool attempted = false;
    };

    struct FetchResult
    {
        std::string key;
        std::string username;
        bool success = false;
        bool notFound = false;
        bool slim = false;
        int width = 0;
        int height = 0;
        std::vector<unsigned char> png;
        std::string error;
    };

    SkinRestorer();
    ~SkinRestorer();

    void ensureInit();
    void processWorker();
    void drainResults();
    void startWorkerIfNeeded();
    void applyToPlayers(Minecraft *mc);
    bool isRestoredPath(const std::string &texturePath) const;
    Entry &entryFor(const std::string &username);
    void loadEntryFromDisk(Entry &entry);
    void storeResult(const FetchResult &result);
    std::string metaPathFor(const std::string &key) const;
    std::string pngPathFor(const std::string &key) const;

    static void *workerEntry(void *argument);
    void runWorker();

    bool m_initialized = false;
    std::string m_cacheDir;
    std::string m_rawPrefix;

    bool m_active = false;
    bool m_masterEnabled = false;
    bool m_preferPremium = false;
    bool m_refreshRequested = false;

    std::unordered_map<std::string, Entry> m_entries;
    std::vector<std::string> m_waiting;
    std::vector<std::string> m_workerBatch;
    std::vector<std::string> m_workerNames;

    PlatformThread *m_worker = nullptr;
    std::atomic<bool> m_working{false};
    std::atomic<bool> m_cancel{false};

    std::vector<FetchResult> m_results;
    PlatformMutex m_resultMutex;

    int m_restoredPlayers = 0;
    bool m_selfApplied = false;

    static std::string lowerAscii(const std::string &text);
    static bool validUsername(const std::string &text);
};
