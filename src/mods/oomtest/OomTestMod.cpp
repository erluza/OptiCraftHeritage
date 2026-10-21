#ifdef PS2_PLATFORM

#include "mods/oomtest/OomTestMod.h"

#include "Minecraft.h"
#include "java/System.h"
#include "ps2/input/Ps2PadState.h"
#include "ps2/system/Ps2Heap.h"

#include <cstddef>
#include <new>

namespace
{
constexpr unsigned short kCombo =
    static_cast<unsigned short>(PS2_PAD_L1 | PS2_PAD_R1 | PS2_PAD_L2 | PS2_PAD_R2);
constexpr long_t kHoldMs = 1500;
// Larger than the EE's entire 32 MB heap, so malloc refuses it immediately.
constexpr std::size_t kImpossibleRequest = 256u * 1024u * 1024u;
} // namespace

OomTestMod::OomTestMod()
    : m_mc(nullptr)
    , m_enabled(true)
    , m_comboWasHeld(false)
    , m_comboStartMs(0)
{
}

void OomTestMod::onInit(Minecraft *mc)
{
    m_mc = mc;
}

void OomTestMod::onTick()
{
    if (!m_enabled || m_mc == nullptr || m_mc->theWorld == nullptr ||
        m_mc->thePlayer == nullptr || m_mc->currentScreen != nullptr)
    {
        m_comboWasHeld = false;
        m_comboStartMs = 0;
        return;
    }

    const Ps2PadSnapshot &pad = ps2PadGetSnapshot(0);
    const bool comboHeld = pad.connected && (pad.held & kCombo) == kCombo;
    if (!comboHeld)
    {
        m_comboWasHeld = false;
        m_comboStartMs = 0;
        return;
    }

    const long_t now = System::currentTimeMillis();
    if (!m_comboWasHeld)
    {
        m_comboWasHeld = true;
        m_comboStartMs = now;
        return;
    }
    if (now - m_comboStartMs < kHoldMs)
        return;

    triggerOom();
}

void OomTestMod::triggerOom()
{
    // Name the deliberate trigger in the first diagnostic line on
    // GuiErrorScreen. The request cannot fit in the 32 MB EE heap, so it
    // fails without consuming memory and follows the exact bad_alloc path a
    // real OOM uses.
    Ps2AllocSiteScope site("OOM test combo");
    void *impossible = ::operator new(kImpossibleRequest);
    ::operator delete(impossible);

    // The allocator should always throw for this request. Keep the handler
    // deterministic if a future heap implementation returns instead.
    throw std::bad_alloc();
}

#endif // PS2_PLATFORM
