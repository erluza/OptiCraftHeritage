#include "platform/world/PlatformBlockCollisionMath.h"

#include <cmath>
#include <iostream>
#include <vector>

#define EXPECT_TRUE(cond) \
    do \
    { \
        if (!(cond)) \
        { \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": " #cond << "\n"; \
            return 1; \
        } \
    } while (0)

#define EXPECT_EQ(a, b) \
    do \
    { \
        if ((a) != (b)) \
        { \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ \
                      << ": expected " << (b) << ", got " << (a) << "\n"; \
            return 1; \
        } \
    } while (0)

namespace
{
struct BlockBox
{
    double minX, maxX, minZ, maxZ;
};

bool hasSupportInColumn(const std::vector<BlockBox> &blocks,
                        double minX, double maxX, double minZ, double maxZ)
{
    for (const BlockBox &b : blocks)
    {
        if (maxX > b.minX && minX < b.maxX && maxZ > b.minZ && minZ < b.maxZ)
            return true;
    }
    return false;
}
} // namespace

int main()
{
    // 1. Float-sweep perpendicular interval overlap must match double near block edges.
    {
        // +X cliff: player minX within 2e-8 of block maxX = 1.0 (float rounds 0.99999998 up to 1.0f).
        const int originX = 0;
        const double absMinX = 0.99999998;
        const double absMaxX = absMinX + 0.6;
        EXPECT_TRUE(platformSweepAxisOverlaps(
            static_cast<float>(absMinX - originX),
            static_cast<float>(absMaxX - originX),
            0.0f, 1.0f, absMinX, absMaxX, originX));

        // -X cliff: player maxX within 1e-8 above block minX = 0.0 (float rounds 1.00000001 down to 1.0f).
        const int negOriginX = -1;
        const double negAbsMaxX = 0.00000001;
        const double negAbsMinX = negAbsMaxX - 0.6;
        EXPECT_TRUE(platformSweepAxisOverlaps(
            static_cast<float>(negAbsMinX - negOriginX),
            static_cast<float>(negAbsMaxX - negOriginX),
            1.0f, 2.0f, negAbsMinX, negAbsMaxX, negOriginX));

        // Same boundary precision holds far from world origin.
        const int farOrigin = 5000000;
        const double farMin = 5000000.99999998;
        const double farMax = farMin + 0.6;
        EXPECT_TRUE(platformSweepAxisOverlaps(
            static_cast<float>(farMin - farOrigin),
            static_cast<float>(farMax - farOrigin),
            0.0f, 1.0f, farMin, farMax, farOrigin));

        // Flush wall touches (no overlap in double) must NOT report overlap.
        EXPECT_TRUE(!platformSweepAxisOverlaps(
            1.0f, 1.6f, 0.0f, 1.0f, 1.0, 1.6, 0));
        EXPECT_TRUE(!platformSweepAxisOverlaps(
            0.4f, 1.0f, 1.0f, 2.0f, -0.6, 0.0, -1));
    }

    // 2. Sneak clamp clears residual edge momentum (prevents multi-second Zeno creep).
    {
        const std::vector<BlockBox> singleBlock = {{0.0, 1.0, 0.0, 1.0}};
        const double minX = 0.99, maxX = 1.59, minZ = 0.2, maxZ = 0.8;
        double dx = 0.03, dz = 0.0, stepX = dx, stepZ = dz;
        bool stoppedX = false, stoppedZ = false;
        platformClampSneakOffset(
            dx, dz, stepX, stepZ, stoppedX, stoppedZ,
            [&](double ox, double oz) {
                return hasSupportInColumn(singleBlock, minX + ox, maxX + ox, minZ + oz, maxZ + oz);
            });
        EXPECT_EQ(dx, 0.0);
        EXPECT_TRUE(stoppedX);
        EXPECT_TRUE(!stoppedZ);
    }

    // 3. Sliding along a straight cliff stops only the cliff axis and keeps parallel motion.
    {
        const std::vector<BlockBox> edgeRun = {{0.0, 1.0, 0.0, 2.0}};
        const double minX = 0.99, maxX = 1.59, minZ = 0.2, maxZ = 0.8;
        double dx = 0.04, dz = 0.04, stepX = dx, stepZ = dz;
        bool stoppedX = false, stoppedZ = false;
        platformClampSneakOffset(
            dx, dz, stepX, stepZ, stoppedX, stoppedZ,
            [&](double ox, double oz) {
                return hasSupportInColumn(edgeRun, minX + ox, maxX + ox, minZ + oz, maxZ + oz);
            });
        EXPECT_EQ(dx, 0.0);
        EXPECT_EQ(dz, 0.04);
        EXPECT_TRUE(stoppedX);
        EXPECT_TRUE(!stoppedZ);
    }

    // 4. Diagonal sneak off an L-shaped inner corner must be blocked by the combined XZ check.
    {
        // Corner missing block (1, 1): only (0,0), (1,0), (0,1) exist.
        // Player box barely touches (1,0) on +X and (0,1) on +Z at (minX=0.98, minZ=0.98)
        // when moving toward (+X, +Z), wait: for (1,0)=[1..2, 0..1] and (0,1)=[0..1, 1..2],
        // stand at minX=0.98..maxX=1.58, minZ=0.98..maxZ=1.58: moving (+0.03, +0.03) exits (0,0):
        // X-only (1.01..1.61, 0.98..1.58) hits (1,0)! Z-only (0.98..1.58, 1.01..1.61) hits (0,1)!
        // Combined (1.01..1.61, 1.01..1.61) falls into empty (1,1)!
        const std::vector<BlockBox> lCorner = {
            {0.0, 1.0, 0.0, 1.0},
            {1.0, 2.0, 0.0, 1.0},
            {0.0, 1.0, 1.0, 2.0},
        };
        const double minX = 0.98, maxX = 1.58, minZ = 0.98, maxZ = 1.58;
        double dx = 0.03, dz = 0.03, stepX = dx, stepZ = dz;
        bool stoppedX = false, stoppedZ = false;
        platformClampSneakOffset(
            dx, dz, stepX, stepZ, stoppedX, stoppedZ,
            [&](double ox, double oz) {
                return hasSupportInColumn(lCorner, minX + ox, maxX + ox, minZ + oz, maxZ + oz);
            });
        // Combined corner position must still be supported!
        EXPECT_TRUE(hasSupportInColumn(lCorner, minX + dx, maxX + dx, minZ + dz, maxZ + dz));
    }

    std::cout << "SneakEdgeCollisionTests passed\n";
    return 0;
}
