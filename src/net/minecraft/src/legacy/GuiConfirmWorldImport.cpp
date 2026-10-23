#include "GuiConfirmWorldImport.h"

#include "GuiImportWorldList.h"
#include "java/File.h"
#include "net/minecraft/src/FontRenderer.h"
#include "net/minecraft/src/GuiButton.h"
#include "net/minecraft/src/Minecraft.h"
#include "net/minecraft/src/SoundManager.h"
#include "platform/Log.h"
#include "platform/PlatformConfig.h"
#include "platform/Storage.h"

#if PLATFORM_PS2 || PLATFORM_WII
#include "platform/Input.h"
#endif

#include <string>

namespace
{
const std::string SECTION = "\xc2\xa7";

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
}

GuiConfirmWorldImport::GuiConfirmWorldImport(GuiScreen *parent, const WorldPackInfo &world)
    : parentScreen(parent)
    , worldInfo(world)
{
}

void GuiConfirmWorldImport::initGui()
{
    clearControlList();
    controlList.push_back(new GuiButton(1, width / 2 - 155, height - 52, 150, 20, "Import World"));
    controlList.push_back(new GuiButton(2, width / 2 + 5, height - 52, 150, 20, "Cancel"));
}

void GuiConfirmWorldImport::actionPerformed(GuiButton *button)
{
    if (button == nullptr || !button->enabled)
        return;

    if (button->id == 2)
    {
        mc->displayGuiScreen(parentScreen);
        return;
    }
    if (button->id != 1)
        return;

    std::string dataDir;
    if (Minecraft::getMinecraftDir() != nullptr)
        dataDir = Minecraft::getMinecraftDir()->toString();
    const std::string savesDir = WorldPackReader::savesDirectory(dataDir);
    const std::string desiredName = worldInfo.levelName.empty() ? worldInfo.name : worldInfo.levelName;

    std::string worldDir;
    std::string error;
    if (!WorldPackReader::importTo(worldInfo, savesDir, desiredName, worldDir, error))
    {
        isError = true;
        statusMessage = error.empty() ? "Could not import the world." : error;
        MC_LOG_ERROR("worldimport", "Import failed for '%s': %s\n",
                     worldInfo.fileName.c_str(), statusMessage.c_str());
        return;
    }

    if (mc->sndManager != nullptr)
        mc->sndManager->playSoundFX("random.click", 1.0f, 1.0f);

    // The world list reloads its saves in initGui(), so returning there makes
    // the imported world visible immediately. The import list keeps this
    // confirmation screen in its parent chain for the cancel path.
    GuiScreen *target = parentScreen;
    auto *list = dynamic_cast<GuiImportWorldList *>(parentScreen);
    if (list != nullptr && list->getParent() != nullptr)
        target = list->getParent();
    mc->displayGuiScreen(target);
}

void GuiConfirmWorldImport::keyTyped(char_t c, int_t key)
{
    if (key == 1)
    {
        mc->displayGuiScreen(parentScreen);
        return;
    }
    GuiScreen::keyTyped(c, key);
}

void GuiConfirmWorldImport::handleSpecializedMenuInput()
{
#if PLATFORM_PS2 || PLATFORM_WII
    const PlatformTextInputSnapshot pad = platformTextInputSnapshot(platformMenuPad());
    if ((pad.pressed & (PLATFORM_TEXT_BACK | PLATFORM_TEXT_CLOSE)) != 0)
    {
        mc->displayGuiScreen(parentScreen);
        return;
    }
#endif
}

void GuiConfirmWorldImport::drawScreen(int_t mouseX, int_t mouseY, float_t partialTick)
{
    drawDefaultBackground();

    drawCenteredString(fontRenderer, "Import World", width / 2, 18, 0xFFFFFF);

    const int_t startY = 46;
    drawCenteredString(fontRenderer, SECTION + "e" + worldInfo.name, width / 2, startY, 0xFFFFFF);
    drawCenteredString(fontRenderer,
        SECTION + "7By: " + (worldInfo.author.empty() ? "Unknown" : worldInfo.author),
        width / 2, startY + 16, 0x888888);
    drawCenteredString(fontRenderer,
        SECTION + "8" + fontRenderer->trimStringToWidth(worldInfo.description, width - 40),
        width / 2, startY + 32, 0x888888);

    const std::string levelName = worldInfo.levelName.empty() ? worldInfo.name : worldInfo.levelName;
    drawCenteredString(fontRenderer,
        SECTION + "fLevel: " + SECTION + "a" + levelName +
        "  " + SECTION + "fVersion: " + SECTION + "a" + worldInfo.version,
        width / 2, startY + 52, 0xFFFFFF);
    drawCenteredString(fontRenderer,
        SECTION + "fPackage: " + SECTION + "a" + worldInfo.fileName +
        "  " + SECTION + "7(" + formatWorldSize(worldInfo.worldBytes) + ")",
        width / 2, startY + 68, 0xFFFFFF);

    drawCenteredString(fontRenderer,
        SECTION + "7The world will be copied to your save storage.",
        width / 2, startY + 92, 0x888888);
    drawCenteredString(fontRenderer,
        SECTION + "7Existing worlds are not overwritten.",
        width / 2, startY + 104, 0x888888);

    if (!statusMessage.empty())
    {
        drawCenteredString(fontRenderer,
            fontRenderer->trimStringToWidth(statusMessage, width - 40),
            width / 2, startY + 122, isError ? 0xFF5555 : 0x55FF55);
    }

    GuiScreen::drawScreen(mouseX, mouseY, partialTick);
}
