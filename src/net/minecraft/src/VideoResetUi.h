#pragma once

#include "FontRenderer.h"
#include "GameSettings.h"
#include "Gui.h"
#include "GuiScreen.h"
#include "Minecraft.h"
#include "SoundManager.h"
#include "UiStrings.h"
#include "platform/Input.h"
#include "platform/VideoOutputModePolicy.h"

#include <string>

// Polls the sustained blind-safe hardware/hotkey combo to reset Video Output back
// to Default and displays a brief confirmation banner in Main Menu & Video Settings.
inline bool tickVideoResetShortcut(Minecraft *mc, GameSettings *settings,
                                   VideoResetComboTracker &tracker,
                                   int_t &feedbackTicks)
{
    if (feedbackTicks > 0)
        --feedbackTicks;

    if (mc == nullptr || settings == nullptr)
        return false;

    if (!tracker.tick(platformVideoResetComboHeld()))
        return false;

    settings->videoOutputMode = VideoOutputMode::Default;
    settings->saveOptions();
    mc->applyVideoOutputMode(VideoOutputMode::Default);
    feedbackTicks = 60;
    if (mc->sndManager != nullptr)
        mc->sndManager->playSoundFX("random.action", 1.0f, 1.25f);
    return true;
}

inline void drawVideoResetBanner(GuiScreen *screen, FontRenderer *fontRenderer,
                                 int_t width, int_t ticks)
{
    if (ticks <= 0 || screen == nullptr || fontRenderer == nullptr)
        return;

    const std::string notice = uiText("Video Output reset to Default");
    const int_t boxW = fontRenderer->getStringWidth(notice) + 12;
    const int_t boxX = (width - boxW) / 2;
    Gui::drawRect(boxX, 4, boxX + boxW, 18, static_cast<int_t>(0xaa000000u));
    screen->drawCenteredString(fontRenderer, notice, width / 2, 7, 0xffff55);
}
