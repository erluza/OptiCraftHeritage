#pragma once

#include "LegacyOptionSlider.h"

class Minecraft;

// Discrete left-to-right video output slider for LegacyVideoOptions
// (Worst -> Default -> Best -> 1080i on PS2).
class LegacyVideoOutputSlider : public LegacyOptionSlider
{
public:
    LegacyVideoOutputSlider(int_t id, int_t x, int_t y, int_t width, int_t height,
        GameSettings *settings);
    ~LegacyVideoOutputSlider() override;

    bool mousePressed(Minecraft *mc, int_t mouseX, int_t mouseY) override;
    void mouseReleased(int_t mouseX, int_t mouseY) override;

protected:
    float_t readValue() const override;
    void writeValue(float_t value) override;
    std::string buildLabel() const override;
    float_t keyboardStep() const override;

private:
    Minecraft *dragMinecraft;
    bool dragLocked;
};
