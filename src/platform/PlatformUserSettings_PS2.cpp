#include "platform/PlatformUserSettings.h"

#include "lwjgl/Display.h"
#include "ps2/input/Ps2AnalogFilter.h"
#include "ps2/render/Ps2Graphics.h"

namespace PlatformUserSettings
{
void setControllerDeadzone(float value)
{
	Ps2AnalogFilter::setDeadzone(value);
}

void setAlternativeControls(bool) {}
void setDisplayDeflicker(bool) {}

void queryVideoOutputResolution(int_t mode, int_t &outWidth, int_t &outHeight)
{
	int width = 0;
	int height = 0;
	Ps2Graphics::queryVideoOutputResolution(static_cast<int>(mode), width, height);
	outWidth = width;
	outHeight = height;
}

bool setVideoOutputMode(int_t mode, int_t &outWidth, int_t &outHeight)
{
	const bool changed = Ps2Graphics::applyVideoOutputMode(static_cast<int>(mode));
	lwjgl::Display::setDisplayMode(lwjgl::DisplayMode(Ps2Graphics::width(), Ps2Graphics::height()));
	outWidth = Ps2Graphics::width();
	outHeight = Ps2Graphics::height();
	return changed;
}
}
