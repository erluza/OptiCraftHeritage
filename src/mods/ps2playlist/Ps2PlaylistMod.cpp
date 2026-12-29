#ifdef PS2_PLATFORM

#include "mods/ps2playlist/Ps2PlaylistMod.h"

#include "client/Minecraft.h"
#include "mods/ps2playlist/GuiPs2Playlist.h"
#include "mods/ps2playlist/MusicPlayer.h"
#include "ps2/input/Ps2PadState.h"

Ps2PlaylistMod::Ps2PlaylistMod()
    : m_mc(nullptr)
    , m_enabled(true)
    , m_comboWasPressed(false)
{
}

Ps2PlaylistMod::~Ps2PlaylistMod()
{
    MusicPlayer::onModDisabled();
}

void Ps2PlaylistMod::setEnabled(bool state)
{
    if (m_enabled && !state)
    {
        m_comboWasPressed = false;
        MusicPlayer::onModDisabled();
    }
    m_enabled = state;
}

void Ps2PlaylistMod::openSettings(Minecraft *mc)
{
    if (mc == nullptr)
        return;
    MusicPlayer::setOpenedDirect(false);
    MusicPlayer::refreshLibrary();
    mc->displayGuiScreen(new GuiPs2Playlist(mc->currentScreen));
}

void Ps2PlaylistMod::onInit(Minecraft *mc)
{
    m_mc = mc;
    MusicPlayer::init(mc);
}

void Ps2PlaylistMod::onTick()
{
    if (!m_enabled)
    {
        m_comboWasPressed = false;
        return;
    }

    MusicPlayer::tick();

    if (m_mc == nullptr)
    {
        m_comboWasPressed = false;
        return;
    }

    const Ps2PadSnapshot &pad = ps2PadGetSnapshot(0);
    const unsigned short chord = PS2_PAD_SELECT | PS2_PAD_L2 | PS2_PAD_R2;
    const bool combo = pad.connected && (pad.held & chord) == chord;

    if (combo && !m_comboWasPressed &&
        m_mc->theWorld != nullptr && m_mc->thePlayer != nullptr &&
        m_mc->currentScreen == nullptr && !m_mc->isPlayerScreenActive(0))
    {
        ps2SetMenuPad(0);
        ps2SetMenuOwnerPad(0);
        MusicPlayer::refreshLibrary();
        MusicPlayer::setOpenedDirect(true);
        if (m_mc->isSplitScreenActive())
            m_mc->displayPlayerScreen(0, new GuiPs2Playlist(nullptr));
        else
            m_mc->displayGuiScreen(new GuiPs2Playlist(nullptr));
    }

    m_comboWasPressed = combo;
}

#endif // PS2_PLATFORM
