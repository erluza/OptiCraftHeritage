#include "mods/tourmalinesmp/TourmalineSmpMod.h"
#include "mods/tourmalinesmp/TourmalineSmpMode.h"
#include "mods/tourmalinesmp/GuiTourmalineSmp.h"
#include "mods/tourmalinesmp/SkinRestorer.h"

#include "mods/ModManager.h"

#include "client/Minecraft.h"
#include "net/minecraft/src/EntityClientPlayerMP.h"
#include "net/minecraft/src/EntityPlayerSP.h"
#include "net/minecraft/src/GuiIngame.h"
#include "net/minecraft/src/GuiPlayerInfo.h"
#include "net/minecraft/src/NetClientHandler.h"
#include "net/minecraft/src/StringTranslate.h"
#include "net/minecraft/src/SoundManager.h"
#include "net/minecraft/src/World.h"
#include "net/minecraft/src/WorldProvider.h"
#include "platform/Storage.h"
#include "java/System.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if PLATFORM_PS2
#include "ps2/input/Ps2PadState.h"
#elif !PLATFORM_WII && !PLATFORM_3DS && !PLATFORM_PSP
#include "pc/lwjgl/Keyboard.h"
#endif

namespace
{
bool isSpanishLocale()
{
    StringTranslate *tr = StringTranslate::getInstance();
    if (tr == nullptr)
        return false;
    const std::string &lang = tr->getCurrentLanguage();
    return lang.rfind("es", 0) == 0;
}

bool equalsIgnoreCaseAscii(const std::string &a, const std::string &b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        unsigned char ca = static_cast<unsigned char>(a[i]);
        unsigned char cb = static_cast<unsigned char>(b[i]);
        if (ca >= 'A' && ca <= 'Z')
            ca = static_cast<unsigned char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z')
            cb = static_cast<unsigned char>(cb - 'A' + 'a');
        if (ca != cb)
            return false;
    }
    return true;
}

std::string sanitizeHost(const std::string &host)
{
    std::string out;
    out.reserve(host.size());
    for (unsigned char c : host)
    {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_')
            out += static_cast<char>(c);
        else
            out += '_';
    }
    if (out.empty())
        out = "server";
    if (out.size() > 48)
        out.resize(48);
    return out;
}

int currentDimension(Minecraft *mc, EntityPlayerSP *player)
{
    if (player != nullptr)
        return player->dimension;
    if (mc != nullptr && mc->theWorld != nullptr && mc->theWorld->worldProvider != nullptr)
        return mc->theWorld->worldProvider->worldType;
    return 0;
}
}

namespace TourmalineSmpMode
{
namespace
{
bool s_chordEnabled = false;
}

void setChordEnabled(bool enabled)
{
    s_chordEnabled = enabled;
}

bool chordEnabled()
{
    return s_chordEnabled;
}
}

TourmalineSmpMod::TourmalineSmpMod()
{
}

TourmalineSmpMod::~TourmalineSmpMod()
{
    SkinRestorer::instance().shutdown();
    TourmalineSmpMode::setChordEnabled(false);
}

void TourmalineSmpMod::setEnabled(bool state)
{
    if (m_enabled == state)
        return;
    m_enabled = state;
    if (!m_enabled)
    {
        m_comboWasPressed[0] = false;
        m_comboWasPressed[1] = false;
        m_sessionHandler = nullptr;
        m_alertsPrimed = false;
        m_alertKnown.clear();
        m_deadLatch = false;
        TourmalineSmpMode::setChordEnabled(false);
        SkinRestorer::instance().tick(m_mc, false, false, m_preferPremiumSkin);
    }
}

void TourmalineSmpMod::onInit(Minecraft *mc)
{
    m_mc = mc;
    m_configLoaded = false;
    loadConfig();
    TourmalineSmpMode::setChordEnabled(false);
}

void TourmalineSmpMod::openSettings(Minecraft *mc)
{
    if (mc == nullptr)
        return;
    if (!isMultiplayerSession(mc))
    {
        mc->displayGuiScreen(createTourmalineSmpUnavailableScreen(mc->currentScreen));
        return;
    }
    if (m_mc != mc)
        onInit(mc);
    syncSession();
    mc->displayGuiScreen(new GuiTourmalineSmp(this, mc->currentScreen, 0));
}

bool TourmalineSmpMod::isMultiplayerSession(Minecraft *mc)
{
    if (mc == nullptr || mc->theWorld == nullptr || mc->thePlayer == nullptr)
        return false;
    if (!mc->theWorld->multiplayerWorld || !mc->isMultiplayerWorld())
        return false;
    return getHandler(mc) != nullptr;
}

NetClientHandler *TourmalineSmpMod::getHandler(Minecraft *mc)
{
    if (mc == nullptr)
        return nullptr;
    EntityPlayerSP *candidates[3] = {mc->thePlayer, mc->thePlayerOne, mc->thePlayer2};
    for (EntityPlayerSP *candidate : candidates)
    {
        if (candidate == nullptr || candidate->getEntityClassID() != EntityClientPlayerMP::CLASS_ID)
            continue;
        EntityClientPlayerMP *mp = static_cast<EntityClientPlayerMP *>(candidate);
        if (mp->sendQueue != nullptr && !mp->sendQueue->isDisconnected())
            return mp->sendQueue;
    }
    return nullptr;
}

std::string TourmalineSmpMod::baseDir() const
{
    return PlatformStorage::join(ModManager::getInstance().getGameModsDir(), "tourmalinesmp");
}

std::string TourmalineSmpMod::configPath() const
{
    return PlatformStorage::join(baseDir(), "config.txt");
}

std::string TourmalineSmpMod::deathPath(const std::string &host) const
{
    std::string dir = PlatformStorage::join(baseDir(), "deaths");
    return PlatformStorage::join(dir, sanitizeHost(host) + ".txt");
}

void TourmalineSmpMod::loadConfig()
{
    if (m_configLoaded)
        return;
    m_configLoaded = true;
    m_alertsEnabled = true;
    m_skinRestorerEnabled = false;
    m_preferPremiumSkin = true;

    std::vector<unsigned char> bytes;
    if (!PlatformStorage::readFile(configPath(), bytes) || bytes.empty())
        return;
    std::string content(bytes.begin(), bytes.end());
    std::size_t start = 0;
    while (start < content.size())
    {
        std::size_t end = content.find('\n', start);
        std::string line;
        if (end == std::string::npos)
        {
            line = content.substr(start);
            start = content.size();
        }
        else
        {
            line = content.substr(start, end - start);
            start = end + 1;
        }
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            line.pop_back();
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        if (key == "joinLeaveAlerts")
            m_alertsEnabled = (value == "1" || value == "true" || value == "ON" || value == "on");
        else if (key == "skinRestorer")
            m_skinRestorerEnabled = (value == "1" || value == "true" || value == "ON" || value == "on");
        else if (key == "preferPremiumSkin")
            m_preferPremiumSkin = (value == "1" || value == "true" || value == "ON" || value == "on");
    }
}

void TourmalineSmpMod::saveConfig()
{
    PlatformStorage::mkdirs(baseDir());
    std::string content = "# Tourmaline SMP Utils settings\n";
    content += "joinLeaveAlerts=";
    content += m_alertsEnabled ? "1" : "0";
    content += "\n";
    content += "skinRestorer=";
    content += m_skinRestorerEnabled ? "1" : "0";
    content += "\n";
    content += "preferPremiumSkin=";
    content += m_preferPremiumSkin ? "1" : "0";
    content += "\n";
    PlatformStorage::writeFile(configPath(), content.data(), content.size());
}

void TourmalineSmpMod::setSkinRestorerEnabled(bool enabled)
{
    if (m_skinRestorerEnabled == enabled)
        return;
    m_skinRestorerEnabled = enabled;
    saveConfig();
    SkinRestorer::instance().requestImmediate();
    if (!enabled && m_mc != nullptr)
        SkinRestorer::instance().tick(m_mc, false, false, m_preferPremiumSkin);
}

void TourmalineSmpMod::setPreferPremiumSkin(bool prefer)
{
    if (m_preferPremiumSkin == prefer)
        return;
    m_preferPremiumSkin = prefer;
    saveConfig();
    SkinRestorer::instance().requestImmediate();
}

void TourmalineSmpMod::setAlertsEnabled(bool enabled)
{
    if (m_alertsEnabled == enabled)
        return;
    m_alertsEnabled = enabled;
    saveConfig();
    m_alertsPrimed = false;
    m_alertKnown.clear();
    // Re-baseline before announcing anything; avoid replaying old changes as
    // a burst of join/leave messages when the toggle is flipped on.
    m_alertTicks = 30;
}

void TourmalineSmpMod::loadDeath(const std::string &host)
{
    m_lastDeath = DeathRecord{};
    m_deathHost = host;
    std::vector<unsigned char> bytes;
    if (!PlatformStorage::readFile(deathPath(host), bytes) || bytes.empty())
        return;
    DeathRecord rec;
    rec.valid = true;
    std::string content(bytes.begin(), bytes.end());
    std::size_t start = 0;
    while (start < content.size())
    {
        std::size_t end = content.find('\n', start);
        std::string line;
        if (end == std::string::npos)
        {
            line = content.substr(start);
            start = content.size();
        }
        else
        {
            line = content.substr(start, end - start);
            start = end + 1;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string key = line.substr(0, eq);
        const int value = std::atoi(line.substr(eq + 1).c_str());
        if (key == "x") rec.x = value;
        else if (key == "y") rec.y = value;
        else if (key == "z") rec.z = value;
        else if (key == "dim") rec.dim = value;
    }
    m_lastDeath = rec;
}

void TourmalineSmpMod::saveDeath(const std::string &host)
{
    PlatformStorage::mkdirs(PlatformStorage::join(baseDir(), "deaths"));
    char buf[192];
    std::snprintf(buf, sizeof(buf), "x=%d\ny=%d\nz=%d\ndim=%d\n",
        m_lastDeath.x, m_lastDeath.y, m_lastDeath.z, m_lastDeath.dim);
    PlatformStorage::writeFile(deathPath(host), buf, std::strlen(buf));
}

void TourmalineSmpMod::syncSession()
{
    if (m_mc == nullptr)
        return;
    NetClientHandler *handler = getHandler(m_mc);
    if (handler == m_sessionHandler)
        return;

    m_sessionHandler = handler;
    m_sessionStartMs = System::currentTimeMillis();
    m_alertTicks = 0;
    m_alertsPrimed = false;
    m_alertKnown.clear();
    m_lastDeath = DeathRecord{};
    m_deathHost.clear();

    EntityPlayerSP *player = m_mc->thePlayer;
    m_deadLatch = (player != nullptr && player->health <= 0);

    if (handler != nullptr)
    {
        std::string host = handler->getServerHostname();
        loadDeath(host);
    }
}

void TourmalineSmpMod::updateAlerts()
{
    if (m_sessionHandler == nullptr || !m_alertsEnabled)
    {
        m_alertsPrimed = false;
        m_alertKnown.clear();
        return;
    }

    ++m_alertTicks;
    std::vector<std::string> current;
    const std::vector<GuiPlayerInfo *> &players = m_sessionHandler->getPlayerNames();
    current.reserve(players.size());
    for (GuiPlayerInfo *info : players)
    {
        if (info == nullptr || info->name.empty())
            continue;
        current.emplace_back(info->name);
    }
    std::sort(current.begin(), current.end());

    if (!m_alertsPrimed)
    {
        // Give the initial Player Info burst time to arrive after login so
        // nobody is announced as joining while the terrain screen is up.
        const bool terrainReady = m_sessionHandler->hasTerrainDownloaded() &&
            m_alertTicks >= 10;
        if (terrainReady || m_alertTicks >= 100)
        {
            m_alertKnown = current;
            m_alertsPrimed = true;
        }
        return;
    }

    if (current == m_alertKnown)
        return;

    auto contains = [](const std::vector<std::string> &list, const std::string &name)
    {
        return std::binary_search(list.begin(), list.end(), name);
    };

    const bool es = isSpanishLocale();
    int announced = 0;
    for (const std::string &name : current)
    {
        if (contains(m_alertKnown, name))
            continue;
        if (announced++ >= 8)
            break;
        const std::string msg = es
            ? ("\xc2\xa7" "b[Tourmaline] \xc2\xa7" "a" + name + " se ha conectado")
            : ("\xc2\xa7" "b[Tourmaline] \xc2\xa7" "a" + name + " joined the server");
        if (m_mc->ingameGUI != nullptr)
            m_mc->ingameGUI->addChatMessage(msg);
    }
    announced = 0;
    for (const std::string &name : m_alertKnown)
    {
        if (contains(current, name))
            continue;
        if (announced++ >= 8)
            break;
        const std::string msg = es
            ? ("\xc2\xa7" "b[Tourmaline] \xc2\xa7" "c" + name + " ha salido del servidor")
            : ("\xc2\xa7" "b[Tourmaline] \xc2\xa7" "c" + name + " left the server");
        if (m_mc->ingameGUI != nullptr)
            m_mc->ingameGUI->addChatMessage(msg);
    }
    m_alertKnown = current;
}

void TourmalineSmpMod::trackDeath()
{
    if (m_mc == nullptr)
        return;
    EntityPlayerSP *player = m_mc->thePlayer;
    if (player == nullptr)
    {
        m_deadLatch = false;
        return;
    }
    if (player->health <= 0)
    {
        if (!m_deadLatch)
        {
            m_deadLatch = true;
            m_lastDeath.valid = true;
            m_lastDeath.x = static_cast<int>(std::floor(player->posX));
            m_lastDeath.y = static_cast<int>(std::floor(player->posY));
            m_lastDeath.z = static_cast<int>(std::floor(player->posZ));
            m_lastDeath.dim = currentDimension(m_mc, player);
            const std::string host = m_sessionHandler != nullptr
                ? m_sessionHandler->getServerHostname() : std::string();
            saveDeath(host);

            if (m_mc->ingameGUI != nullptr)
            {
                const bool es = isSpanishLocale();
                char buf[160];
                if (es)
                    std::snprintf(buf, sizeof(buf),
                        "\xc2\xa7" "b[Tourmaline] \xc2\xa7" "fMuerte registrada en X: %d, Y: %d, Z: %d",
                        m_lastDeath.x, m_lastDeath.y, m_lastDeath.z);
                else
                    std::snprintf(buf, sizeof(buf),
                        "\xc2\xa7" "b[Tourmaline] \xc2\xa7" "fDeath recorded at X: %d, Y: %d, Z: %d",
                        m_lastDeath.x, m_lastDeath.y, m_lastDeath.z);
                m_mc->ingameGUI->addChatMessage(buf);
            }
        }
    }
    else
    {
        m_deadLatch = false;
    }
}

void TourmalineSmpMod::updateHotkey()
{
    bool combo[2] = {false, false};
#if PLATFORM_PS2
    const unsigned short chord = PS2_PAD_L1 | PS2_PAD_R2;
    const Ps2PadSnapshot &pad0 = ps2PadGetSnapshot(0);
    combo[0] = pad0.connected && (pad0.held & chord) == chord;
    if (m_mc->isSplitScreenActive() && m_mc->thePlayer2 != nullptr)
    {
        const Ps2PadSnapshot &pad1 = ps2PadGetSnapshot(1);
        combo[1] = pad1.connected && (pad1.held & chord) == chord;
    }
#elif !PLATFORM_WII && !PLATFORM_3DS && !PLATFORM_PSP
    combo[0] = lwjgl::Keyboard::isKeyDown(lwjgl::Keyboard::KEY_F10);
#endif

    const bool noScreen = m_mc->currentScreen == nullptr;
    for (int p = 0; p < 2; ++p)
    {
        if (!combo[p] || m_comboWasPressed[p])
            continue;
        if (!noScreen || m_mc->isPlayerScreenActive(p))
            continue;
        if (p == 1 && !m_mc->isSplitScreenActive())
            continue;
#if PLATFORM_PS2
        if (p == 1)
        {
            ps2SetMenuPad(1);
            ps2SetMenuOwnerPad(1);
            m_mc->displayPlayerScreen(1, new GuiTourmalineSmp(this, nullptr, 1));
        }
        else
        {
            ps2SetMenuPad(0);
            ps2SetMenuOwnerPad(0);
            if (m_mc->isSplitScreenActive())
                m_mc->displayPlayerScreen(0, new GuiTourmalineSmp(this, nullptr, 0));
            else
                m_mc->displayGuiScreen(new GuiTourmalineSmp(this, nullptr, 0));
        }
#else
        m_mc->displayGuiScreen(new GuiTourmalineSmp(this, nullptr, 0));
#endif
        break;
    }
    m_comboWasPressed[0] = combo[0];
    m_comboWasPressed[1] = combo[1];
}

void TourmalineSmpMod::onTick()
{
    if (!m_enabled || m_mc == nullptr)
    {
        TourmalineSmpMode::setChordEnabled(false);
        m_comboWasPressed[0] = false;
        m_comboWasPressed[1] = false;
        return;
    }

    const bool session = isMultiplayerSession(m_mc);
    TourmalineSmpMode::setChordEnabled(session);
    if (!session)
    {
        m_sessionHandler = nullptr;
        m_alertsPrimed = false;
        m_alertKnown.clear();
        m_deadLatch = false;
        m_comboWasPressed[0] = false;
        m_comboWasPressed[1] = false;
        return;
    }

    syncSession();
    updateAlerts();
    trackDeath();
    SkinRestorer::instance().tick(m_mc, true, m_skinRestorerEnabled, m_preferPremiumSkin);
    updateHotkey();
}
