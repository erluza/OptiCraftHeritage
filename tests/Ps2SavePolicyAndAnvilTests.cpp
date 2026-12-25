#include <cstdio>
#include <string>
#include <vector>

#include "ps2/storage/save/Ps2MemoryCardPolicy.h"

namespace
{
int g_failures = 0;

#define CHECK(cond)                                                     \
    do                                                                  \
    {                                                                   \
        if (!(cond))                                                    \
        {                                                               \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                               \
        }                                                               \
    } while (0)

void testMemoryCardPathAndQueryMapping()
{
    CHECK(Ps2MemoryCardPolicy::toCardPath("mc0:") == "/");
    CHECK(Ps2MemoryCardPolicy::toCardPath("mc0:/") == "/");
    CHECK(Ps2MemoryCardPolicy::toCardPath("mc1:") == "/");
    CHECK(Ps2MemoryCardPolicy::toCardPath("mc0:/New World/") == "/New World");
    CHECK(Ps2MemoryCardPolicy::toCardPath("mc0:/New World/data/") == "/New World/data");
    CHECK(Ps2MemoryCardPolicy::toCardPath("mc0:New World\\region\\r.0.0.mca") == "/New World/region_r.0.0.mca");

    const Ps2MemoryCardPolicy::DirQuery rootQ = Ps2MemoryCardPolicy::makeDirQuery("mc0:");
    CHECK(rootQ.dirPattern == "/*");
    CHECK(rootQ.subPrefix.empty());

    const Ps2MemoryCardPolicy::DirQuery worldQ = Ps2MemoryCardPolicy::makeDirQuery("mc0:/New World/");
    CHECK(worldQ.dirPattern == "/New World/*");
    CHECK(worldQ.subPrefix.empty());

    const Ps2MemoryCardPolicy::DirQuery dataQ = Ps2MemoryCardPolicy::makeDirQuery("mc0:/New World/data/");
    CHECK(dataQ.dirPattern == "/New World/*");
    CHECK(dataQ.subPrefix == "data_");

    const std::vector<std::string> rawWorldEntries = {
        ".", "..", "level.dat", "data_villages.dat", "region_r.0.0.mca", "data_villages.dat", ""
    };
    const std::vector<std::string> dataEntries = Ps2MemoryCardPolicy::filterDirEntries(rawWorldEntries, "data_");
    CHECK(dataEntries.size() == 1);
    CHECK(dataEntries[0] == "villages.dat");

    const std::vector<std::string> rawRootEntries = {
        ".", "..", "stats", "New World", "New World-", "New World", ""
    };
    const std::vector<std::string> rootEntries = Ps2MemoryCardPolicy::filterDirEntries(rawRootEntries, "");
    CHECK(rootEntries.size() == 3);
    CHECK(rootEntries[0] == "stats");
    CHECK(rootEntries[1] == "New World");
    CHECK(rootEntries[2] == "New World-");
}

void testMemoryCardSpaceAndErrorGuards()
{
    // New file requiring 50 KB on a 7 KB free card must be rejected before creating a 0-byte file.
    CHECK(!Ps2MemoryCardPolicy::shouldAttemptOverwrite(7168, -1, 50000));

    // Overwriting an existing 5298-byte file (6 clusters = 6144 B reclaimed) when card is nearly full (1024 B free):
    // 6144 + 1024 = 7168 B >= 6144 B required -> allowed.
    CHECK(Ps2MemoryCardPolicy::shouldAttemptOverwrite(1024, 5298, 5298));

    // Growing an existing 5298-byte file to 8000 bytes (8192 B required) with only 1024 B free:
    // 6144 + 1024 = 7168 < 8192 -> refused BEFORE deleting the existing file.
    CHECK(!Ps2MemoryCardPolicy::shouldAttemptOverwrite(1024, 5298, 8000));

    // Unknown free space (-1) must fall back permissively.
    CHECK(Ps2MemoryCardPolicy::shouldAttemptOverwrite(-1, 5298, 50000));

    // Streaming write guard checks at least 1 cluster available after reclaiming existing file.
    CHECK(!Ps2MemoryCardPolicy::shouldAttemptStreamingWrite(0, -1));
    CHECK(Ps2MemoryCardPolicy::shouldAttemptStreamingWrite(1024, -1));
    CHECK(Ps2MemoryCardPolicy::shouldAttemptStreamingWrite(0, 512));

    // Fatal card errors vs recoverable directory-chain errors.
    CHECK(Ps2MemoryCardPolicy::isFatalCardError(-2));
    CHECK(Ps2MemoryCardPolicy::isFatalCardError(-12));
    CHECK(Ps2MemoryCardPolicy::isFatalCardError(-13));
    CHECK(!Ps2MemoryCardPolicy::isFatalCardError(-3));
    CHECK(!Ps2MemoryCardPolicy::isFatalCardError(-4));
}
} // namespace

int main()
{
    testMemoryCardPathAndQueryMapping();
    testMemoryCardSpaceAndErrorGuards();
    if (g_failures == 0)
        std::printf("Ps2SavePolicyAndAnvilTests: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
