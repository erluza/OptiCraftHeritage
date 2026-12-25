#pragma once

struct PlatformCollisionBounds
{
    double minX;
    double minY;
    double minZ;
    double maxX;
    double maxY;
    double maxZ;
};

inline int platformCollisionStorageIndex(int localX, int localY, int localZ)
{
    return (localY << 8) | (localZ << 4) | localX;
}

inline int platformCollisionNextSectionY(int y)
{
    return ((y >> 4) + 1) << 4;
}

inline bool platformUnitCubeIntersects(const PlatformCollisionBounds &mask, int x, int y, int z)
{
    const double minX = static_cast<double>(x);
    const double minY = static_cast<double>(y);
    const double minZ = static_cast<double>(z);
    const double maxX = minX + 1.0;
    const double maxY = minY + 1.0;
    const double maxZ = minZ + 1.0;

    return mask.maxX > minX && mask.minX < maxX &&
        mask.maxY > minY && mask.minY < maxY &&
        mask.maxZ > minZ && mask.minZ < maxZ;
}

inline bool platformCanUseUnitCubeCollision(bool simpleOpaqueCube, bool specialCollisionShape)
{
    return simpleOpaqueCube && !specialCollisionShape;
}

/// Checks whether two 1D intervals [eMin, eMax] and [bMin, bMax] overlap.
/// Uses float-rebased bounds away from boundaries and breaks ties inside a
/// 1e-4f guard band in exact double so float truncation near a block face
/// cannot drop supporting floor blocks underneath a sneaking player.
inline bool platformSweepAxisOverlaps(float eMin, float eMax,
                                      float bMin, float bMax,
                                      double absEMin, double absEMax,
                                      int origin)
{
    constexpr float kBoundaryEpsilon = 1e-4f;
    if (eMax <= bMin - kBoundaryEpsilon || eMin >= bMax + kBoundaryEpsilon)
        return false;
    if (eMax >= bMin + kBoundaryEpsilon && eMin <= bMax - kBoundaryEpsilon)
        return true;

    const double absBMin = static_cast<double>(origin) + static_cast<double>(bMin);
    const double absBMax = static_cast<double>(origin) + static_cast<double>(bMax);
    return absEMax > absBMin && absEMin < absBMax;
}

/// Clamps horizontal sneak movement (dx, dz) against cliff edges using
/// hasSupport(offsetX, offsetZ), covering X-only, Z-only, and diagonal XZ
/// steps. Reports axes clamped to 0 in stoppedX/stoppedZ so callers can clear
/// residual horizontal momentum instead of creeping onto float boundaries.
template <typename SupportFn>
inline void platformClampSneakOffset(double &dx, double &dz,
                                     double &stepX, double &stepZ,
                                     bool &stoppedX, bool &stoppedZ,
                                     SupportFn &&hasSupport,
                                     double step = 0.05)
{
    const double origDx = dx;
    const double origDz = dz;
    for (; dx != 0.0 && !hasSupport(dx, 0.0); stepX = dx)
    {
        if (dx < step && dx >= -step)
        {
            dx = 0.0;
            continue;
        }
        dx = (dx > 0.0) ? (dx - step) : (dx + step);
    }
    for (; dz != 0.0 && !hasSupport(0.0, dz); stepZ = dz)
    {
        if (dz < step && dz >= -step)
        {
            dz = 0.0;
            continue;
        }
        dz = (dz > 0.0) ? (dz - step) : (dz + step);
    }
    for (; dx != 0.0 && dz != 0.0 && !hasSupport(dx, dz); stepZ = dz)
    {
        if (dx < step && dx >= -step)
            dx = 0.0;
        else
            dx = (dx > 0.0) ? (dx - step) : (dx + step);

        stepX = dx;

        if (dz < step && dz >= -step)
            dz = 0.0;
        else
            dz = (dz > 0.0) ? (dz - step) : (dz + step);
    }
    stoppedX = (origDx != 0.0 && dx == 0.0);
    stoppedZ = (origDz != 0.0 && dz == 0.0);
}
