#include "platform/PlatformUserSettings.h"

#ifdef PSP_PLATFORM

namespace PlatformUserSettings
{
void setControllerDeadzone(float) {}
void setAlternativeControls(bool) {}
void setDisplayDeflicker(bool) {}

void queryVideoOutputResolution(int_t, int_t &outWidth, int_t &outHeight)
{
	outWidth = 480;
	outHeight = 272;
}

bool setVideoOutputMode(int_t mode, int_t &outWidth, int_t &outHeight)
{
	queryVideoOutputResolution(mode, outWidth, outHeight);
	return false;
}
}

#endif // PSP_PLATFORM
