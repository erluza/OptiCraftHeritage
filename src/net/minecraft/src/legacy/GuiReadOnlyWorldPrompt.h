#pragma once

#include "net/minecraft/src/GuiScreen.h"
#include "net/minecraft/src/WorldPackReader.h"

#include <string>

// The modal shown when a world folder is chosen in GuiReadOnlyWorldBrowser.
// When the active save storage is USB it offers both importing the world into
// the normal save list (fully playable and writable) and opening it in place
// read-only. On a memory card only the read-only action is available. Cancel
// (or back) returns to the browser with its folder restored.
class GuiReadOnlyWorldPrompt : public GuiScreen
{
public:
    GuiReadOnlyWorldPrompt(GuiScreen *parentBrowser, GuiScreen *worldListScreen,
                           const WorldPackInfo &world);
    ~GuiReadOnlyWorldPrompt() override = default;

    void initGui() override;
    void updateScreen() override;
    void drawScreen(int_t mouseX, int_t mouseY, float_t partialTick) override;
    void keyTyped(char_t c, int_t key) override;

protected:
    bool usesSpecializedMenuNavigation() const override { return true; }
    bool allowsPlatformPointerInput() const override { return true; }
    void actionPerformed(GuiButton *button) override;

private:
    void layoutPrompt();
    void rebuildButtons();
    void syncSelection();
    void moveSelection(int_t direction);
    void activateSelection();
    void goBack();
    void playReadOnly();
    void importWorld();
    void setStatus(const std::string &message, bool error);

    GuiScreen *parentBrowser;
    GuiScreen *worldListScreen;
    WorldPackInfo worldInfo;

    bool importAllowed = false;
    bool statusIsError = false;
    int_t selectedIndex = -1;
    int_t rowHeight = 18;
    int_t rowSpacing = 4;
    int_t panelX = 0;
    int_t panelY = 0;
    int_t panelWidth = 0;
    int_t panelHeight = 0;
    int_t contentX = 0;
    int_t contentWidth = 0;
    int_t detailY = 0;
    int_t bodyY = 0;
    int_t statusY = 0;
    int_t buttonsY = 0;

    std::string bodyText;
    std::string statusMessage;
};
