#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

// Pure policy helpers for PS2 Memory Card path flattening, directory query
// mapping, batch/recovery entry filtering, and non-destructive free-space checks.
// Kept free of PS2SDK headers so the desktop unit tests exercise the same logic.
namespace Ps2MemoryCardPolicy
{
inline constexpr std::size_t kClusterBytes = 1024;

inline std::string normalizeSlashes(const std::string& path)
{
    std::string result = path;
    for (char& c : result)
    {
        if (c == '\\')
            c = '/';
    }
    return result;
}

inline bool hasDevicePrefix(const std::string& path, const char* prefix)
{
    return prefix != nullptr && path.rfind(prefix, 0) == 0;
}

// Convert "mc0:/World/region/r.0.0.mca" (or "mc0:World/...") into the
// Memory Card path "/World/region_r.0.0.mca". Trailing slashes are stripped
// before nested separators are flattened so directory paths never gain a
// spurious trailing underscore.
inline std::string toCardPath(const std::string& path)
{
    std::string result = normalizeSlashes(path);
    if (hasDevicePrefix(result, "mc0:") || hasDevicePrefix(result, "mc1:"))
        result.erase(0, 4);
    while (result.size() > 1 && result.back() == '/')
        result.pop_back();
    if (result.empty() || result.front() != '/')
        result.insert(result.begin(), '/');

    const std::size_t separator = result.find('/', 1);
    if (separator != std::string::npos)
    {
        for (std::size_t i = separator + 1; i < result.size(); ++i)
        {
            if (result[i] == '/')
                result[i] = '_';
        }
    }
    return result;
}

struct DirQuery
{
    std::string dirPattern;
    std::string subPrefix;
};

inline DirQuery makeDirQuery(const std::string& path)
{
    DirQuery query;
    const std::string cardPath = toCardPath(path);
    std::string dirPath = cardPath;
    const std::size_t firstSlash = dirPath.find('/', 1);
    if (firstSlash != std::string::npos)
    {
        query.subPrefix = dirPath.substr(firstSlash + 1);
        while (!query.subPrefix.empty() && query.subPrefix.back() == '/')
            query.subPrefix.pop_back();
        if (!query.subPrefix.empty())
            query.subPrefix += "_";
        dirPath = dirPath.substr(0, firstSlash);
    }

    if (dirPath.empty() || dirPath.back() != '/')
        dirPath.push_back('/');
    dirPath.push_back('*');
    query.dirPattern = dirPath;
    return query;
}

inline std::vector<std::string> filterDirEntries(const std::vector<std::string>& rawEntries,
                                                 const std::string& subPrefix)
{
    std::vector<std::string> filtered;
    std::unordered_set<std::string> seen;
    filtered.reserve(rawEntries.size());
    for (const std::string& entry : rawEntries)
    {
        if (entry.empty() || entry == "." || entry == "..")
            continue;
        std::string resolved;
        if (!subPrefix.empty())
        {
            if (entry.compare(0, subPrefix.size(), subPrefix) != 0)
                continue;
            resolved = entry.substr(subPrefix.size());
        }
        else
        {
            resolved = entry;
        }
        if (resolved.empty() || !seen.insert(resolved).second)
            continue;
        filtered.push_back(std::move(resolved));
    }
    return filtered;
}

inline std::uint64_t alignToCluster(std::uint64_t bytes, std::size_t clusterBytes = kClusterBytes)
{
    if (bytes == 0 || clusterBytes == 0)
        return 0;
    const std::uint64_t unit = static_cast<std::uint64_t>(clusterBytes);
    const std::uint64_t remainder = bytes % unit;
    return remainder == 0 ? bytes : (bytes + (unit - remainder));
}

// Guard against deleting an existing file on mc0: before verifying that the
// card has enough space for the replacement (counting clusters reclaimed from
// deleting the previous copy). A negative freeBytes means space could not be
// queried and falls back to permitting the attempt.
inline bool shouldAttemptOverwrite(std::int64_t freeBytes,
                                   std::int64_t existingFileBytes,
                                   std::size_t newLength,
                                   std::size_t clusterBytes = kClusterBytes)
{
    if (freeBytes < 0 || newLength == 0)
        return true;

    const std::uint64_t reclaimed = existingFileBytes > 0
        ? alignToCluster(static_cast<std::uint64_t>(existingFileBytes), clusterBytes)
        : 0ULL;
    const std::uint64_t required = alignToCluster(static_cast<std::uint64_t>(newLength), clusterBytes);
    return (static_cast<std::uint64_t>(freeBytes) + reclaimed) >= required;
}

inline bool shouldAttemptStreamingWrite(std::int64_t freeBytes,
                                        std::int64_t existingFileBytes,
                                        std::size_t clusterBytes = kClusterBytes)
{
    if (freeBytes < 0)
        return true;
    const std::uint64_t reclaimed = existingFileBytes > 0
        ? alignToCluster(static_cast<std::uint64_t>(existingFileBytes), clusterBytes)
        : 0ULL;
    return (static_cast<std::uint64_t>(freeBytes) + reclaimed) >= static_cast<std::uint64_t>(clusterBytes);
}

// True when a negative MCMAN/mcSync result indicates an absent/unformatted card
// rather than a mid-directory chain break that single-entry recovery may scan around.
inline bool isFatalCardError(int mcResult)
{
    return mcResult == -2 || mcResult == -11 || mcResult == -12 || mcResult == -13 || mcResult == -90;
}
} // namespace Ps2MemoryCardPolicy
