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

#if PLATFORM_PS2
#include "ps2/storage/save/Ps2SaveStorage.h"
#include "ps2/storage/save/Ps2MemoryCard.h"
#endif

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
    controlList.push_back(new GuiButton(1, width / 2 - 155, height - 35, 150, 20, "Import World"));
    controlList.push_back(new GuiButton(2, width / 2 + 5, height - 35, 150, 20, "Cancel"));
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

#if PLATFORM_PS2
    if (Ps2SaveStorage::target() == Ps2SaveStorage::Target::MemoryCard)
    {
        const std::int64_t freeBytes = Ps2MemoryCard::getFreeBytes();
        if (freeBytes >= 0 && worldInfo.worldBytes > freeBytes)
        {
            isError = true;
            statusMessage = "Cannot import: World needs " + formatWorldSize(worldInfo.worldBytes) +
                            ", but Memory Card only has " + formatWorldSize(freeBytes) + " free.";
            MC_LOG_WARN("worldimport", "Blocked import to mc0: needs %lld, free %lld\n",
                        (long long)worldInfo.worldBytes, (long long)freeBytes);
            return;
        }
    }
#endif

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

    drawCenteredString(fontRenderer, "Import World", width / 2, 12, 0xFFFFFF);

    drawCenteredString(fontRenderer, SECTION + "e" + worldInfo.name, width / 2, 26, 0xFFFFFF);

    const std::string author = worldInfo.author.empty() ? "Unknown" : worldInfo.author;
    drawCenteredString(fontRenderer,
        SECTION + "7By: " + SECTION + "f" + author +
        "   " + SECTION + "7Version: " + SECTION + "f" + worldInfo.version,
        width / 2, 38, 0xAAAAAA);

    const std::string archiveStr = formatWorldSize(worldInfo.archiveSize);
    const std::string neededStr = formatWorldSize(worldInfo.worldBytes);
    drawCenteredString(fontRenderer,
        SECTION + "fPackage: " + SECTION + "a" + worldInfo.fileName +
        "  " + SECTION + "7(" + archiveStr + " -> " + neededStr + ")",
        width / 2, 50, 0xFFFFFF);

    bool isMemoryCard = false;
    std::string destLabel = "Save Storage";
    std::int64_t freeBytes = -1;

#if PLATFORM_PS2
    if (Ps2SaveStorage::target() == Ps2SaveStorage::Target::MemoryCard)
    {
        isMemoryCard = true;
        destLabel = "Memory Card (mc0:)";
        freeBytes = Ps2MemoryCard::getFreeBytes();
    }
    else if (Ps2SaveStorage::target() == Ps2SaveStorage::Target::MassStorage)
    {
        destLabel = "USB Mass Storage (mass:)";
    }
#endif

    std::string destDetail = SECTION + "7Target: " + SECTION + (isMemoryCard ? "e" : "a") + destLabel;
    if (freeBytes >= 0)
        destDetail += "  " + SECTION + "7Free: " + SECTION + "f" + formatWorldSize(freeBytes);
    drawCenteredString(fontRenderer, destDetail, width / 2, 62, 0xFFFFFF);

    // Warning section
    if (isMemoryCard)
    {
        const bool tooLarge = worldInfo.worldBytes > (7LL * 1024LL * 1024LL) ||
                              (freeBytes >= 0 && worldInfo.worldBytes > freeBytes);
        if (tooLarge)
        {
            drawCenteredString(fontRenderer,
                SECTION + "c[WARNING: LIMITED MEMORY CARD STORAGE]",
                width / 2, 78, 0xFF5555);
            drawCenteredString(fontRenderer,
                SECTION + "eThis world requires ~" + neededStr + " uncompressed (PS2 Memory Card has 8 MB).",
                width / 2, 90, 0xFFFF55);
            drawCenteredString(fontRenderer,
                SECTION + "eImporting to Memory Card may fail, corrupt, or exhaust storage.",
                width / 2, 102, 0xFFFF55);
            drawCenteredString(fontRenderer,
                SECTION + "bSwitching save storage to USB (mass:) is strongly recommended.",
                width / 2, 114, 0x55FFFF);
        }
        else
        {
            drawCenteredString(fontRenderer,
                SECTION + "eNotice: This world requires approximately " + neededStr + " of storage.",
                width / 2, 80, 0xFFFF55);
            drawCenteredString(fontRenderer,
                SECTION + "7Ensure sufficient free storage is available on your Memory Card.",
                width / 2, 94, 0x888888);
            drawCenteredString(fontRenderer,
                SECTION + "7Existing worlds are never overwritten.",
                width / 2, 108, 0x888888);
        }
    }
    else
    {
        drawCenteredString(fontRenderer,
            SECTION + "aStorage device: " + destLabel,
            width / 2, 80, 0x55FF55);
        drawCenteredString(fontRenderer,
            SECTION + "7Ensure sufficient free storage is available (~" + neededStr + ").",
            width / 2, 94, 0x888888);
        drawCenteredString(fontRenderer,
            SECTION + "7Existing worlds are never overwritten.",
            width / 2, 108, 0x888888);
    }

    if (!statusMessage.empty())
    {
        drawCenteredString(fontRenderer,
            fontRenderer->trimStringToWidth(statusMessage, width - 24),
            width / 2, 128, isError ? 0xFF5555 : 0x55FF55);
    }

    GuiScreen::drawScreen(mouseX, mouseY, partialTick);
}
