#pragma once

#ifdef PS2_PLATFORM

#include "net/minecraft/src/GuiScreen.h"

class GuiPs2Playlist : public GuiScreen
{
public:
    explicit GuiPs2Playlist(GuiScreen *parentScreen = nullptr);
    ~GuiPs2Playlist() override = default;

    void initGui() override;
    void drawScreen(int_t mouseX, int_t mouseY, float_t partialTick) override;
    void updateScreen() override;
    void onGuiClosed() override;
    void handleSpecializedMenuInput() override;
    bool usesSpecializedMenuNavigation() const override { return true; }

private:
    void closeScreen();

    GuiScreen *parentScreen;
    unsigned short m_prevHeld;
};

#endif // PS2_PLATFORM
