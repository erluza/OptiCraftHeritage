#include "GuiReadOnlyWorldPrompt.h"

#include "LegacyGuiButton.h"
#include "LegacyMenuHints.h"
#include "LegacyMenuNavigation.h"
#include "LegacyOptionsPanel.h"
#include "LegacyReadOnlyWorld.h"
#include "LegacySceneLayout.h"
#include "net/minecraft/src/FontRenderer.h"
#include "net/minecraft/src/GameSettings.h"
#include "net/minecraft/src/GuiButton.h"
#include "net/minecraft/src/Minecraft.h"
#include "net/minecraft/src/SoundManager.h"
#include "pc/lwjgl/Keyboard.h"
#include "platform/PlatformConfig.h"

#if PLATFORM_PS2 || PLATFORM_WII || PLATFORM_PSP
#include "platform/Input.h"
#endif

#include <algorithm>
#include <string>

namespace
{
constexpr int_t BUTTON_IMPORT = 1;
constexpr int_t BUTTON_CANCEL = 2;
constexpr int_t BUTTON_READ_ONLY = 4;

constexpr int_t PANEL_TOP_PADDING = 10;
constexpr int_t PANEL_BOTTOM_PADDING = 10;
constexpr int_t PANEL_SIDE_PADDING = 12;
constexpr int_t TEXT_LINE_HEIGHT = 10;
constexpr int_t SECTION_GAP = 6;

std::string formatWorldSize(std::int64_t bytes)
{
    if (bytes < 0)
        return "unknown";
    if (bytes < 1024)
        return std::to_string(bytes) + " B";
    if (bytes < 1024 * 1024)
        return std::to_string((bytes + 1023) / 1024) + " KB";

    const std::int64_t megabytes = bytes / (1024 * 1024);
    const std::int64_t tenth = ((bytes % (1024 * 1024)) * 10) / (1024 * 1024);
    return std::to_string(megabytes) + "." + std::to_string(tenth) + " MB";
}

void drawPanelTitle(FontRenderer *font, const std::string &text, int_t centerX, int_t y)
{
    if (font == nullptr)
        return;
    const int_t x = centerX - font->getStringWidth(text) / 2;
    font->drawString(text, x + 1, y + 1, 0xd0d0d0);
    font->drawString(text, x, y, 0x303030);
}
}

GuiReadOnlyWorldPrompt::GuiReadOnlyWorldPrompt(GuiScreen *parentBrowserValue,
    GuiScreen *worldListScreenValue, const WorldPackInfo &world)
    : parentBrowser(parentBrowserValue)
    , worldListScreen(worldListScreenValue)
    , worldInfo(world)
{
}

void GuiReadOnlyWorldPrompt::layoutPrompt()
{
    importAllowed = LegacyReadOnlyWorld::canImportToActiveStorage();

    if (importAllowed)
    {
        bodyText = "Import copies this world into your save storage for normal play.\n"
                   "Read-Only opens it in place without saving changes.";
    }
    else
    {
#if PLATFORM_PS2
        bodyText = "Saving is set to Memory Card, so importing is disabled.\n"
                   "This world can only be played Read-Only without saving.";
#else
        bodyText = "Import is not available with the current save storage.\n"
                   "This world can only be played Read-Only without saving.";
#endif
    }

    rowHeight = legacyScaleToScreen(height, 20, 18, 20);
    rowSpacing = 4;
    const int_t buttonCount = importAllowed ? 3 : 2;

    panelWidth = std::min<int_t>(300, std::max<int_t>(1, width - 20));
    contentX = 0;
    contentWidth = std::max<int_t>(40, panelWidth - PANEL_SIDE_PADDING * 2);

    const int_t bodyHeight = fontRenderer != nullptr
        ? std::max<int_t>(TEXT_LINE_HEIGHT, fontRenderer->splitStringWidth(bodyText, contentWidth - 8))
        : TEXT_LINE_HEIGHT * 2;
    const int_t buttonBlockHeight = buttonCount * rowHeight + (buttonCount - 1) * rowSpacing;

    panelHeight = PANEL_TOP_PADDING + TEXT_LINE_HEIGHT * 3 + SECTION_GAP + bodyHeight +
        SECTION_GAP + TEXT_LINE_HEIGHT + SECTION_GAP + buttonBlockHeight + PANEL_BOTTOM_PADDING;
    panelX = (width - panelWidth) / 2;
    panelY = std::max<int_t>(4, (height - panelHeight) / 2);
    contentX = panelX + PANEL_SIDE_PADDING;

    detailY = panelY + PANEL_TOP_PADDING + TEXT_LINE_HEIGHT * 2;
    bodyY = detailY + TEXT_LINE_HEIGHT + SECTION_GAP;
    statusY = bodyY + bodyHeight + SECTION_GAP;
    buttonsY = statusY + TEXT_LINE_HEIGHT + SECTION_GAP;
}

void GuiReadOnlyWorldPrompt::initGui()
{
    layoutPrompt();
    selectedIndex = 0;
    rebuildButtons();
}

void GuiReadOnlyWorldPrompt::rebuildButtons()
{
    clearControlList();
    int_t y = buttonsY;
    auto addButton = [&](int_t id, const std::string &label)
    {
        controlList.push_back(new LegacyGuiButton(id, contentX, y, contentWidth, rowHeight, label));
        y += rowHeight + rowSpacing;
    };

    if (importAllowed)
        addButton(BUTTON_IMPORT, "Import World");
    addButton(BUTTON_READ_ONLY, "Play Read-Only");
    addButton(BUTTON_CANCEL, "Cancel");

    selectedIndex = std::max<int_t>(0, std::min<int_t>(selectedIndex,
        static_cast<int_t>(controlList.size()) - 1));
    syncSelection();
}

void GuiReadOnlyWorldPrompt::syncSelection()
{
    legacyApplyMenuSelection(controlList, selectedIndex);
}

void GuiReadOnlyWorldPrompt::moveSelection(int_t direction)
{
    if (controlList.empty() || direction == 0)
        return;
    const int_t next = legacyNextSelectableButton(controlList, selectedIndex, direction);
    if (next == selectedIndex)
        return;
    selectedIndex = next;
    syncSelection();
    if (mc != nullptr && mc->sndManager != nullptr)
        mc->sndManager->playSoundFX("random.focus", 1.0f, 1.0f);
}

void GuiReadOnlyWorldPrompt::activateSelection()
{
    if (selectedIndex < 0 || selectedIndex >= static_cast<int_t>(controlList.size()))
        return;
    GuiButton *button = controlList[selectedIndex];
    if (button == nullptr || !button->enabled)
        return;
    if (mc != nullptr && mc->sndManager != nullptr)
    {
        const char *sound = mc->gameSettings != nullptr && mc->gameSettings->legacyUI
            ? "random.action" : "random.click";
        mc->sndManager->playSoundFX(sound, 1.0f, 1.0f);
    }
    actionPerformed(button);
}

void GuiReadOnlyWorldPrompt::setStatus(const std::string &message, bool error)
{
    statusMessage = message;
    statusIsError = error;
}

void GuiReadOnlyWorldPrompt::goBack()
{
    if (mc == nullptr)
        return;
    if (mc->sndManager != nullptr)
        mc->sndManager->playSoundFX("random.back", 1.0f, 1.0f);
    mc->displayGuiScreen(parentBrowser);
}

void GuiReadOnlyWorldPrompt::playReadOnly()
{
    if (mc == nullptr)
        return;
    std::string error;
    if (!LegacyReadOnlyWorld::play(mc, worldInfo.filePath, error))
        setStatus(error.empty() ? "This world could not be opened." : error, true);
}

void GuiReadOnlyWorldPrompt::importWorld()
{
    if (mc == nullptr)
        return;
    std::string worldDir;
    std::string error;
    if (!LegacyReadOnlyWorld::importToActiveStorage(mc, worldInfo.filePath, worldDir, error))
    {
        setStatus(error.empty() ? "Could not import the world." : error, true);
        return;
    }

    if (mc->sndManager != nullptr)
        mc->sndManager->playSoundFX("random.click", 1.0f, 1.0f);
    // Show the normal world list again: displayGuiScreen re-runs its initGui,
    // which reloads saves and lists the newly imported playable world.
    GuiScreen *target = worldListScreen != nullptr ? worldListScreen : parentBrowser;
    mc->displayGuiScreen(target);
}

void GuiReadOnlyWorldPrompt::actionPerformed(GuiButton *button)
{
    if (button == nullptr || !button->enabled)
        return;
    switch (button->id)
    {
    case BUTTON_IMPORT:
        importWorld();
        return;
    case BUTTON_READ_ONLY:
        playReadOnly();
        return;
    case BUTTON_CANCEL:
        goBack();
        return;
    default:
        return;
    }
}

void GuiReadOnlyWorldPrompt::updateScreen()
{
    GuiScreen::updateScreen();

#if PLATFORM_PS2 || PLATFORM_WII || PLATFORM_PSP
    if (platformTextInputExclusive())
        return;

    const PlatformTextInputSnapshot pad = platformTextInputSnapshot(platformMenuPad());
    if (!pad.connected)
        return;

#if PLATFORM_PS2 || PLATFORM_PSP
    if ((pad.pressed & (PLATFORM_TEXT_CLOSE | PLATFORM_TEXT_BACK)) != 0)
    {
        goBack();
        return;
    }
#endif

    if ((pad.pressed & PLATFORM_TEXT_UP) != 0)
        moveSelection(-1);
    else if ((pad.pressed & PLATFORM_TEXT_DOWN) != 0)
        moveSelection(1);

#if PLATFORM_PS2 || PLATFORM_PSP
    if ((pad.pressed & PLATFORM_TEXT_TYPE) != 0)
        activateSelection();
#elif PLATFORM_WII
    if (!platformMenuPointerActive() && (pad.pressed & PLATFORM_TEXT_TYPE) != 0)
        activateSelection();
#endif

#if PLATFORM_WII
    if ((pad.pressed & PLATFORM_TEXT_BACK) != 0)
        goBack();
#endif
#endif
}

void GuiReadOnlyWorldPrompt::keyTyped(char_t c, int_t key)
{
    if (key == lwjgl::Keyboard::KEY_ESCAPE)
    {
        goBack();
        return;
    }
    if (key == lwjgl::Keyboard::KEY_UP)
    {
        moveSelection(-1);
        return;
    }
    if (key == lwjgl::Keyboard::KEY_DOWN)
    {
        moveSelection(1);
        return;
    }
    if (key == lwjgl::Keyboard::KEY_RETURN || key == lwjgl::Keyboard::KEY_SPACE)
    {
        activateSelection();
        return;
    }
    GuiScreen::keyTyped(c, key);
}

void GuiReadOnlyWorldPrompt::drawScreen(int_t mouseX, int_t mouseY, float_t partialTick)
{
    drawDefaultBackground();

    const int_t hovered = legacyHoveredSelectableButton(controlList, mouseX, mouseY);
    if (hovered >= 0)
        selectedIndex = hovered;
    syncSelection();

    LegacyOptionsLayout panelLayout{};
    panelLayout.panelX = panelX;
    panelLayout.panelY = panelY;
    panelLayout.panelWidth = panelWidth;
    panelLayout.panelHeight = panelHeight;
    LegacyOptionsPanel panel;
    panel.draw(panelLayout);

    drawPanelTitle(fontRenderer, "Open World", width / 2, panelY + PANEL_TOP_PADDING);

    const std::string name = worldInfo.name.empty() ? worldInfo.fileName : worldInfo.name;
    const std::string shownName = fontRenderer != nullptr
        ? fontRenderer->trimStringToWidth(name, contentWidth)
        : name;
    if (fontRenderer != nullptr)
        fontRenderer->drawString(shownName, width / 2 - fontRenderer->getStringWidth(shownName) / 2,
            panelY + PANEL_TOP_PADDING + TEXT_LINE_HEIGHT, 0x303030);

    std::string detail = worldInfo.saveVersion == 19133 ? "Minecraft 1.2.5" : "Older save";
    if (worldInfo.worldBytes > 0)
        detail += "  -  " + formatWorldSize(worldInfo.worldBytes);
    if (fontRenderer != nullptr)
    {
        detail = fontRenderer->trimStringToWidth(detail, contentWidth);
        fontRenderer->drawString(detail, width / 2 - fontRenderer->getStringWidth(detail) / 2,
            detailY, 0x505050);
    }

    if (fontRenderer != nullptr)
    {
        fontRenderer->drawSplitString(bodyText, contentX + 4, bodyY, contentWidth - 8, 0x404040);
        if (!statusMessage.empty())
        {
            const std::string shownStatus = fontRenderer->trimStringToWidth(statusMessage, contentWidth);
            fontRenderer->drawString(shownStatus,
                width / 2 - fontRenderer->getStringWidth(shownStatus) / 2, statusY,
                statusIsError ? 0xAA0000 : 0x006600);
        }
    }

    GuiScreen::drawScreen(mouseX, mouseY, partialTick);
    drawLegacyMenuHints(mc, width, height, true);
}
