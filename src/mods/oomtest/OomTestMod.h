#pragma once

#ifdef PS2_PLATFORM

#include "mods/IMod.h"

// PS2-only debug mod: deliberately drives the game into its OutOfMemory
// handler so the dedicated GuiErrorScreen can be inspected on real hardware.
// It does not exhaust the heap; it asks operator new for a request far larger
// than the 32 MB EE heap, which fails immediately through the same path as a
// real allocation failure.
class OomTestMod : public IMod
{
public:
    OomTestMod();
    ~OomTestMod() override = default;

    std::string getId() const override { return "oomtest"; }
    std::string getName() const override { return "OOM Test (PS2)"; }
    std::string getVersion() const override { return "v1.0"; }
    std::string getDescription() const override
    {
        return "Fuerza la pantalla de OOM con L1+R1+SELECT durante 0.75 s (solo prueba).";
    }
    std::string getAuthor() const override { return "OptiCraft"; }

    bool isEnabled() const override { return m_enabled; }
    void setEnabled(bool state) override { m_enabled = state; }

    void onInit(Minecraft *mc) override;
    void onTick() override;

private:
    void triggerOom();

    Minecraft *m_mc;
    bool m_enabled;
    bool m_comboWasHeld;
    long_t m_comboStartMs;
};

#endif // PS2_PLATFORM
