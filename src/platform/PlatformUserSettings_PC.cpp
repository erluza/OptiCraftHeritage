#include "platform/PlatformUserSettings.h"

#include "pc/lwjgl/Display.h"
#include "platform/VideoOutputModePolicy.h"

namespace PlatformUserSettings
{
namespace
{
lwjgl::DisplayMode targetPcDisplayMode(int_t mode)
{
	switch (VideoOutputMode::clamp(mode))
	{
	case VideoOutputMode::Min64:
		return lwjgl::DisplayMode(64, 64);
	case VideoOutputMode::Min128:
		return lwjgl::DisplayMode(128, 128);
	case VideoOutputMode::Worst:
		return lwjgl::DisplayMode(320, 240);
	case VideoOutputMode::Best:
		return lwjgl::Display::getDesktopDisplayMode();
	case VideoOutputMode::Default:
	default:
		return lwjgl::DisplayMode(854, 480);
	}
}
}

void setControllerDeadzone(float) {}
void setAlternativeControls(bool) {}
void setDisplayDeflicker(bool) {}

void queryVideoOutputResolution(int_t mode, int_t &outWidth, int_t &outHeight)
{
	const lwjgl::DisplayMode dm = targetPcDisplayMode(mode);
	outWidth = dm.getWidth();
	outHeight = dm.getHeight();
}

bool setVideoOutputMode(int_t mode, int_t &outWidth, int_t &outHeight)
{
	const lwjgl::DisplayMode target = targetPcDisplayMode(mode);
	const lwjgl::DisplayMode current = lwjgl::Display::getDisplayMode();
	const bool changed = current.getWidth() != target.getWidth() ||
	                     current.getHeight() != target.getHeight() ||
	                     (current.isFullscreen() != 0) != (target.isFullscreen() != 0);
	lwjgl::Display::setDisplayMode(target);
	const lwjgl::DisplayMode active = lwjgl::Display::getDisplayMode();
	outWidth = active.getWidth();
	outHeight = active.getHeight();
	return changed;
}
}
