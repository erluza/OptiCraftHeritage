#include "LegacyReadOnlyWorld.h"

#include "net/minecraft/src/AnvilSaveConverter.h"
#include "net/minecraft/src/Minecraft.h"
#include "net/minecraft/src/PlayerControllerCreative.h"
#include "net/minecraft/src/PlayerControllerSP.h"
#include "net/minecraft/src/RegionFileCache.h"
#include "net/minecraft/src/WorldInfo.h"
#include "net/minecraft/src/WorldPackReader.h"
#include "net/minecraft/src/WorldSettings.h"
#include "net/minecraft/src/WorldType.h"
#include "platform/Log.h"
#include "platform/Storage.h"
#include "platform/storage/PathUtils.h"

#if PLATFORM_PS2
#include "ps2/storage/save/Ps2SaveStorage.h"
#endif

#include <memory>
#include <string>

namespace
{
// The world directory must be the last component, so the save format can be
// rooted at its parent and addressed by that one name. Parsing level.dat
// through the same WorldInfo path the normal world list uses keeps the checks
// identical to what the game itself accepts.
struct ResolvedWorld
{
    std::string baseDirectory;
    std::string directoryName;
    std::string displayName;
    int gameType = 0;
};

bool resolveWorld(const std::string &worldPath, ResolvedWorld &out, std::string &outError)
{
    out = ResolvedWorld();
    outError.clear();

    std::string normalized = PlatformStorage::normalizeSlashes(worldPath);
    while (normalized.size() > 1 && normalized.back() == '/')
        normalized.pop_back();

    if (normalized.empty() || normalized == "/")
    {
        outError = "This folder is not a world.";
        return false;
    }

    std::string baseDirectory = PlatformStorage::parent(normalized);
    // A device root keeps its separator: "mass:" + "world" must not become
    // the host-less "mass:world" for drivers that expect "mass:/world".
    if (!baseDirectory.empty() && baseDirectory.back() == ':')
        baseDirectory.push_back('/');

    const std::size_t slash = normalized.find_last_of('/');
    const std::string directoryName =
        slash == std::string::npos ? normalized : normalized.substr(slash + 1);
    if (baseDirectory.empty() || directoryName.empty())
    {
        outError = "This folder is not a world.";
        return false;
    }

    // AnvilSaveConverter's read-only flag is what reaches AnvilSaveHandler and
    // AnvilChunkLoader. Building it does not alter the folder: the base
    // directory already exists, and every write below is gated by the flag.
    std::unique_ptr<AnvilSaveConverter> format(new AnvilSaveConverter(baseDirectory, true));
    std::unique_ptr<WorldInfo> info(format->getWorldInfo(directoryName));
    if (info == nullptr)
    {
        outError = "No readable level.dat was found in this folder.";
        return false;
    }

    if (info->getSaveVersion() != 19133)
    {
        outError = "Only Minecraft 1.2.5 (Anvil) worlds can be opened read-only.";
        return false;
    }

    out.baseDirectory = baseDirectory;
    out.directoryName = directoryName;
    out.displayName = info->getWorldName();
    if (out.displayName.empty())
        out.displayName = directoryName;
    out.gameType = info->getGameType();
    return true;
}
}

namespace LegacyReadOnlyWorld
{
bool isPlayable(const std::string &worldPath, std::string &outWorldName,
                std::string &outError)
{
    ResolvedWorld resolved;
    if (!resolveWorld(worldPath, resolved, outError))
    {
        outWorldName.clear();
        return false;
    }
    outWorldName = resolved.displayName;
    return true;
}

bool play(Minecraft *mc, const std::string &worldPath, std::string &outError)
{
    outError.clear();
    if (mc == nullptr)
    {
        outError = "The game is not ready.";
        return false;
    }

    // displayGuiScreen(nullptr) can purge the picker that owns the caller's
    // string, so keep an independent copy before any screen changes.
    const std::string sourcePath = worldPath;

    ResolvedWorld resolved;
    if (!resolveWorld(sourcePath, resolved, outError))
        return false;

    // No world is loaded while this menu runs, so the cache cannot hold a
    // region file in use. Dropping it guarantees the read-only flag on this
    // world's handles is the one the cache will see (the cache is keyed by
    // path, and a menu visit may have cached the same path writable). If a
    // world is somehow still current, leave its open regions alone: startWorld
    // saves it before replacing it.
    if (mc->theWorld == nullptr)
        RegionFileCache::clearCache();

    std::unique_ptr<AnvilSaveConverter> format(
        new AnvilSaveConverter(resolved.baseDirectory, true));

    // Match the normal world list: the pad starts as the save's own game mode,
    // so a creative save is not dropped into a survival controller.
    delete mc->playerController;
    mc->playerController = resolved.gameType == 0
        ? static_cast<PlayerController *>(new PlayerControllerSP(mc))
        : static_cast<PlayerController *>(new PlayerControllerCreative(mc));

    // The settings object is only consumed if level.dat turns out to be
    // unreadable at this point; supplying a valid one avoids a null deref
    // instead of relying on the earlier validation alone.
    WorldType::initialize();
    WorldSettings settings(0, resolved.gameType, true, false, WorldType::DEFAULT);

    // Leave the menu stack first (this also purges the picker that called us),
    // then start the world, then enter gameplay.
    mc->displayGuiScreen(nullptr);
    mc->startWorld(format.get(), resolved.directoryName, resolved.displayName, &settings);
    mc->displayGuiScreen(nullptr);

    MC_LOG_INFO("world", "Opened read-only world '%s' from '%s'\n",
                resolved.displayName.c_str(), sourcePath.c_str());
    return true;
}

bool canImportToActiveStorage()
{
#if PLATFORM_PS2
    // Importing into a PS2 memory card is deliberately not offered: the card
    // is tiny and the USB browser exists to play USB worlds in place. When the
    // boot save choice is USB, the normal world list already lives on the same
    // device, so the world can be copied there and played/saved normally.
    return Ps2SaveStorage::target() == Ps2SaveStorage::Target::MassStorage;
#elif PLATFORM_PC
    // Desktop saves always live in the normal writable .minecraft/saves tree.
    return true;
#else
    return false;
#endif
}

bool importToActiveStorage(Minecraft *mc, const std::string &worldPath,
                           std::string &outWorldDir, std::string &outError)
{
    outWorldDir.clear();
    outError.clear();
    if (mc == nullptr)
    {
        outError = "The game is not ready.";
        return false;
    }
    if (!canImportToActiveStorage())
    {
#if PLATFORM_PS2
        outError = "Import is only available when saving worlds to USB.";
#else
        outError = "Import is not available with the current save storage.";
#endif
        return false;
    }

    // Read the folder through the same metadata path the importer uses so the
    // copy gets the full world (overworld, dimensions, players, data files)
    // and never silently accepts a folder that has no level.dat.
    WorldPackInfo info;
    if (!WorldPackReader::readDirectoryInfo(worldPath, info))
    {
        outError = info.error.empty() ? "This world could not be read." : info.error;
        return false;
    }

    std::string dataDir;
#if PLATFORM_PS2
    dataDir = Ps2SaveStorage::rootFor(Ps2SaveStorage::Target::MassStorage);
#else
    File *directory = Minecraft::getMinecraftDir();
    if (directory != nullptr)
        dataDir = directory->toString();
#endif
    if (dataDir.empty() || PlatformStorage::hasPrefix(dataDir, "nosave:"))
    {
        outError = "Save storage is not available.";
        return false;
    }

    const std::string savesDir = WorldPackReader::savesDirectory(dataDir);
    if (savesDir.empty())
    {
        outError = "Save storage is not available.";
        return false;
    }
    const std::string desiredName = info.levelName.empty() ? info.name : info.levelName;
    std::string worldDir;
    std::string error;
    if (!WorldPackReader::importDirectoryTo(info, savesDir, desiredName, worldDir, error))
    {
        outError = error.empty() ? "Could not import the world." : error;
        return false;
    }

    outWorldDir = worldDir;
    MC_LOG_INFO("worldimport", "Imported USB world '%s' -> '%s'\n",
                worldPath.c_str(), worldDir.c_str());
    return true;
}
}
