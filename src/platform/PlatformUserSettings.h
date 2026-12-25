#pragma once

#include "java/Type.h"

namespace PlatformUserSettings
{
void setControllerDeadzone(float value);
void setAlternativeControls(bool enabled);
// Wii: vertical deflicker filter on the display copy. No-op elsewhere.
void setDisplayDeflicker(bool enabled);

// 3-mode Video Output selector (0 = Default, 1 = Worst, 2 = Best).
void queryVideoOutputResolution(int_t mode, int_t &outWidth, int_t &outHeight);
bool setVideoOutputMode(int_t mode, int_t &outWidth, int_t &outHeight);
}
