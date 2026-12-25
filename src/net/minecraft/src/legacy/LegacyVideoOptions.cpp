#include "net/minecraft/src/UiStrings.h"
#include "LegacyVideoOptions.h"

#include "LegacyGuiButton.h"
#include "LegacyOptionCheckbox.h"
#include "LegacyOptionSlider.h"
#include "LegacyVideoOutputSlider.h"
#include "LegacyOptionState.h"
#include "LegacyOptionMetrics.h"
#include "net/minecraft/src/EnumOptions.h"
#include "net/minecraft/src/GameSettings.h"
#include "net/minecraft/src/GuiButton.h"
#include "net/minecraft/src/Minecraft.h"
#include "net/minecraft/src/VideoResetUi.h"
#include "platform/PlatformConfig.h"
#include "platform/PlatformUserSettings.h"
#if PLATFORM_PS2
#include "GuiPs2TuningSettings.h"
#include "ps2/tuning/Ps2CoreTuning.h"
#endif

namespace
{
enum LegacyVideoButtonId
{
    BUTTON_RENDER_DISTANCE = 300,
    BUTTON_GRAPHICS = 301,
    BUTTON_SMOOTH_LIGHTING = 302,
    BUTTON_DYNAMIC_LIGHTS = 309,
    BUTTON_VIEW_BOBBING = 303,
    BUTTON_CLOUDS = 304,
    BUTTON_FOG = 305,
    BUTTON_BRIGHTNESS = 306,
    BUTTON_DEFLICKER = 307,
    BUTTON_POCKET_OPTIMIZATIONS = 308,
    // Performance Mode / Unlock FPS moved to the PS2 Tuning screen (their
    // only home now); ids 310/311 retired with them.
    BUTTON_PS2_TUNING = 312,
    BUTTON_VIDEO_OUTPUT = 313,
    BUTTON_DONE = 399
};

}

LegacyVideoOptions::LegacyVideoOptions(GuiScreen *parent, GameSettings *settingsValue,
    LegacyOptionsBackgroundMode backgroundModeValue)
    : LegacyOptionsScreen(parent, settingsValue, backgroundModeValue), pocketOptimizationsCheckbox(nullptr),
      graphicsCheckbox(nullptr), smoothLightingCheckbox(nullptr), dynamicLightsCheckbox(nullptr),
      viewBobbingCheckbox(nullptr), cloudsCheckbox(nullptr), fogCheckbox(nullptr),
      deflickerCheckbox(nullptr), videoResetFeedbackTicks(0)
{
}

void LegacyVideoOptions::updateScreen()
{
    LegacyOptionsScreen::updateScreen();
    if (mc == nullptr || mc->currentScreen != this)
        return;
    tickVideoResetShortcut(mc, settings, videoResetTracker, videoResetFeedbackTicks);
}

void LegacyVideoOptions::initGui()
{
#if PLATFORM_WII
    const int_t rowCount = 9;
#elif PLATFORM_PS2
    // Base rows + Video Output + shared bottom row (PS2 Tuning / Done).
    const int_t rowCount = 9;
#elif defined(CTR_PLATFORM)
    // Fancy Graphics is hidden on 3DS (it blacks the screen out), matching
    // the common GuiVideoSettings menu, and the Brightness slider with it:
    // the brightness table the slider writes never re-enters the mesh-baked
    // lighting. The Fog checkbox is back -- the PICA fog unit is wired now
    // -- so two rows fewer than the desktop layout.
    const int_t rowCount = 8;
#else
    const int_t rowCount = 10;
#endif
    configureLegacyLayout(rowCount, true, LegacyOptionsLayoutPreset::Wide);
    const int_t x = legacyLayout.contentX;
    const int_t w = legacyLayout.contentWidth;
    const int_t h = legacyLayout.rowHeight;
    int_t row = 0;

    pocketOptimizationsCheckbox = new LegacyOptionCheckbox(BUTTON_POCKET_OPTIMIZATIONS, x, legacyLayout.rowY(row++), w, h,
        "Pocket Optimizations", settings->pocketOptimizations);
    controlList.push_back(pocketOptimizationsCheckbox);

#if defined(CTR_PLATFORM)
    // Fancy Graphics is hidden on 3DS (it blacks the screen out).
    graphicsCheckbox = nullptr;
#else
    graphicsCheckbox = new LegacyOptionCheckbox(BUTTON_GRAPHICS, x, legacyLayout.rowY(row++), w, h,
        uiText("Fancy Graphics"), settings->fancyGraphics);
    controlList.push_back(graphicsCheckbox);
#endif
    smoothLightingCheckbox = new LegacyOptionCheckbox(BUTTON_SMOOTH_LIGHTING, x, legacyLayout.rowY(row++), w, h,
        uiText("Smooth Lighting"), legacySmoothLightingChecked(settings->ofAoLevel));
    dynamicLightsCheckbox = new LegacyOptionCheckbox(BUTTON_DYNAMIC_LIGHTS, x, legacyLayout.rowY(row++), w, h,
        uiText("Dynamic Lights"), settings->dynamicLights);
    viewBobbingCheckbox = new LegacyOptionCheckbox(BUTTON_VIEW_BOBBING, x, legacyLayout.rowY(row++), w, h,
        uiText("View Bobbing"), settings->viewBobbing);

    controlList.push_back(smoothLightingCheckbox);
    controlList.push_back(dynamicLightsCheckbox);
    controlList.push_back(viewBobbingCheckbox);

#if !(PLATFORM_PS2 || PLATFORM_WII)
#if defined(CTR_PLATFORM)
    cloudsCheckbox = new LegacyOptionCheckbox(BUTTON_CLOUDS, x, legacyLayout.rowY(row++), w, h,
        uiText("Render Clouds"), legacyCloudsChecked(settings->ofClouds));
    controlList.push_back(cloudsCheckbox);
    fogCheckbox = new LegacyOptionCheckbox(BUTTON_FOG, x, legacyLayout.rowY(row++), w, h,
        uiText("Fog"), legacyFogChecked(settings->ofFogOff));
    controlList.push_back(fogCheckbox);
#else
    // Pair Render Clouds and Fog on one row so the Video Output button below
    // keeps plenty of room even on low-resolution (e.g. 320x240) canvases.
    const int_t splitGap = 6;
    const int_t cloudsW = std::min<int_t>(124, (w - splitGap) * 60 / 100);
    const int_t fogW = w - cloudsW - splitGap;
    const int_t toggleRowY = legacyLayout.rowY(row++);
    cloudsCheckbox = new LegacyOptionCheckbox(BUTTON_CLOUDS, x, toggleRowY, cloudsW, h,
        uiText("Render Clouds"), legacyCloudsChecked(settings->ofClouds));
    fogCheckbox = new LegacyOptionCheckbox(BUTTON_FOG, x + cloudsW + splitGap, toggleRowY, fogW, h,
        uiText("Fog"), legacyFogChecked(settings->ofFogOff));
    controlList.push_back(cloudsCheckbox);
    controlList.push_back(fogCheckbox);
#endif
#else
    cloudsCheckbox = nullptr;
    fogCheckbox = nullptr;
#endif

#if PLATFORM_WII
    // The vertical copy filter is what reads as "anti-aliasing" on the Wii:
    // it steadies a 480i picture at the cost of a vertical blur.
    deflickerCheckbox = new LegacyOptionCheckbox(BUTTON_DEFLICKER, x, legacyLayout.rowY(row++), w, h,
        uiText("Deflicker Filter"), settings->wiiDeflicker);
    controlList.push_back(deflickerCheckbox);
#else
    deflickerCheckbox = nullptr;
#endif

    controlList.push_back(new LegacyOptionSlider(BUTTON_RENDER_DISTANCE, x, legacyLayout.rowY(row++), w, h,
        settings, EnumOptions::RENDER_DISTANCE_FINE));
#if !defined(CTR_PLATFORM)
    controlList.push_back(new LegacyOptionSlider(BUTTON_BRIGHTNESS, x, legacyLayout.rowY(row++), w, h,
        settings, EnumOptions::BRIGHTNESS));
#endif
#if PLATFORM_PS2 || PLATFORM_PC
    controlList.push_back(new LegacyVideoOutputSlider(BUTTON_VIDEO_OUTPUT, x, legacyLayout.rowY(row++), w, h,
        settings));
#endif
#if PLATFORM_PS2
    const int_t footerGap = 6;
    const int_t tuningW = (w - footerGap) / 2;
    const int_t doneW = w - tuningW - footerGap;
    const int_t footerY = legacyLayout.rowY(row);
    controlList.push_back(new LegacyGuiButton(BUTTON_PS2_TUNING, x, footerY, tuningW, h,
        uiText("PS2 Tuning...")));
    controlList.push_back(new LegacyGuiButton(BUTTON_DONE, x + tuningW + footerGap, footerY, doneW, h,
        uiText("Done")));
#else
    controlList.push_back(new LegacyGuiButton(BUTTON_DONE, x, legacyLayout.rowY(row), w, h, uiText("Done")));
#endif
}

void LegacyVideoOptions::syncCheckboxes()
{
    if (pocketOptimizationsCheckbox != nullptr)
        pocketOptimizationsCheckbox->setChecked(settings->pocketOptimizations);
    if (graphicsCheckbox != nullptr)
        graphicsCheckbox->setChecked(settings->fancyGraphics);
    smoothLightingCheckbox->setChecked(legacySmoothLightingChecked(settings->ofAoLevel));
    dynamicLightsCheckbox->setChecked(settings->dynamicLights);
    viewBobbingCheckbox->setChecked(settings->viewBobbing);
    if (cloudsCheckbox != nullptr)
        cloudsCheckbox->setChecked(legacyCloudsChecked(settings->ofClouds));
    if (fogCheckbox != nullptr)
        fogCheckbox->setChecked(legacyFogChecked(settings->ofFogOff));
    if (deflickerCheckbox != nullptr)
        deflickerCheckbox->setChecked(settings->wiiDeflicker);
}

void LegacyVideoOptions::actionPerformed(GuiButton *button)
{
    if (button == nullptr || !button->enabled)
        return;

    switch (button->id)
    {
    case BUTTON_POCKET_OPTIMIZATIONS:
        settings->setOptionValue(EnumOptions::POCKET_OPTIMIZATIONS, 1);
        syncCheckboxes();
        return;
    case BUTTON_GRAPHICS:
        settings->setOptionValue(EnumOptions::GRAPHICS, 1);
        syncCheckboxes();
        return;
    case BUTTON_SMOOTH_LIGHTING:
        settings->setOptionFloatValue(EnumOptions::AO_LEVEL,
            legacySmoothLightingToggleValue(settings->ofAoLevel));
        syncCheckboxes();
        return;
    case BUTTON_DYNAMIC_LIGHTS:
        settings->setOptionValue(EnumOptions::DYNAMIC_LIGHTS, 1);
        syncCheckboxes();
        return;
    case BUTTON_VIEW_BOBBING:
        settings->setOptionValue(EnumOptions::VIEW_BOBBING, 1);
        syncCheckboxes();
        return;
    case BUTTON_CLOUDS:
        settings->ofClouds = legacyCloudsToggledValue(settings->ofClouds);
        settings->saveOptions();
        syncCheckboxes();
        return;
    case BUTTON_FOG:
        settings->ofFogOff = legacyFogToggledOff(settings->ofFogOff);
        settings->saveOptions();
        syncCheckboxes();
        return;
    case BUTTON_DEFLICKER:
        settings->wiiDeflicker = !settings->wiiDeflicker;
        PlatformUserSettings::setDisplayDeflicker(settings->wiiDeflicker);
        settings->saveOptions();
        syncCheckboxes();
        return;
#if PLATFORM_PS2
    case BUTTON_PS2_TUNING:
        settings->saveOptions();
        mc->displayGuiScreen(new GuiPs2TuningSettings(this, settings, backgroundMode));
        return;
#endif
    case BUTTON_DONE:
        returnToParent();
        return;
    default:
        return;
    }
}

void LegacyVideoOptions::drawScreen(int_t mouseX, int_t mouseY, float_t partialTick)
{
    drawLegacyBackground(partialTick);
    updateLegacyPointerHover(mouseX, mouseY);
    GuiScreen::drawScreen(mouseX, mouseY, partialTick);
    drawVideoResetBanner(this, fontRenderer, width, videoResetFeedbackTicks);
}
