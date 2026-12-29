#include "BuildVersion.h"

#include "GameResources.h"
#include "platform/PlatformConfig.h"
#include "platform/Storage.h"
#ifdef PS2_PLATFORM
#include "ps2/storage/assets/Ps2Assets.h"
#endif

#include <cctype>
#include <istream>
#include <memory>
#include <vector>

namespace
{
std::string trimVersionLine(const std::string &raw)
{
    const std::size_t newline = raw.find_first_of("\r\n");
    std::string line = newline == std::string::npos ? raw : raw.substr(0, newline);

    std::size_t start = 0;
    while (start < line.size() && (line[start] == ' ' || line[start] == '\t'))
        ++start;
    std::size_t end = line.size();
    while (end > start && (line[end - 1] == ' ' || line[end - 1] == '\t'))
        --end;
    line = line.substr(start, end - start);
    if (line.size() > 63)
        line.resize(63);
    return line;
}

const char *fallbackLabel()
{
#if PLATFORM_PS2
    return "OCH PS2";
#elif PLATFORM_WII
    return "OCH WII";
#elif PLATFORM_3DS
    return "OCH 3DS";
#elif PLATFORM_PSP
    return "OCH PSP";
#else
    return "OCH PC";
#endif
}

#ifdef PS2_PLATFORM
void pushDiscVariants(std::vector<std::string> &paths, const std::string &base)
{
    if (base.empty())
        return;
    paths.push_back(base);

    // ISO-9660 disc drivers are strict about case and the ;1 version suffix,
    // and some builds only open the native backslash form.
    std::string upper = base;
    const std::size_t colon = upper.find(':');
    const std::size_t begin = colon == std::string::npos ? 0 : colon + 1;
    for (std::size_t i = begin; i < upper.size(); ++i)
        upper[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(upper[i])));
    if (upper != base)
        paths.push_back(upper);
    if (upper.find(';') == std::string::npos)
        paths.push_back(upper + ";1");

    std::string native = upper;
    for (std::size_t i = begin; i < native.size(); ++i)
        if (native[i] == '/')
            native[i] = '\\';
    if (native != upper)
        paths.push_back(native);
    if (native.find(';') == std::string::npos)
        paths.push_back(native + ";1");
}
#endif

std::vector<std::string> versionCandidates()
{
    std::vector<std::string> paths;

#ifdef PS2_PLATFORM
    // The label lives as data/.version in the ELF tree and as DATA/VERSION in
    // the ISO. Ps2Assets::dataDir() is the data/ root itself.
    pushDiscVariants(paths, PlatformStorage::join(Ps2Assets::dataDir(), ".version"));
    pushDiscVariants(paths, PlatformStorage::join(Ps2Assets::dataDir(), "version"));
    pushDiscVariants(paths, PlatformStorage::join(Ps2Assets::dataDir(), "version.txt"));
    const std::string loose = Ps2Assets::resolveExisting(".version");
    if (!loose.empty())
        paths.push_back(loose);
    const std::string disc = Ps2Assets::resolveExisting("version");
    if (!disc.empty())
        paths.push_back(disc);
#endif

    const std::string exeDir = GameResources::getExeDir();
    if (!exeDir.empty())
    {
        paths.push_back(PlatformStorage::join(exeDir, "data/.version"));
        paths.push_back(PlatformStorage::join(exeDir, "data/version"));
#ifndef PS2_PLATFORM
        paths.push_back(PlatformStorage::join(exeDir, ".version"));
        paths.push_back(PlatformStorage::join(exeDir, "version"));
#endif
    }

#ifndef PS2_PLATFORM
    // Loose runs from the repository root (tests/dev binaries) can still find
    // the source version file.
    paths.push_back(PlatformStorage::join("data", ".version"));
    paths.push_back(".version");
#endif
    return paths;
}

bool readVersionFile(const std::string &path, std::string &out)
{
    if (path.empty())
        return false;
    std::unique_ptr<std::istream> stream = GameResources::openPath(path);
    if (!stream)
        return false;
    std::string line;
    if (!std::getline(*stream, line))
        return false;
    line = trimVersionLine(line);
    if (line.empty())
        return false;
    out = line;
    return true;
}
} // namespace

namespace BuildVersion
{
const std::string &label()
{
    static std::string cached;
    static bool loaded = false;
    if (loaded)
        return cached;
    loaded = true;

    for (const std::string &path : versionCandidates())
    {
        std::string version;
        if (readVersionFile(path, version))
        {
            cached = version;
            return cached;
        }
    }

    cached = fallbackLabel();
    return cached;
}
} // namespace BuildVersion
