#pragma once

#include <string>

class Minecraft;

// Opens a Minecraft save in place, without copying it into the active save
// storage and without writing to it. The save format is built read-only, so
// the session lock, level.dat, region files and map storage are all skipped on
// the write side.
//
// This is the console path for worlds that live on a USB drive or memory card:
// a 1.2.5 Anvil world can be played where it already is, even when the active
// save target is a different device. Only 19133 (Anvil, 1.2.5) saves are
// accepted; converting an older save would require writing to the source.
namespace LegacyReadOnlyWorld
{
    // Validates `worldPath` (a directory that contains level.dat) and starts
    // the world. Returns false and fills `outError` when the folder is not a
    // readable 1.2.5 save. On success the current menu screen has been left and
    // gameplay owns the display.
    bool play(Minecraft *mc, const std::string &worldPath, std::string &outError);

    // Checks the same conditions without changing screens. Used by pickers to
    // explain why a folder cannot be opened before they act on it.
    bool isPlayable(const std::string &worldPath, std::string &outWorldName,
                    std::string &outError);

    // True when the active save storage can receive an imported world. The
    // console prompt only offers Import while saving worlds to USB; a memory
    // card keeps the read-only path because it cannot hold arbitrary saves.
    bool canImportToActiveStorage();

    // Copies a 1.2.5 world folder into the active save storage as a normal,
    // fully writable save. The source folder is left untouched. Used by the
    // USB Worlds prompt's Import action; the caller returns to the normal
    // world list after this succeeds.
    bool importToActiveStorage(Minecraft *mc, const std::string &worldPath,
                               std::string &outWorldDir, std::string &outError);
}
