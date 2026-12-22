#pragma once

#include "java/Type.h"

inline int_t legacyHudBottomInset(bool splitScreen = false)
{
    // Wii / Legacy Console Edition: the hotbar sits 36 units above the
    // bottom edge of the 240-unit canvas (15% of the height), lifting the
    // status rows with it. Split screen keeps the tighter inset.
    return splitScreen ? 16 : 36;
}

inline int_t legacyHudTooltipStripHeight()
{
    return 34;
}

// Horizontal HUD stretch used by the Wii/LCE layout (about 3 art pixels on
// the 182-pixel hotbar). Scaling is always centred on the screen width, so it
// is safe on both 4:3 and 16:9 canvases.
inline float_t legacyHudStretchX()
{
    return 185.0f / 182.0f;
}

// Opacity of the empty hotbar slot interiors. The PS2 swizzled texture path
// stores only 1-bit alpha, so the slot alpha has to be applied as a vertex
// colour; 50% matches the translucent Legacy Console hotbar.
inline float_t legacyHotbarSlotOpacity()
{
    return 0.5f;
}
