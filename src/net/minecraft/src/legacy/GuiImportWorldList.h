#pragma once

#include "GuiScreen.h"
#include "WorldPackReader.h"

#include <string>
#include <vector>

class GuiSlotImportWorlds;
class GuiButton;

class GuiImportWorldList : public GuiScreen
{
public:
    explicit GuiImportWorldList(GuiScreen *parent);
    ~GuiImportWorldList() override;

    void initGui() override;
    void updateScreen() override;
    void actionPerformed(GuiButton *button) override;
    void drawScreen(int_t mouseX, int_t mouseY, float_t partialTick) override;
    void keyTyped(char_t c, int_t key) override;
    void handleSpecializedMenuInput() override;
    bool allowsPlatformPointerInput() const override { return true; }

    FontRenderer *getFont() { return fontRenderer; }
    const std::vector<WorldPackInfo> &getWorlds() const { return availableWorlds; }
    int_t getSelectedWorldIndex() const { return selectedIndex; }
    void setSelectedWorldIndex(int_t index);
    void setPendingConfirmIndex(int_t index) { pendingConfirmIndex = index; }
    GuiScreen *getParent() const { return parentScreen; }

protected:
    // This screen owns the D-pad: the list rows are not GuiButtons, so the
    // generic Java-UI navigation ring cannot select them.
    bool usesSpecializedMenuNavigation() const override { return true; }

private:
    void scanWorlds();

    GuiScreen *parentScreen;
    GuiSlotImportWorlds *slotList = nullptr;
    std::vector<WorldPackInfo> availableWorlds;
    std::vector<std::string> debugLogs;
    std::string screenTitle;
    std::string emptyMessage1;
    std::string emptyMessage2;
    int_t selectedIndex = -1;
    int_t pendingConfirmIndex = -1;
    bool scanned = false;

    friend class GuiSlotImportWorlds;
};
