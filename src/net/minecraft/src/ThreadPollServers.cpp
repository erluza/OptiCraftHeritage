#include "ThreadPollServers.h"

#include <chrono>
#include <cstddef>
#include <thread>

#include "GuiMultiplayer.h"
#include "ServerNBTStorage.h"
#include "java/System.h"

void ThreadPollServers::start(const std::shared_ptr<ServerNBTStorage> &server)
{
#if defined(WII_PLATFORM) || defined(PS2_PLATFORM)
    // Inline on the caller: both consoles drive the list from the game
    // loop and their connects answer within bounded waits. The 3DS shares
    // the schedule (one in flight, the retry ladder below) but not this
    // half -- its single-core game thread must not absorb a row's DNS or
    // handshake, so each poll keeps its detached worker.
    run(server);
#else
    std::thread(&ThreadPollServers::run, server).detach();
#endif
}

void ThreadPollServers::run(std::shared_ptr<ServerNBTStorage> server)
{
    if (server == nullptr)
    {
        GuiMultiplayer::decrementThreadsPending();
        return;
    }

    try
    {
        const auto startTime = std::chrono::steady_clock::now();
        GuiMultiplayer::pollServer(server);
        const auto endTime = std::chrono::steady_clock::now();
        const long_t latency = (long_t)std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();
        std::lock_guard<std::mutex> guard(server->stateMutex);
#if defined(PS2_PLATFORM)
        // One attempt per row, per list, on the PS2: this poll runs inline
        // on the render thread (start()), so an automatic retry would freeze
        // the game again within seconds -- the old 5-second ladder did
        // exactly that and kept re-blocking the network the player was
        // about to join through. A miss already wrote lag -1 and the
        // "Can't reach server" line; Refresh (a new list) is the explicit
        // way to re-arm a row.
        if (server->lag != -1)
            server->lag = latency;
        server->nextPollTime = 0;
        server->pollRetryCount = 0;
#elif defined(CTR_PLATFORM)
        // The retry ladder: a failed row re-polls every 5 s, three times,
        // then stands down until the player refreshes the list (a new
        // GuiMultiplayer re-polls everything). On the 3DS this is what
        // keeps a dead row from re-arming a handshake -- and re-claiming
        // the shared soc:U session -- forever.
        if (server->lag == -1)
        {
            if (server->pollRetryCount < 3)
            {
                ++server->pollRetryCount;
                server->nextPollTime = System::currentTimeMillis() + 5000;
            }
            else
                server->nextPollTime = 0;
        }
        else
        {
            server->lag = latency;
            server->nextPollTime = 0;
            server->pollRetryCount = 0;
        }
#else
        // -1 means the poll already diagnosed a failure; overwriting it
        // with the elapsed time (as this used to, unconditionally) turned
        // every failed ping into a fake sub-second lag reading.
        if (server->lag != -1)
            server->lag = latency;
#endif
    }
    catch (...)
    {
        std::lock_guard<std::mutex> guard(server->stateMutex);
        server->lag = -1;
        server->motd = "\xC2\xA7" "4Can't reach server";
        server->playerCount.clear();
        server->playerNames.clear();
        ++server->playerNamesRevision;
#if defined(PS2_PLATFORM)
        server->nextPollTime = 0;
        server->pollRetryCount = 0;
#elif defined(CTR_PLATFORM)
        if (server->pollRetryCount < 3)
        {
            ++server->pollRetryCount;
            server->nextPollTime = System::currentTimeMillis() + 5000;
        }
        else
            server->nextPollTime = 0;
#endif
    }

    // Keep a short session-local trail for the Server Information screen.
    // The vector lives under the same mutex as the poll fields, and the
    // oldest entry is dropped once the bounded window is full.
    {
        std::lock_guard<std::mutex> guard(server->stateMutex);
        ServerActivityEntry entry;
        entry.timestamp = System::currentTimeMillis();
        entry.latency = server->lag;
        entry.playerCount = server->playerCount;
        server->activity.push_back(entry);
        if (server->activity.size() > ServerNBTStorage::kMaxActivityEntries)
        {
            server->activity.erase(server->activity.begin(),
                server->activity.begin() +
                    static_cast<std::ptrdiff_t>(server->activity.size() - ServerNBTStorage::kMaxActivityEntries));
        }
    }

    GuiMultiplayer::decrementThreadsPending();
}
