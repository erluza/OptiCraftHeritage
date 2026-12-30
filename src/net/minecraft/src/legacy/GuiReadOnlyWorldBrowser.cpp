#include "GuiReadOnlyWorldBrowser.h"

#include "GuiReadOnlyWorldPrompt.h"
#include "LegacyReadOnlyWorld.h"
#include "WorldPackReader.h"
#include "net/minecraft/src/Minecraft.h"
#include "platform/PlatformConfig.h"

#if PLATFORM_PS2
#include "ps2/storage/Ps2Storage.h"
#endif

namespace
{
std::string usbRoot()
{
#if PLATFORM_PS2
    // Start on the USB drive when one is mounted. The location list still
    // offers the memory card and the install folder if it is not.
    return Ps2Storage::massRoot();
#else
    return std::string();
#endif
}
}

GuiReadOnlyWorldBrowser::GuiReadOnlyWorldBrowser(GuiScreen *parent)
    : GuiFileBrowser(parent, nullptr, nullptr, {},
                     LegacyReadOnlyWorld::canImportToActiveStorage()
                         ? "USB Worlds" : "USB Worlds (Read-Only)",
                     FileBrowserMode::WorldFolders, usbRoot())
    , worldListScreen(parent)
{
}

void GuiReadOnlyWorldBrowser::initGui()
{
    GuiFileBrowser::initGui();
    if (!restoreFolder.empty())
    {
        const std::string folder = restoreFolder;
        restoreFolder.clear();
        showFolder(folder);
    }
}

bool GuiReadOnlyWorldBrowser::onWorldFolderChosen(const std::string &path)
{
    WorldPackInfo world;
    if (!WorldPackReader::readDirectoryInfo(path, world))
    {
        setStatusMessage(world.error.empty() ? "This world could not be opened." : world.error, true);
        return true;
    }

    // Keep the folder so Cancel/Back from the prompt lands back where the
    // player was instead of resetting the browser to the location list.
    restoreFolder = currentFolderPath();
    mc->displayGuiScreen(new GuiReadOnlyWorldPrompt(this, worldListScreen, world));

    // Always handled: a world folder is not a directory to browse into. The
    // prompt replaces this screen until the player chooses an action or goes
    // back to it.
    return true;
}
