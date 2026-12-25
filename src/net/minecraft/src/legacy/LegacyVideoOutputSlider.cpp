#include "LegacyVideoOutputSlider.h"

#include "net/minecraft/src/EnumOptions.h"
#include "net/minecraft/src/GameSettings.h"
#include "net/minecraft/src/Minecraft.h"
#include "platform/VideoOutputModePolicy.h"

LegacyVideoOutputSlider::LegacyVideoOutputSlider(int_t id, int_t x, int_t y, int_t width, int_t height,
    GameSettings *settingsValue)
    : LegacyOptionSlider(id, x, y, width, height, settingsValue, EnumOptions::VIDEO_OUTPUT),
      dragMinecraft(nullptr),
      dragLocked(false)
{
    refreshFromSettings();
}

LegacyVideoOutputSlider::~LegacyVideoOutputSlider()
{
    if (dragLocked && dragMinecraft != nullptr)
    {
        dragMinecraft->setVideoOutputSliderDragging(false);
        dragLocked = false;
        dragMinecraft = nullptr;
    }
}

bool LegacyVideoOutputSlider::mousePressed(Minecraft *mc, int_t mouseX, int_t mouseY)
{
    if (mc != nullptr)
    {
        dragMinecraft = mc;
        dragLocked = true;
        mc->setVideoOutputSliderDragging(true);
    }

    const bool handled = LegacyOptionSlider::mousePressed(mc, mouseX, mouseY);
    if (!handled && dragLocked)
    {
        if (dragMinecraft != nullptr)
            dragMinecraft->setVideoOutputSliderDragging(false);
        dragLocked = false;
        dragMinecraft = nullptr;
    }
    return handled;
}

void LegacyVideoOutputSlider::mouseReleased(int_t mouseX, int_t mouseY)
{
    LegacyOptionSlider::mouseReleased(mouseX, mouseY);
    refreshFromSettings();
    if (dragLocked && dragMinecraft != nullptr)
    {
        dragMinecraft->setVideoOutputSliderDragging(false);
        dragLocked = false;
        dragMinecraft = nullptr;
    }
}

float_t LegacyVideoOutputSlider::readValue() const
{
    return VideoOutputMode::sliderFractionFromMode(settings->videoOutputMode);
}

void LegacyVideoOutputSlider::writeValue(float_t value)
{
    const int_t newMode = VideoOutputMode::modeFromSliderFraction(value);
    if (newMode != settings->videoOutputMode)
    {
        settings->videoOutputMode = newMode;
        settings->saveOptions();
        if (Minecraft *mc = Minecraft::getMinecraft())
            mc->scheduleVideoOutputMode(newMode);
    }
}

std::string LegacyVideoOutputSlider::buildLabel() const
{
    return settings->getKeyBinding(EnumOptions::VIDEO_OUTPUT);
}

float_t LegacyVideoOutputSlider::keyboardStep() const
{
    return VideoOutputMode::sliderStep();
}
