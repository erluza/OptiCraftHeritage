#pragma once

#include "mods/IMod.h"
#include "java/Type.h"

#include <string>
#include <vector>

class Minecraft;
class NetClientHandler;

// Tourmaline SMP Utils: multiplayer-only Legacy-style toolkit.
// Keeps a server player list, server/session info, quick chat helpers,
// join/leave notices and a per-server last-death marker. Everything is
// client-side quality of life built from data the server already sends.
class TourmalineSmpMod : public IMod
{
public:
    TourmalineSmpMod();
    ~TourmalineSmpMod() override;

    std::string getId() const override { return "tourmalinesmp"; }
    std::string getName() const override { return "Tourmaline SMP Utils"; }
    std::string getVersion() const override { return "v1.0"; }
    std::string getDescription() const override
    {
        return "Multiplayer SMP toolkit: player list, server info, quick chat and alerts";
    }
    std::string getAuthor() const override { return "OptiCraft"; }

    bool isEnabled() const override { return m_enabled; }
    void setEnabled(bool state) override;
    bool isRemovable() const override { return false; }

    bool hasSettings() const override { return true; }
    void openSettings(Minecraft *mc) override;

    void onInit(Minecraft *mc) override;
    void onTick() override;

    // True only while a live client connection to a multiplayer world exists.
    static bool isMultiplayerSession(Minecraft *mc);
    static NetClientHandler *getHandler(Minecraft *mc);

    bool alertsEnabled() const { return m_alertsEnabled; }
    void setAlertsEnabled(bool enabled);
    bool skinRestorerEnabled() const { return m_skinRestorerEnabled; }
    void setSkinRestorerEnabled(bool enabled);
    bool preferPremiumSkin() const { return m_preferPremiumSkin; }
    void setPreferPremiumSkin(bool prefer);

    struct DeathRecord
    {
        bool valid = false;
        int x = 0;
        int y = 0;
        int z = 0;
        int dim = 0;
    };

    const DeathRecord &lastDeath() const { return m_lastDeath; }
    long_t sessionStartMs() const { return m_sessionStartMs; }

private:
    void loadConfig();
    void saveConfig();
    std::string configPath() const;
    std::string baseDir() const;
    std::string deathPath(const std::string &host) const;

    void syncSession();
    void updateAlerts();
    void trackDeath();
    void updateHotkey();
    void loadDeath(const std::string &host);
    void saveDeath(const std::string &host);

    Minecraft *m_mc = nullptr;
    bool m_enabled = true;
    bool m_alertsEnabled = true;
    bool m_skinRestorerEnabled = false;
    bool m_preferPremiumSkin = true;
    bool m_configLoaded = false;

    bool m_comboWasPressed[2] = {false, false};

    NetClientHandler *m_sessionHandler = nullptr;
    long_t m_sessionStartMs = 0;
    int m_alertTicks = 0;
    bool m_alertsPrimed = false;
    std::vector<std::string> m_alertKnown;

    bool m_deadLatch = false;
    DeathRecord m_lastDeath;
    std::string m_deathHost;
};
