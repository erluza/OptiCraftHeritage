#ifdef PS2_PLATFORM

#include "platform/Log.h"
#include "ps2/storage/save/Ps2MemoryCardFileSystem.h"
#include "ps2/storage/save/Ps2MemoryCardPolicy.h"
#include "platform/storage/PathUtils.h"
#include "platform/storage/PosixFileSystem.h"

#include <cstdio>
#include <cstring>
#include <cstdint>
#include <limits>
#include <mutex>

#include <fcntl.h>
#include <libmc.h>
#include <unistd.h>

// See the matching comment in Ps2MemoryCard.cpp: mcOpen()'s mode argument goes
// to the IOP mc driver's own protocol, not to EE-side newlib's fcntl.h values,
// and the two disagree on O_RDONLY/O_WRONLY/O_RDWR (O_CREAT and O_TRUNC happen
// to match). A read-only mcOpen() built from newlib's O_RDONLY (0) requests no
// access at all, and mcRead() then denies it -- every readFile()/exists() call
// in this file goes through FIO_O_RDONLY, so this is why a world could be
// written and never read back.
#define MC_MODE_RDONLY 0x0001
#define MC_MODE_WRONLY 0x0002
#define MC_MODE_RDWR   0x0003
#define MC_MODE_CREAT  0x0200
#define MC_MODE_TRUNC  0x0400

#ifndef MC_O_CREAT_FILE
#define MC_O_CREAT_FILE (MC_MODE_CREAT | MC_MODE_RDWR | MC_MODE_TRUNC)
#endif
#ifndef FIO_O_RDONLY
#define FIO_O_RDONLY MC_MODE_RDONLY
#endif

namespace
{
    std::recursive_mutex s_mcIoMutex;
    unsigned char s_bounce[16384] __attribute__((aligned(64)));
    sceMcTblGetDir s_dirEntries[48] __attribute__((aligned(64)));
    bool s_partialDirRead = false;
    bool s_lastWriteInsufficientSpace = false;

    int mcWait()
    {
        int command = 0;
        int result = -1;
        mcSync(0, &command, &result);
        return result;
    }

    int callMcWait(int request)
    {
        if (request < 0)
            return request;
        return mcWait();
    }

    std::string toCardPath(const std::string& path)
    {
        return Ps2MemoryCardPolicy::toCardPath(path);
    }

    bool queryCardInfoUnlocked(int& outType, int& outFreeClusters, int& outFormat, int& outResult)
    {
        outType = 0;
        outFreeClusters = 0;
        outFormat = 0;
        outResult = -100;
        const int req = mcGetInfo(0, 0, &outType, &outFreeClusters, &outFormat);
        if (req < 0)
            return false;
        outResult = mcWait();
        if (outResult == -1)
        {
            const int req2 = mcGetInfo(0, 0, &outType, &outFreeClusters, &outFormat);
            if (req2 >= 0)
                outResult = mcWait();
        }
        return true;
    }

    std::int64_t queryFreeBytesUnlocked()
    {
        int type = 0;
        int freeClusters = 0;
        int format = 0;
        int result = -100;
        if (!queryCardInfoUnlocked(type, freeClusters, format, result))
            return -1;
        if (result == 0 || result == -1)
            return static_cast<std::int64_t>(freeClusters) * static_cast<std::int64_t>(Ps2MemoryCardPolicy::kClusterBytes);
        return -1;
    }

    bool dirExistsUnlocked(const std::string& cardPath)
    {
        if (cardPath.empty() || cardPath == "/")
        {
            int type = 0;
            int freeClusters = 0;
            int format = 0;
            int result = -100;
            return queryCardInfoUnlocked(type, freeClusters, format, result) && (result == 0 || result == -1);
        }

        std::memset(&s_dirEntries[0], 0, sizeof(s_dirEntries[0]));
        const int req = mcGetDir(0, 0, cardPath.c_str(), 0, 1, &s_dirEntries[0]);
        const int count = callMcWait(req);
        return count > 0 && (s_dirEntries[0].AttrFile & MC_ATTR_SUBDIR) != 0;
    }

    std::int64_t getFileSizeCardPathUnlocked(const std::string& cardPath)
    {
        const int fd = callMcWait(mcOpen(0, 0, cardPath.c_str(), FIO_O_RDONLY));
        if (fd < 0)
            return -1;
        const int size = callMcWait(mcSeek(fd, 0, SEEK_END));
        callMcWait(mcClose(fd));
        return size >= 0 ? static_cast<std::int64_t>(size) : -1;
    }

    bool writeRawCardFileUnlocked(const std::string& cardPath, const void* data, std::size_t length)
    {
        const int fd = callMcWait(mcOpen(0, 0, cardPath.c_str(), MC_O_CREAT_FILE));
        if (fd < 0)
            return false;

        bool ok = true;
        const unsigned char* source = static_cast<const unsigned char*>(data);
        std::size_t remaining = length;
        while (remaining > 0)
        {
            const std::size_t count = remaining < sizeof(s_bounce) ? remaining : sizeof(s_bounce);
            std::memcpy(s_bounce, source, count);
            const int result = callMcWait(mcWrite(fd, s_bounce, static_cast<int>(count)));
            if (result != static_cast<int>(count))
            {
                ok = false;
                break;
            }
            source += count;
            remaining -= count;
        }

        callMcWait(mcFlush(fd));
        callMcWait(mcClose(fd));
        if (!ok)
            callMcWait(mcDelete(0, 0, cardPath.c_str()));
        return ok;
    }

    bool mkdirCardPath(const std::string& cardPath)
    {
        if (cardPath.empty() || cardPath == "/")
            return true;
        std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
        for (std::size_t i = 1; i <= cardPath.size(); ++i)
        {
            if (i != cardPath.size() && cardPath[i] != '/')
                continue;

            const std::string directory = cardPath.substr(0, i);
            if (directory.empty() || directory == "/")
                continue;
            const int result = callMcWait(mcMkDir(0, 0, directory.c_str()));
            if (result < 0 && !dirExistsUnlocked(directory))
            {
                MC_LOG_ERROR("save", "[PS2] mc_mkdir '%s' failed (%d)\n", directory.c_str(), result);
                return false;
            }
        }
        return true;
    }

    bool readCardPathUnlocked(const std::string& cardPath, std::vector<unsigned char>& out)
    {
        out.clear();
        const int fd = callMcWait(mcOpen(0, 0, cardPath.c_str(), FIO_O_RDONLY));
        if (fd < 0)
            return false;

        // Read sequentially from the initial file position. Extra seek operations are
        // unnecessary here and less reliable across MCSERV/XMCSERV variants
        // and emulators. mcRead advances the file pointer and returns 0 at EOF.
        const std::size_t readCap = 32u * 1024u * 1024u;
        out.reserve(4096);

        bool ok = true;
        for (;;)
        {
            const int count = callMcWait(mcRead(fd, s_bounce, static_cast<int>(sizeof(s_bounce))));
            if (count < 0)
            {
                ok = false;
                break;
            }
            if (count == 0)
                break;

            const std::size_t remaining = readCap - out.size();
            if (static_cast<std::size_t>(count) > remaining)
            {
                ok = false;
                break;
            }

            out.insert(out.end(), s_bounce, s_bounce + count);
        }

        callMcWait(mcClose(fd));
        if (!ok)
            out.clear();
        return ok && !out.empty();
    }

    bool readWithLibMc(const std::string& path, std::vector<unsigned char>& out)
    {
        std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
        return readCardPathUnlocked(toCardPath(path), out);
    }

    bool writeWithLibMc(const std::string& path, const void* data, std::size_t length, bool append)
    {
        std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
        const std::string cardPath = toCardPath(path);
        if (!mkdirCardPath(PlatformStorage::parent(cardPath)))
            return false;

        const std::int64_t existingBytes = !append ? getFileSizeCardPathUnlocked(cardPath) : -1;
        if (!append)
        {
            const std::int64_t freeBytes = queryFreeBytesUnlocked();
            if (!Ps2MemoryCardPolicy::shouldAttemptOverwrite(freeBytes, existingBytes, length))
            {
                s_lastWriteInsufficientSpace = true;
                MC_LOG_ERROR("save", "[PS2] mc_write '%s' skipped: insufficient space (need=%u free=%lld old=%lld)\n",
                             cardPath.c_str(), static_cast<unsigned>(length),
                             static_cast<long long>(freeBytes), static_cast<long long>(existingBytes));
                return false;
            }
            s_lastWriteInsufficientSpace = false;
        }

        std::vector<unsigned char> rollbackBytes;
        if (!append && existingBytes > 0 && existingBytes <= 32768)
            readCardPathUnlocked(cardPath, rollbackBytes);

        if (!append && existingBytes >= 0)
            callMcWait(mcDelete(0, 0, cardPath.c_str()));

        const int flags = append ? (MC_MODE_CREAT | MC_MODE_RDWR) : MC_O_CREAT_FILE;
        const int fd = callMcWait(mcOpen(0, 0, cardPath.c_str(), flags));
        if (fd < 0)
        {
            if (!append && !rollbackBytes.empty())
                writeRawCardFileUnlocked(cardPath, rollbackBytes.data(), rollbackBytes.size());
            return false;
        }

        if (append)
        {
            if (callMcWait(mcSeek(fd, 0, SEEK_END)) < 0)
            {
                if (callMcWait(mcSeek(fd, 0, SEEK_SET)) < 0)
                {
                    callMcWait(mcClose(fd));
                    return false;
                }
            }
        }

        bool ok = true;
        const unsigned char* source = static_cast<const unsigned char*>(data);
        std::size_t remaining = length;
        while (remaining > 0)
        {
            const std::size_t count = remaining < sizeof(s_bounce) ? remaining : sizeof(s_bounce);
            std::memcpy(s_bounce, source, count);
            const int result = callMcWait(mcWrite(fd, s_bounce, static_cast<int>(count)));
            if (result != static_cast<int>(count))
            {
                ok = false;
                break;
            }
            source += count;
            remaining -= count;
        }

        if (callMcWait(mcFlush(fd)) < 0)
            ok = false;
        callMcWait(mcClose(fd));

        if (!ok && !append)
        {
            callMcWait(mcDelete(0, 0, cardPath.c_str()));
            if (!rollbackBytes.empty())
                writeRawCardFileUnlocked(cardPath, rollbackBytes.data(), rollbackBytes.size());
        }
        return ok;
    }

    bool writeStreamingWithLibMc(const std::string& path,
                                 const std::function<int(void* buffer, std::size_t maxLen)>& readChunk)
    {
        std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
        const std::string cardPath = toCardPath(path);
        if (!mkdirCardPath(PlatformStorage::parent(cardPath)))
            return false;

        const std::int64_t existingBytes = getFileSizeCardPathUnlocked(cardPath);
        const std::int64_t freeBytes = queryFreeBytesUnlocked();
        if (!Ps2MemoryCardPolicy::shouldAttemptStreamingWrite(freeBytes, existingBytes))
        {
            s_lastWriteInsufficientSpace = true;
            MC_LOG_ERROR("save", "[PS2] mc_write_stream '%s' skipped: insufficient space (free=%lld old=%lld)\n",
                         cardPath.c_str(), static_cast<long long>(freeBytes),
                         static_cast<long long>(existingBytes));
            return false;
        }
        s_lastWriteInsufficientSpace = false;

        if (existingBytes >= 0)
            callMcWait(mcDelete(0, 0, cardPath.c_str()));

        const int fd = callMcWait(mcOpen(0, 0, cardPath.c_str(), MC_O_CREAT_FILE));
        if (fd < 0)
            return false;

        bool ok = true;
        for (;;)
        {
            const int count = readChunk(s_bounce, sizeof(s_bounce));
            if (count < 0)
            {
                ok = false;
                break;
            }
            if (count == 0)
                break;

            const int result = callMcWait(mcWrite(fd, s_bounce, count));
            if (result != count)
            {
                ok = false;
                break;
            }
        }

        if (callMcWait(mcFlush(fd)) < 0)
            ok = false;
        callMcWait(mcClose(fd));

        if (!ok)
            callMcWait(mcDelete(0, 0, cardPath.c_str()));
        return ok;
    }
}

namespace Ps2MemoryCardFileSystem
{

bool handles(const std::string& path)
{
    return PlatformStorage::hasPrefix(path, "mc0:") || PlatformStorage::hasPrefix(path, "mc1:");
}

bool mkdirs(const std::string& path)
{
    return mkdirCardPath(toCardPath(path));
}

bool writeFile(const std::string& path, const void* data, std::size_t length)
{
    return writeWithLibMc(path, data, length, false);
}

bool appendFile(const std::string& path, const void* data, std::size_t length)
{
    return writeWithLibMc(path, data, length, true);
}

bool writeStreaming(const std::string& path,
                    const std::function<int(void* buffer, std::size_t maxLen)>& readChunk)
{
    return writeStreamingWithLibMc(path, readChunk);
}

bool readFile(const std::string& path, std::vector<unsigned char>& out)
{
    out.clear();
    if (readWithLibMc(path, out))
    {
        MC_LOG_INFO("save", "[PS2] mc_read libmc '%s' bytes=%u\n", path.c_str(), static_cast<unsigned>(out.size()));
        return true;
    }

    out.clear();
    return false;
}

std::recursive_mutex &getMcIoMutex()
{
    return s_mcIoMutex;
}

std::int64_t getFileSize(const std::string& path)
{
    std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
    const std::string cardPath = toCardPath(path);
    const int request = mcOpen(0, 0, cardPath.c_str(), FIO_O_RDONLY);
    if (request < 0)
        return -1;
    const int fd = mcWait();
    if (fd < 0)
        return -1;

    const int seekRequest = mcSeek(fd, 0, SEEK_END);
    const int size = seekRequest >= 0 ? mcWait() : -1;
    mcClose(fd);
    mcWait();
    return size >= 0 ? static_cast<std::int64_t>(size) : -1;
}

bool readFileRange(const std::string& path, std::size_t offset, void* out, std::size_t length)
{
    if ((out == nullptr && length != 0) ||
        offset > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return false;
    if (length == 0)
        return true;

    std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
    const std::string cardPath = toCardPath(path);
    const int request = mcOpen(0, 0, cardPath.c_str(), FIO_O_RDONLY);
    if (request < 0)
        return false;
    const int fd = mcWait();
    if (fd < 0)
        return false;

    const int seekRequest = mcSeek(fd, static_cast<int>(offset), SEEK_SET);
    if (seekRequest < 0 || mcWait() < 0)
    {
        mcClose(fd);
        mcWait();
        return false;
    }

    unsigned char* destination = static_cast<unsigned char*>(out);
    std::size_t remaining = length;
    bool ok = true;
    while (remaining > 0)
    {
        const std::size_t requestSize = remaining < sizeof(s_bounce) ? remaining : sizeof(s_bounce);
        const int requestRead = mcRead(fd, s_bounce, static_cast<int>(requestSize));
        const int count = requestRead >= 0 ? mcWait() : -1;
        if (count != static_cast<int>(requestSize))
        {
            ok = false;
            break;
        }

        std::memcpy(destination, s_bounce, requestSize);
        destination += requestSize;
        remaining -= requestSize;
    }

    mcClose(fd);
    mcWait();
    return ok;
}

bool exists(const std::string& path)
{
    std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
    const std::string cardPath = toCardPath(path);
    if (cardPath == "/")
        return dirExistsUnlocked(cardPath);

    const int fd = callMcWait(mcOpen(0, 0, cardPath.c_str(), FIO_O_RDONLY));
    if (fd >= 0)
    {
        callMcWait(mcClose(fd));
        return true;
    }
    // mcOpen only succeeds on regular files; world/data folders still must report true.
    return dirExistsUnlocked(cardPath);
}

bool isDirectory(const std::string& path)
{
    std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
    return dirExistsUnlocked(toCardPath(path));
}

bool removeFile(const std::string& path)
{
    std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
    const std::string cardPath = toCardPath(path);
    return callMcWait(mcDelete(0, 0, cardPath.c_str())) >= 0;
}

bool listEntries(const std::string& path, std::vector<std::string>& out)
{
    out.clear();

    std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
    const Ps2MemoryCardPolicy::DirQuery query = Ps2MemoryCardPolicy::makeDirQuery(path);
    const bool listingRoot = (query.dirPattern == "/*");
    if (listingRoot)
        s_partialDirRead = false;

    constexpr int kMaxEntriesPerCall = sizeof(s_dirEntries) / sizeof(s_dirEntries[0]);
    std::vector<std::string> rawNames;
    int batchError = 0;

    unsigned mode = 0;
    for (;;)
    {
        std::memset(s_dirEntries, 0, sizeof(s_dirEntries));
        const int count = callMcWait(mcGetDir(0, 0, query.dirPattern.c_str(), mode, kMaxEntriesPerCall, s_dirEntries));
        if (count < 0)
        {
            batchError = count;
            break;
        }
        if (count == 0)
            break;

        for (int i = 0; i < count; ++i)
        {
            const char* name = reinterpret_cast<const char*>(s_dirEntries[i].EntryName);
            if (name[0] != '\0')
                rawNames.emplace_back(name);
        }

        if (count < kMaxEntriesPerCall)
            break;
        mode = 1;
    }

    // If a root/directory FAT chain is truncated mid-list, a batched mcGetDir()
    // can fail before returning anything. Re-walk 1 entry at a time so all
    // intact worlds before the broken cluster still remain visible.
    if (batchError < 0 && !Ps2MemoryCardPolicy::isFatalCardError(batchError))
    {
        std::vector<std::string> recovered;
        unsigned singleMode = 0;
        for (int step = 0; step < 512; ++step)
        {
            std::memset(&s_dirEntries[0], 0, sizeof(s_dirEntries[0]));
            const int count = callMcWait(mcGetDir(0, 0, query.dirPattern.c_str(), singleMode, 1, &s_dirEntries[0]));
            if (count <= 0)
                break;
            const char* name = reinterpret_cast<const char*>(s_dirEntries[0].EntryName);
            if (name[0] != '\0')
                recovered.emplace_back(name);
            singleMode = 1;
        }
        if (recovered.size() >= rawNames.size())
            rawNames = std::move(recovered);
        if (listingRoot)
            s_partialDirRead = true;
        MC_LOG_WARN("save", "[PS2] mc_list '%s' batch error %d; recovered %u entries\n",
                    query.dirPattern.c_str(), batchError, static_cast<unsigned>(rawNames.size()));
    }

    out = Ps2MemoryCardPolicy::filterDirEntries(rawNames, query.subPrefix);
    if (batchError < 0 && out.empty() &&
        (Ps2MemoryCardPolicy::isFatalCardError(batchError) || batchError == -4))
    {
        return false;
    }
    return true;
}

bool hadPartialDirRead()
{
    std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
    return s_partialDirRead;
}

bool lastWriteInsufficientSpace()
{
    std::lock_guard<std::recursive_mutex> lock(s_mcIoMutex);
    return s_lastWriteInsufficientSpace;
}

} // namespace Ps2MemoryCardFileSystem

#endif // PS2_PLATFORM
