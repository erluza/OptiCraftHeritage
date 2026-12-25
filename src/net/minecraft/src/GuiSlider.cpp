#include "GuiSlider.h"

#include <algorithm>
#include "EnumOptions.h"
#include "GameSettings.h"
#include "Minecraft.h"
#include "platform/RenderAPI.h"
#include "platform/VideoOutputModePolicy.h"

GuiSlider::GuiSlider(int_t id_, int_t x, int_t y, EnumOptions *option, const std::string &text, float_t value)
	: GuiButton(id_, x, y, 150, 20, text)
	, sliderValue(value)
	, dragging(false)
	, idFloat(option)
	, dragMinecraft(nullptr)
	, videoOutputDragLocked(false)
{
}

GuiSlider::~GuiSlider()
{
	if (videoOutputDragLocked && dragMinecraft != nullptr)
	{
		dragMinecraft->setVideoOutputSliderDragging(false);
		videoOutputDragLocked = false;
		dragMinecraft = nullptr;
	}
}

int_t GuiSlider::getHoverState(bool hovered)
{
	return 0;
}

void GuiSlider::mouseDragged(Minecraft *mc, int_t mouseX, int_t mouseY)
{
	if (!enabled2) return;

	if (dragging && mouseX > -1000)
	{
		// The -1000 test rejects GuiScreen::drawScreen's suppressed-pointer
		// sentinel (-10000): this drag is driven from drawButton every frame,
		// and on the 3DS the touch-release event can still be queued when a
		// render runs with the finger already up (runTick skips frames at
		// 60 fps) -- the sentinel would slam the slider to 0 on the very
		// frame the touch ends. Only a real on-screen position may move it.
		sliderValue = (float_t)(mouseX - (xPosition + 4)) / (float_t)(width - 8);
		if (sliderValue < 0.0f) sliderValue = 0.0f;
		if (sliderValue > 1.0f) sliderValue = 1.0f;
		if (idFloat == EnumOptions::VIDEO_OUTPUT && mc != nullptr)
		{
			dragMinecraft = mc;
			if (!videoOutputDragLocked)
			{
				videoOutputDragLocked = true;
				mc->setVideoOutputSliderDragging(true);
			}
		}
		mc->gameSettings->setOptionFloatValue(idFloat, sliderValue);
		displayString = mc->gameSettings->getKeyBinding(idFloat);
	}
	renderColor4f(1.0f, 1.0f, 1.0f, 1.0f);
	drawTexturedModalRect(xPosition + (int_t)(sliderValue * (float_t)(width - 8)),     yPosition, 0,   66, 4, 20);
	drawTexturedModalRect(xPosition + (int_t)(sliderValue * (float_t)(width - 8)) + 4, yPosition, 196, 66, 4, 20);
}

bool GuiSlider::mousePressed(Minecraft *mc, int_t mouseX, int_t mouseY)
{
	if (GuiButton::mousePressed(mc, mouseX, mouseY))
	{
		sliderValue = (float_t)(mouseX - (xPosition + 4)) / (float_t)(width - 8);
		if (sliderValue < 0.0f) sliderValue = 0.0f;
		if (sliderValue > 1.0f) sliderValue = 1.0f;
		if (idFloat == EnumOptions::VIDEO_OUTPUT && mc != nullptr)
		{
			dragMinecraft = mc;
			videoOutputDragLocked = true;
			mc->setVideoOutputSliderDragging(true);
		}
		mc->gameSettings->setOptionFloatValue(idFloat, sliderValue);
		displayString = mc->gameSettings->getKeyBinding(idFloat);
		dragging = true;
		return true;
	}
	return false;
}

void GuiSlider::mouseReleased(int_t mouseX, int_t mouseY)
{
	dragging = false;
	if (idFloat == EnumOptions::VIDEO_OUTPUT && dragMinecraft != nullptr)
	{
		if (dragMinecraft->gameSettings != nullptr)
		{
			sliderValue = dragMinecraft->gameSettings->getOptionFloatValue(idFloat);
			displayString = dragMinecraft->gameSettings->getKeyBinding(idFloat);
		}
		if (videoOutputDragLocked)
		{
			dragMinecraft->setVideoOutputSliderDragging(false);
			videoOutputDragLocked = false;
		}
		dragMinecraft = nullptr;
	}
}


bool GuiSlider::adjustKeyboard(Minecraft *mc, int_t direction)
{
	if (direction == 0 || idFloat == nullptr || mc == nullptr)
		return false;

	const float_t previous = sliderValue;
	const float_t stepAmount = (idFloat == EnumOptions::VIDEO_OUTPUT)
		? VideoOutputMode::sliderStep()
		: 0.05f;
	const float_t step = direction < 0 ? -stepAmount : stepAmount;
	sliderValue = std::max<float_t>(0.0f, std::min<float_t>(1.0f, sliderValue + step));
	if (sliderValue == previous)
		return false;

	mc->gameSettings->setOptionFloatValue(idFloat, sliderValue);
	if (idFloat == EnumOptions::VIDEO_OUTPUT && mc->gameSettings != nullptr)
		sliderValue = mc->gameSettings->getOptionFloatValue(idFloat);
	displayString = mc->gameSettings->getKeyBinding(idFloat);
	return true;
}
