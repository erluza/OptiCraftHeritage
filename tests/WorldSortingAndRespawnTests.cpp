#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "net/minecraft/src/SaveFormatComparator.h"
#include "net/minecraft/src/WorldModeIcon.h"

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

void testSaveFormatOrdering()
{
    SaveFormatComparator oldest("old_dir", "Alpha", 1000LL, 0, 0, false, false, 1);
    SaveFormatComparator middle("mid_dir", "Zeta", 5000LL, 0, 1, false, false, 2);
    SaveFormatComparator newest("new_dir", "Beta", 9000LL, 0, 0, false, true, 3);

    std::vector<SaveFormatComparator> saves = {oldest, newest, middle};
    std::stable_sort(saves.begin(), saves.end());

    CHECK(saves[0].getFileName() == "new_dir");
    CHECK(saves[1].getFileName() == "mid_dir");
    CHECK(saves[2].getFileName() == "old_dir");

    // Equal timestamps (including 0) must still form a strict weak ordering
    // sorted case-insensitively by displayName, then fileName.
    SaveFormatComparator tieB("slot_2", "bravo", 0LL, 0, 0, false, false);
    SaveFormatComparator tieA("slot_3", "Alpha", 0LL, 0, 0, false, false);
    SaveFormatComparator tieA2("slot_1", "alpha", 0LL, 0, 0, false, false);
    SaveFormatComparator tieEmpty("aaa_folder", "", 0LL, 0, 0, false, false);

    std::vector<SaveFormatComparator> tied = {tieB, tieA, tieA2, tieEmpty};
    std::stable_sort(tied.begin(), tied.end());

    CHECK(tied[0].getFileName() == "aaa_folder");
    CHECK(tied[1].getFileName() == "slot_3"); // "Alpha" < "alpha" in ASCII
    CHECK(tied[2].getFileName() == "slot_1");
    CHECK(tied[3].getFileName() == "slot_2");

    // Antireflexivity and antisymmetry sanity check.
    CHECK(!(tieA < tieA));
    CHECK(newest < middle);
    CHECK(!(middle < newest));
    CHECK(newest.getGameType() == 0);
    CHECK(newest.isHardcoreModeEnabled());
    CHECK(middle.getGameType() == 1);
    CHECK(!middle.isHardcoreModeEnabled());
}

void testWorldModeIconFixedMapping()
{
    CHECK(worldModeIconKind(0, false) == WorldModeIconKind::Survival);
    CHECK(worldModeIconKind(1, false) == WorldModeIconKind::Creative);
    // Hardcore overrides base gameType uniformly.
    CHECK(worldModeIconKind(0, true) == WorldModeIconKind::Hardcore);
    CHECK(worldModeIconKind(1, true) == WorldModeIconKind::Hardcore);
    CHECK(worldModeIconKind(2, true) == WorldModeIconKind::Hardcore);
    // Adventure / unknown modes map consistently without slot-index rotation.
    CHECK(worldModeIconKind(2, false) == WorldModeIconKind::Other);
    CHECK(worldModeIconKind(99, false) == WorldModeIconKind::Other);
}
} // namespace

int main()
{
    testSaveFormatOrdering();
    testWorldModeIconFixedMapping();
    if (g_failures == 0)
        std::printf("WorldSortingAndRespawnTests: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
