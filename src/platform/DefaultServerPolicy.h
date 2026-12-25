#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace DefaultServerPolicy
{
inline constexpr const char *kDefaultServerName = "OCH Survival Server";
inline constexpr const char *kDefaultServerHost = "wambaes.zentexnode.com:8116";

/// Returns a trimmed, ASCII-lowercased copy of @p value for case-insensitive
/// host:port comparison.
inline std::string normalizeHost(std::string_view value)
{
    std::size_t begin = 0;
    std::size_t end = value.size();
    while (begin < end && static_cast<unsigned char>(value[begin]) <= ' ')
        ++begin;
    while (end > begin && static_cast<unsigned char>(value[end - 1]) <= ' ')
        --end;

    std::string normalized;
    normalized.reserve(end - begin);
    for (std::size_t i = begin; i < end; ++i)
    {
        const unsigned char ch = static_cast<unsigned char>(value[i]);
        normalized.push_back(static_cast<char>(std::tolower(ch)));
    }
    return normalized;
}

/// True when @p host matches the hardcoded default server host (case-insensitive,
/// ignoring surrounding whitespace).
inline bool isDefaultServerHost(std::string_view host)
{
    return normalizeHost(host) == kDefaultServerHost;
}

/// Ensures the default server entry is present at index 0 of @p entries
/// for both brand-new saves and pre-existing servers.dat lists. If an entry
/// matching kDefaultServerHost already exists, it is promoted to index 0
/// without duplicating it or overwriting user-edited fields; otherwise a fresh
/// default entry is created and inserted at the front.
template <typename EntryPtr, typename MakeEntryFn, typename GetHostFn>
void ensureDefaultServer(std::vector<EntryPtr> &entries, MakeEntryFn makeDefaultEntry, GetHostFn getHost)
{
    auto it = std::find_if(entries.begin(), entries.end(), [&](const EntryPtr &entry) {
        return entry != nullptr && isDefaultServerHost(getHost(entry));
    });

    if (it == entries.end())
    {
        entries.insert(entries.begin(), makeDefaultEntry());
    }
    else if (it != entries.begin())
    {
        std::rotate(entries.begin(), it, it + 1);
    }
}
} // namespace DefaultServerPolicy
