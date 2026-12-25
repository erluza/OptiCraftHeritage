#include "platform/PlatformUserSettings.h"

#include "wii/gx_wii.h"
#include "wii/input/WiiPadState.h"

namespace PlatformUserSettings
{
void setControllerDeadzone(float value)
{
	wiiSetStickDeadzone(value);
}

void setAlternativeControls(bool enabled)
{
	wiiSetAlternativeControls(enabled);
}

void setDisplayDeflicker(bool enabled)
{
	wiigl_set_deflicker_enabled(enabled);
}

void queryVideoOutputResolution(int_t, int_t &outWidth, int_t &outHeight)
{
	outWidth = 640;
	outHeight = 480;
}

bool setVideoOutputMode(int_t mode, int_t &outWidth, int_t &outHeight)
{
	queryVideoOutputResolution(mode, outWidth, outHeight);
	return false;
}
}
