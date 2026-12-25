#include "net/minecraft/src/UiStrings.h"
#include "GuiGeneralVideoSettings.h"

#include "EnumOptions.h"
#include "GameSettings.h"
#include "GuiButton.h"
#include "GuiSmallButton.h"
#include "GuiSlider.h"
#include "Minecraft.h"
#include "ScaledResolution.h"
#include "StringTranslate.h"
#include "VideoResetUi.h"

#include <algorithm>

GuiGeneralVideoSettings::GuiGeneralVideoSettings(GuiScreen *parent, GameSettings *gameSettings)
    : parentScreen(parent)
    , settings(gameSettings)
    , screenTitle(uiText("General Video Settings"))
    , videoResetFeedbackTicks(0)
{
}

void GuiGeneralVideoSettings::updateScreen()
{
    GuiScreen::updateScreen();
    tickVideoResetShortcut(mc, settings, videoResetTracker, videoResetFeedbackTicks);
}

void GuiGeneralVideoSettings::initGui()
{
    controlList.clear();
    EnumOptions *shownOptions[] = {
        // Master performance profile, intentionally the first entry in the
        // General section on every platform. The label is kept in English;
        // see GameSettings::getKeyBinding.
        EnumOptions::POCKET_OPTIMIZATIONS,
#if !defined(CTR_PLATFORM)
        EnumOptions::GRAPHICS,
#endif
        EnumOptions::RENDER_DISTANCE_FINE,
        EnumOptions::AO_LEVEL,
        EnumOptions::DYNAMIC_LIGHTS,
        EnumOptions::FRAMERATE_LIMIT,
        EnumOptions::ANAGLYPH,
        EnumOptions::VIEW_BOBBING,
        EnumOptions::GUI_SCALE,
        EnumOptions::ADVANCED_OPENGL,
        EnumOptions::FOG_FANCY,
        EnumOptions::FOG_START
#if !defined(CTR_PLATFORM)
        , EnumOptions::BRIGHTNESS
#if PLATFORM_PC
        , EnumOptions::FOCUS_ON
        , EnumOptions::MULTI_GPU
#endif
#endif
#if PLATFORM_PS2 || PLATFORM_PC
        , EnumOptions::VIDEO_OUTPUT
#endif
    };

    const int_t colW = std::min<int_t>(150, std::max<int_t>(116, (width - 14) / 2));
    const int_t colGap = std::max<int_t>(4, std::min<int_t>(10, width - colW * 2 - 4));
    const int_t leftX = (width - (colW * 2 + colGap)) / 2;

    int_t optionIndex = 0;
    for (EnumOptions *option : shownOptions)
    {
        const int_t x = leftX + (optionIndex % 2) * (colW + colGap);
        const int_t y = height / 6 + 21 * (optionIndex / 2) - 10;
        if (!option->getEnumFloat())
            controlList.push_back(new GuiSmallButton(option->returnEnumOrdinal(), x, y, colW, 20,
                option, settings->getKeyBinding(option)));
        else
            controlList.push_back(new GuiSlider(option->returnEnumOrdinal(), x, y,
                option, settings->getKeyBinding(option), settings->getOptionFloatValue(option)));
        ++optionIndex;
    }

    StringTranslate *translate = StringTranslate::getInstance();
    controlList.push_back(new GuiButton(200, width / 2 - 100,
        height / 6 + 168 + 11, translate->translateKey("gui.done")));
}

void GuiGeneralVideoSettings::actionPerformed(GuiButton *button)
{
    if (button == nullptr || !button->enabled)
        return;

    if (button->id == 200)
    {
        settings->saveOptions();
        mc->displayGuiScreen(parentScreen);
        return;
    }

    if (button->id < 100)
    {
        auto *optionButton = dynamic_cast<GuiSmallButton *>(button);
        if (optionButton == nullptr)
            return;
        const int_t previousGuiScale = settings->guiScale;
        EnumOptions *option = optionButton->returnEnumOptions();
        settings->setOptionValue(option, 1);
        button->displayString = settings->getKeyBinding(option);
        // The Pocket cap moves the Render Distance slider's range and reported
        // value. Rebuild this screen so every dependent control reflects the
        // new effective distance immediately instead of waiting for a reopen.
        if (option == EnumOptions::POCKET_OPTIMIZATIONS)
        {
            setWorldAndResolution(mc, width, height);
            return;
        }
        if (option == EnumOptions::BRIGHTNESS || option == EnumOptions::AO_LEVEL)
            return;
        if (settings->guiScale != previousGuiScale)
        {
            ScaledResolution resolution(mc->gameSettings, mc->displayWidth, mc->displayHeight);
            setWorldAndResolution(mc, resolution.getScaledWidth(), resolution.getScaledHeight());
        }
    }
}

void GuiGeneralVideoSettings::drawScreen(int_t mouseX, int_t mouseY, float_t partialTick)
{
    drawDefaultBackground();
    drawCenteredString(fontRenderer, screenTitle, width / 2, 20, 0xFFFFFF);
    GuiScreen::drawScreen(mouseX, mouseY, partialTick);
    drawVideoResetBanner(this, fontRenderer, width, videoResetFeedbackTicks);
}