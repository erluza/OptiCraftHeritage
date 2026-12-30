#pragma once

#include "GuiFileBrowser.h"

// A file-browser screen that treats any folder with a level.dat as a world.
// Selecting such a folder opens the read-only/import prompt instead of
// entering the world immediately; importing copies it into the active save
// target when that target is USB, while read-only opens it in place. Used by
// the console play menu for USB drives.
class GuiReadOnlyWorldBrowser : public GuiFileBrowser
{
public:
    explicit GuiReadOnlyWorldBrowser(GuiScreen *parent);

    void initGui() override;

protected:
    bool onWorldFolderChosen(const std::string &path) override;

private:
    GuiScreen *worldListScreen;
    std::string restoreFolder;
};
