#pragma once

#include "GuiScreen.h"
#include "platform/VideoOutputModePolicy.h"

#include <string>

class GameSettings;
class GuiButton;

class GuiGeneralVideoSettings : public GuiScreen
{
public:
    GuiGeneralVideoSettings(GuiScreen *parent, GameSettings *settings);

    void initGui() override;
    void updateScreen() override;
    void actionPerformed(GuiButton *button) override;
    void drawScreen(int_t mouseX, int_t mouseY, float_t partialTick) override;

private:
    GuiScreen *parentScreen;
    GameSettings *settings;
    std::string screenTitle;
    VideoResetComboTracker videoResetTracker;
    int_t videoResetFeedbackTicks;
};