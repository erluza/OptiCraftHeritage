#pragma once

#ifdef PS2_PLATFORM

#include "mods/IMod.h"

class Minecraft;

class Ps2PlaylistMod : public IMod
{
public:
    Ps2PlaylistMod();
    ~Ps2PlaylistMod() override;

    std::string getId() const override { return "ps2playlist"; }
    std::string getName() const override { return "PS2 Music Player"; }
    std::string getVersion() const override { return "v1.0"; }
    std::string getDescription() const override
    {
        return "Background music player: add MP3 or WAV files to music/ next to the ELF.";
    }
    std::string getAuthor() const override { return "OCH-EX"; }

    bool isEnabled() const override { return m_enabled; }
    void setEnabled(bool state) override;

    bool hasSettings() const override { return true; }
    void openSettings(Minecraft *mc) override;

    void onInit(Minecraft *mc) override;
    void onTick() override;

private:
    Minecraft *m_mc;
    bool m_enabled;
    bool m_comboWasPressed;
};

#endif // PS2_PLATFORM
