#pragma once

#include "java/Type.h"
#include "platform/PlatformConfig.h"
#include "platform/PlatformUserSettings.h"
#include "platform/VideoOutputModePolicy.h"

namespace VideoOutputMode
{
inline bool isSplitViewportDimensions(int_t viewportW, int_t viewportH,
                                      int_t fullDisplayW, int_t fullDisplayH,
                                      bool splitActive, bool verticalSplit)
{
    if (!splitActive)
        return false;
    if (fullDisplayW > 0 && fullDisplayH > 0)
        return verticalSplit ? (viewportW < fullDisplayW) : (viewportH < fullDisplayH);
    return viewportH <= 256 || (verticalSplit && viewportW <= 320);
}

// Resolves the normalized logical canvas dimensions against the platform's
// Default video output mode (used by ScaledResolution, F3 overlay, and PS2 3D aspect).
inline void resolveCanvasForCurrentMode(int_t physicalW, int_t physicalH,
                                        int_t activeMode,
                                        bool isSplitViewport,
                                        bool verticalSplit,
                                        int_t &outW, int_t &outH)
{
    int_t defaultW = 0;
    int_t defaultH = 0;
    PlatformUserSettings::queryVideoOutputResolution(Default, defaultW, defaultH);
#if PLATFORM_PS2
    constexpr bool alwaysNormalize = true;
#else
    constexpr bool alwaysNormalize = false;
#endif
    resolveNormalizedCanvasDimensions(
        physicalW, physicalH, defaultW, defaultH, activeMode,
        alwaysNormalize, isSplitViewport, verticalSplit, outW, outH);
}
} // namespace VideoOutputMode
