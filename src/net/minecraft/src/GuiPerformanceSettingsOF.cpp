#include "net/minecraft/src/UiStrings.h"
#include "GuiPerformanceSettingsOF.h"
#include "GuiSmallButton.h"
#include "GuiSlider.h"
#include "GuiButton.h"
#include "GameSettings.h"
#include "EnumOptions.h"
#include "StringTranslate.h"
#include "ScaledResolution.h"
#include "Minecraft.h"
#if PLATFORM_PS2
#include "ps2/tuning/Ps2CoreTuning.h"
#endif

#if PLATFORM_PS2
namespace
{
constexpr int_t BUTTON_PERFORMANCE_MODE = 201;
constexpr int_t BUTTON_UNLOCK_FPS = 202;

std::string performanceModeLabel(bool enabled)
{
    return std::string("Performance Mode: ") + (enabled ? "ON" : "OFF");
}

std::string unlockFpsLabel(bool enabled, bool performanceMode)
{
    if (!performanceMode)
        return "Unlock FPS: LOCKED";
    return std::string("Unlock FPS: ") + (enabled ? "ON" : "OFF");
}
}
#endif // PLATFORM_PS2

GuiPerformanceSettingsOF::GuiPerformanceSettingsOF(GuiScreen *parent, GameSettings *gamesettings)
	: prevScreen(parent)
	, title(uiText("Performance Settings"))
	, settings(gamesettings)
{
}

void GuiPerformanceSettingsOF::initGui()
{
    title = uiText("Performance Settings");
	EnumOptions *enumOptions[] = {
		EnumOptions::SMOOTH_FPS, EnumOptions::SMOOTH_INPUT, EnumOptions::LOAD_FAR,
		EnumOptions::PRELOADED_CHUNKS, EnumOptions::CHUNK_UPDATES, EnumOptions::CHUNK_UPDATES_DYNAMIC,
		EnumOptions::OPAQUE_ICE
	};

	StringTranslate *tr = StringTranslate::getInstance();
	int_t i = 0;
	for (EnumOptions *opt : enumOptions)
	{
		const int_t x = width / 2 - 155 + i % 2 * 160;
		const int_t y = height / 6 + 21 * (i / 2) - 10;
		if (!opt->getEnumFloat())
			controlList.push_back(new GuiSmallButton(opt->returnEnumOrdinal(), x, y, opt, settings->getKeyBinding(opt)));
		else
			controlList.push_back(new GuiSlider(opt->returnEnumOrdinal(), x, y, opt, settings->getKeyBinding(opt), settings->getOptionFloatValue(opt)));
		++i;
	}

#if PLATFORM_PS2
	// Reversible console performance profile: rung 2 (32 blocks) plus the
	// optional 30 FPS cap unlock. Kept in the Performance section, not in the
	// world/gameplay options, and laid out like the enum rows above.
	const int_t profileY = height / 6 + 21 * 4 - 10;
	controlList.push_back(new GuiSmallButton(BUTTON_PERFORMANCE_MODE, width / 2 - 155, profileY,
		performanceModeLabel(settings->performanceMode)));
	{
		GuiSmallButton *unlock = new GuiSmallButton(BUTTON_UNLOCK_FPS, width / 2 + 5, profileY,
			unlockFpsLabel(settings->unlockFps, settings->performanceMode));
		unlock->enabled = settings->performanceMode;
		controlList.push_back(unlock);
	}
#endif // PLATFORM_PS2
	controlList.push_back(new GuiButton(200, width / 2 - 100, height / 6 + 168 + 11, tr->translateKey("gui.done")));
}

void GuiPerformanceSettingsOF::actionPerformed(GuiButton *button)
{
	if (!button->enabled)
		return;

	if (button->id < 100 && dynamic_cast<GuiSmallButton *>(button) != nullptr)
	{
		settings->setOptionValue(static_cast<GuiSmallButton *>(button)->returnEnumOptions(), 1);
		button->displayString = settings->getKeyBinding(EnumOptions::getEnumOptions(button->id));
	}
#if PLATFORM_PS2
	if (button->id == BUTTON_PERFORMANCE_MODE)
	{
		settings->performanceMode = !settings->performanceMode;
		if (!settings->performanceMode)
			settings->unlockFps = false;
		button->displayString = performanceModeLabel(settings->performanceMode);
		for (GuiButton *candidate : controlList)
		{
			if (candidate != nullptr && candidate->id == BUTTON_UNLOCK_FPS)
			{
				candidate->enabled = settings->performanceMode;
				candidate->displayString = unlockFpsLabel(settings->unlockFps, settings->performanceMode);
			}
		}
		settings->saveOptions();
		// Pins the ladder to PS2_PERFORMANCE_VIEW_RADIUS (2 = 32 blocks);
		// turning it off restores the full ladder. setOptionFloatValue
		// reloads the renderer grid.
		const float performanceFraction =
			static_cast<float>(PS2_PERFORMANCE_VIEW_RADIUS - PS2_VIEW_DISTANCE_MIN_RADIUS) /
			static_cast<float>(PS2_VIEW_DISTANCE_MAX_RADIUS - PS2_VIEW_DISTANCE_MIN_RADIUS);
		settings->setOptionFloatValue(EnumOptions::RENDER_DISTANCE_FINE,
		                              settings->performanceMode ? performanceFraction : 1.0f);
		return;
	}
	if (button->id == BUTTON_UNLOCK_FPS)
	{
		if (!settings->performanceMode)
			return;
		settings->unlockFps = !settings->unlockFps;
		button->displayString = unlockFpsLabel(settings->unlockFps, settings->performanceMode);
		settings->saveOptions();
		return;
	}
#endif // PLATFORM_PS2
	if (button->id == 200)
	{
		settings->saveOptions();
		mc->displayGuiScreen(prevScreen);
		return;
	}

	ScaledResolution resolution(mc->gameSettings, mc->displayWidth, mc->displayHeight);
	setWorldAndResolution(mc, resolution.getScaledWidth(), resolution.getScaledHeight());
}

void GuiPerformanceSettingsOF::drawScreen(int_t mouseX, int_t mouseY, float_t partialTick)
{
	drawDefaultBackground();
	drawCenteredString(fontRenderer, title, width / 2, 20, 0xffffff);
	GuiScreen::drawScreen(mouseX, mouseY, partialTick);
}
