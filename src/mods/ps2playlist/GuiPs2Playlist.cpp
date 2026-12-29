#ifdef PS2_PLATFORM

#include "mods/ps2playlist/GuiPs2Playlist.h"

#include "net/minecraft/src/ControlIcon.h"
#include "net/minecraft/src/FontRenderer.h"
#include "net/minecraft/src/Gui.h"
#include "net/minecraft/src/Minecraft.h"
#include "net/minecraft/src/SoundManager.h"
#include "mods/ps2playlist/MusicPlayer.h"
#include "platform/RenderAPI.h"
#include "ps2/input/Ps2PadState.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace
{
// OCH-EX renders its screen on a 480x272 canvas; Heritage's PS2 GUI canvas is
// 320x224 (4:3) or ~398x224 (widescreen), so the same two-column layout is
// fitted to the available width and height.
constexpr int_t PANEL_HEIGHT = 164;
constexpr int_t PANEL_PAD = 8;
constexpr int_t RECESS_PAD = 4;
constexpr int_t ROWS = 7;
constexpr int_t ROW_PITCH = 15;
constexpr int_t ROW_HEIGHT = 13;
constexpr int_t ROW_TEXT_OFFSET = 2;

constexpr int_t COL_PANEL_TEXT = 0xff303030;
constexpr int_t COL_PANEL_DIM = 0xff585858;
constexpr int_t COL_RECESS_EDGE = 0xff0e1014;
constexpr int_t COL_RECESS_FILL = 0xff202329;
constexpr int_t COL_ROW_SELECTED = 0xff727a96;
constexpr int_t COL_ROW_PLAYING = 0xff4c6a58;
constexpr int_t COL_ROW_NORMAL = 0xff4a4e58;
constexpr int_t COL_ROW_TOP = 0xff7a808c;
constexpr int_t COL_ROW_TOP_SELECTED = 0xffb0bad4;
constexpr int_t COL_ROW_BOTTOM = 0xff2a2e36;
constexpr int_t COL_TEXT_SELECTED = 0xff00ffff;
constexpr int_t COL_TEXT_PLAYING = 0xff8cff8c;
constexpr int_t COL_TEXT_NORMAL = 0xfff0f0f0;
constexpr int_t COL_STATUS_ACTIVE = 0xff8cff8c;

int s_scroll = 0;

void formatTime(unsigned int ms, char *out, std::size_t cap)
{
    const unsigned int totalSec = ms / 1000u;
    std::snprintf(out, cap, "%u:%02u", totalSec / 60u, totalSec % 60u);
}

void roundedFill(int_t l, int_t t, int_t r, int_t b, int_t cut, int_t color)
{
    Gui::drawRect(l + cut, t, r - cut, b, color);
    Gui::drawRect(l, t + cut, r, b - cut, color);
    Gui::drawRect(l + 1, t + 1, r - 1, t + cut, color);
    Gui::drawRect(l + 1, b - cut, r - 1, b - 1, color);
}

void drawPanel(int_t left, int_t top, int_t w, int_t h)
{
    const int_t right = left + w;
    const int_t bottom = top + h;
    const int_t cut = 2;
    roundedFill(left + 2, top + 2, right + 2, bottom + 2, cut, 0x68000000);
    roundedFill(left - 1, top - 1, right + 1, bottom + 1, cut, 0xff343434);
    roundedFill(left, top, right, bottom, cut, 0xffc4c4c4);
    Gui::drawRect(left + 2, top + 1, right - 2, top + 2, 0xffededed);
    Gui::drawRect(left + 1, top + 2, left + 2, bottom - 2, 0xffededed);
    Gui::drawRect(left + 2, bottom - 2, right - 2, bottom - 1, 0xff858585);
    Gui::drawRect(right - 2, top + 2, right - 1, bottom - 2, 0xff858585);
}

void drawRecess(int_t x, int_t y, int_t w, int_t h)
{
    Gui::drawRect(x, y, x + w, y + h, COL_RECESS_EDGE);
    Gui::drawRect(x + 1, y + 1, x + w - 1, y + h - 1, COL_RECESS_FILL);
}

void drawSliderBar(int_t x, int_t y, int_t w, float value)
{
    if (value < 0.0f) value = 0.0f;
    if (value > 1.0f) value = 1.0f;
    const int_t h = 5;
    Gui::drawRect(x, y, x + w, y + h, 0xff181818);
    Gui::drawRect(x + 1, y + 1, x + w - 1, y + h - 1, 0xff4c4c4c);
    const int_t knobW = 6;
    const int_t travel = std::max<int_t>(1, w - knobW);
    const int_t knobX = x + static_cast<int_t>(value * static_cast<float>(travel));
    Gui::drawRect(knobX, y - 1, knobX + knobW, y + h + 1, 0xff202020);
    Gui::drawRect(knobX + 1, y, knobX + knobW - 1, y + h, 0xffc8c8c8);
}

void drawHintRow(Minecraft *mc, int_t width, int_t y,
    const char *const *buttons, const char *const *actions, int count)
{
    if (mc == nullptr || mc->fontRenderer == nullptr || count <= 0 || count > 8)
        return;
    FontRenderer *font = mc->fontRenderer;
    ControlIcon icons[8];
    int_t widths[8];
    int_t total = 0;
    const int_t gap = 6;
    for (int i = 0; i < count; ++i)
    {
        icons[i] = controlIconTexture(mc, buttons[i]);
        const int_t iconWidth = icons[i].texture >= 0
            ? CONTROL_ICON_ADVANCE
            : font->getStringWidth(std::string("[") + buttons[i] + "] ");
        widths[i] = iconWidth + font->getStringWidth(actions[i]);
        total += widths[i] + (i + 1 < count ? gap : 0);
    }
    if (total <= 0)
        return;
    float scale = CONTROL_HINT_SCALE;
    const int_t available = std::max<int_t>(1, width - CONTROL_ICON_LEFT_ALIGN - 8);
    if (static_cast<float>(total) * scale > static_cast<float>(available))
        scale = static_cast<float>(available) / static_cast<float>(total);

    const int_t startX = CONTROL_ICON_LEFT_ALIGN >= 0 ? CONTROL_ICON_LEFT_ALIGN : 8;
    renderPushMatrix();
    renderTranslate(static_cast<float>(startX), static_cast<float>(y) + 4.0f, 0.0f);
    renderScale(scale, scale, 1.0f);
    renderTranslate(-static_cast<float>(startX), -(static_cast<float>(y) + 4.0f), 0.0f);

    int_t x = startX;
    for (int i = 0; i < count; ++i)
    {
        int_t textX = x;
        if (icons[i].texture >= 0)
        {
            drawControlIcon(mc, icons[i], x, y - CONTROL_ICON_Y_OFFSET);
            textX = x + CONTROL_ICON_ADVANCE;
        }
        else
        {
            const std::string label = std::string("[") + buttons[i] + "] ";
            font->drawStringWithShadow(label, x, y, 0xfff0f0f0);
            textX = x + font->getStringWidth(label);
        }
        font->drawStringWithShadow(actions[i], textX, y, 0xfff0f0f0);
        x += widths[i] + gap;
    }
    renderPopMatrix();
}

void drawStatusLine(FontRenderer *font, int_t x, int_t y, const std::string &line,
    int_t color, int_t maxWidth)
{
    std::string shown = font->trimStringToWidth(line, maxWidth);
    font->drawStringWithShadow(shown, x, y, color);
}

void drawFlatLine(FontRenderer *font, int_t x, int_t y, const std::string &line,
    int_t color, int_t maxWidth)
{
    std::string shown = font->trimStringToWidth(line, maxWidth);
    font->drawString(shown, x, y, color);
}
} // namespace

GuiPs2Playlist::GuiPs2Playlist(GuiScreen *parentScreenArg)
    : parentScreen(parentScreenArg)
    , m_prevHeld(0)
{
}

void GuiPs2Playlist::initGui()
{
    const Ps2PadSnapshot &pad = ps2PadGetSnapshot(0);
    m_prevHeld = pad.connected ? pad.held : 0;
    // This screen reads raw held edges; discard any pad press latched by the
    // hotkey/parent menu so it cannot leak into the screen we return to.
    ps2PadClearLatchedPressed(0);
}

void GuiPs2Playlist::updateScreen()
{
    GuiScreen::updateScreen();
}

void GuiPs2Playlist::onGuiClosed()
{
    // Playback keeps running in the background after closing, like OCH-EX.
    GuiScreen::onGuiClosed();
}

void GuiPs2Playlist::handleSpecializedMenuInput()
{
    // Keep the shared pressed-edge latch clean: the parent Mods screen consumes
    // it via platformTextInputSnapshot(), and this screen must not leave its
    // own button presses queued for that screen after Circle closes it.
    ps2PadClearLatchedPressed(0);
    const Ps2PadSnapshot &pad = ps2PadGetSnapshot(0);
    if (!pad.connected)
    {
        m_prevHeld = 0;
        return;
    }
    const unsigned short pressed = static_cast<unsigned short>(pad.held & ~m_prevHeld);
    m_prevHeld = pad.held;
    if (pressed == 0)
        return;

    if (pressed & PS2_PAD_CIRCLE)
    {
        closeScreen();
        return;
    }

    const int count = MusicPlayer::trackCount();
    if (count > 0)
    {
        const int before = MusicPlayer::selectedIndex();
        if (pressed & PS2_PAD_UP)
            MusicPlayer::setSelectedIndex(before - 1);
        if (pressed & PS2_PAD_DOWN)
            MusicPlayer::setSelectedIndex(before + 1);
    }
    if (pressed & PS2_PAD_LEFT)
        MusicPlayer::changeVolume(-1);
    if (pressed & PS2_PAD_RIGHT)
        MusicPlayer::changeVolume(1);

    if (pressed & PS2_PAD_CROSS)
        MusicPlayer::togglePlayPause();
    if (pressed & PS2_PAD_SQUARE)
        MusicPlayer::stopPlayback();
    if (pressed & PS2_PAD_TRIANGLE)
        MusicPlayer::cycleLoop();
    if (pressed & PS2_PAD_SELECT)
        MusicPlayer::toggleShuffle();

    if (pressed & PS2_PAD_L1)
        MusicPlayer::prevTrack();
    else if (pressed & PS2_PAD_L2)
        MusicPlayer::seekByMs(-10000);
    if (pressed & PS2_PAD_R1)
        MusicPlayer::nextTrack();
    else if (pressed & PS2_PAD_R2)
        MusicPlayer::seekByMs(10000);

    if (pressed & PS2_PAD_START)
    {
        MusicPlayer::refreshLibrary();
        s_scroll = 0;
    }
}

void GuiPs2Playlist::closeScreen()
{
    if (mc == nullptr)
        return;
    if (mc->sndManager != nullptr)
        mc->sndManager->playSoundFX("random.back", 1.0f, 1.0f);
    const bool direct = MusicPlayer::openedDirect();
    MusicPlayer::setOpenedDirect(false);
    ps2PadClearLatchedPressed(0);
    if (direct && mc->theWorld != nullptr)
    {
        mc->displayGuiScreen(nullptr);
        return;
    }
    if (parentScreen != nullptr)
    {
        mc->displayGuiScreen(parentScreen);
        return;
    }
    mc->displayGuiScreen(nullptr);
}

void GuiPs2Playlist::drawScreen(int_t mouseX, int_t mouseY, float_t partialTick)
{
    drawGradientRect(0, 0, width, height, static_cast<int_t>(0xc0050505u), static_cast<int_t>(0xe0101010u));

    const int_t panelX = width >= 380 ? 12 : 8;
    const int_t panelW = std::max<int_t>(1, width - panelX * 2);
    const int_t panelY = std::max<int_t>(4, (height - PANEL_HEIGHT - 50) / 2);
    drawPanel(panelX, panelY, panelW, PANEL_HEIGHT);

    const bool active = MusicPlayer::active();
    const bool paused = MusicPlayer::paused();
    const bool finished = MusicPlayer::finished();
    const int count = MusicPlayer::trackCount();
    int sel = MusicPlayer::selectedIndex();
    if (count > 0)
    {
        if (sel < 0) sel = 0;
        if (sel >= count) sel = count - 1;
    }
    else
    {
        sel = 0;
    }
    const int cur = MusicPlayer::currentIndex();
    const unsigned int pos = MusicPlayer::positionMs();
    const unsigned int dur = MusicPlayer::durationMs();

    // Header: title on the left, selected/total counter on the right.
    fontRenderer->drawString("PS2 Music Player", panelX + PANEL_PAD, panelY + 7, COL_PANEL_TEXT);
    {
        char counter[32];
        std::snprintf(counter, sizeof(counter), "%d / %d", count > 0 ? sel + 1 : 0, count);
        const int_t counterW = fontRenderer->getStringWidth(counter);
        fontRenderer->drawString(counter, panelX + panelW - PANEL_PAD - counterW, panelY + 7, COL_PANEL_DIM);
    }

    // Now playing line + progress bar.
    {
        char line[140];
        const char *label = (active && cur >= 0 && cur < count) ? MusicPlayer::trackLabel(cur) : "";
        if (label[0])
            std::snprintf(line, sizeof(line), "Now Playing: %s", label);
        else
            std::snprintf(line, sizeof(line), "Now Playing: -");
        drawFlatLine(fontRenderer, panelX + PANEL_PAD, panelY + 20, line, COL_PANEL_TEXT, panelW - PANEL_PAD * 2);

        const int_t barX = panelX + PANEL_PAD;
        const int_t barY = panelY + 33;
        const int_t barW = std::max<int_t>(80, std::min<int_t>(250, ((panelW - PANEL_PAD * 2) * 56) / 100));
        drawSliderBar(barX, barY, barW, dur ? static_cast<float>(pos) / static_cast<float>(dur) : 0.0f);
        {
            char t[48], curT[16], durT[16];
            formatTime(pos, curT, sizeof(curT));
            formatTime(dur, durT, sizeof(durT));
            std::snprintf(t, sizeof(t), "%s / %s", curT, durT);
            drawFlatLine(fontRenderer, barX + barW + 6, barY - 1, t,
                COL_PANEL_TEXT, panelX + panelW - PANEL_PAD - (barX + barW + 6));
        }
    }

    const int_t listY = panelY + 44;
    const int_t listH = PANEL_HEIGHT - 44 - 6;
    const int_t innerW = panelW - PANEL_PAD * 2;
    const int_t gap = width >= 380 ? 8 : 6;
    const int_t rightW = std::max<int_t>(84, std::min<int_t>(150, (innerW * 38) / 100));
    const int_t listX = panelX + PANEL_PAD;
    const int_t listW = innerW - rightW - gap;
    const int_t rightX = panelX + panelW - PANEL_PAD - rightW;

    drawRecess(listX, listY, listW, listH);
    drawRecess(rightX, listY, rightW, listH);

    const int_t rowX = listX + 3;
    const int_t rowW = listW - 10;
    const int_t rowY0 = listY + RECESS_PAD;

    if (count == 0)
    {
        drawCenteredString(fontRenderer, "No tracks found", listX + listW / 2, listY + 28, 0xffffffff);
        drawCenteredString(fontRenderer, "Put MP3 or WAV files into", listX + listW / 2, listY + 44, 0xffd0d0d0);
        drawCenteredString(fontRenderer, "the music/ folder next to the ELF", listX + listW / 2, listY + 58, 0xffd0d0d0);
    }
    else
    {
        if (sel < s_scroll) s_scroll = sel;
        if (sel >= s_scroll + ROWS) s_scroll = sel - ROWS + 1;
        if (s_scroll < 0) s_scroll = 0;
        if (s_scroll > count - ROWS) s_scroll = count > ROWS ? count - ROWS : 0;

        int shown = count - s_scroll;
        if (shown > ROWS) shown = ROWS;
        for (int i = 0; i < shown; ++i)
        {
            const int idx = s_scroll + i;
            const int_t y = rowY0 + i * ROW_PITCH;
            const bool selected = idx == sel;
            const bool playing = active && idx == cur;
            drawRect(rowX, y, rowX + rowW, y + ROW_HEIGHT,
                selected ? COL_ROW_SELECTED : (playing ? COL_ROW_PLAYING : COL_ROW_NORMAL));
            drawRect(rowX, y, rowX + rowW, y + 1, selected ? COL_ROW_TOP_SELECTED : COL_ROW_TOP);
            drawRect(rowX, y + ROW_HEIGHT - 1, rowX + rowW, y + ROW_HEIGHT, COL_ROW_BOTTOM);

            char line[160];
            std::snprintf(line, sizeof(line), "%s%s%s", playing ? "> " : "  ",
                MusicPlayer::trackLabel(idx),
                (playing && paused) ? "  [Paused]" : "");
            const int_t lineCol = selected ? COL_TEXT_SELECTED
                : (playing ? COL_TEXT_PLAYING : COL_TEXT_NORMAL);
            drawStatusLine(fontRenderer, rowX + 5, y + ROW_TEXT_OFFSET, line, lineCol, rowW - 10);
        }
        if (count > ROWS)
        {
            const int_t trackX = listX + listW - 5;
            const int_t trackY = rowY0;
            const int_t trackH = ROWS * ROW_PITCH - 2;
            drawRect(trackX, trackY, trackX + 3, trackY + trackH, 0xff303030);
            int_t thumbH = (trackH * ROWS) / count;
            if (thumbH < 10) thumbH = 10;
            const int_t ty = trackY + ((trackH - thumbH) * s_scroll) / (count - ROWS);
            drawRect(trackX, ty, trackX + 3, ty + thumbH, 0xffb8b8b8);
        }
    }

    // Right panel: status and playback options.
    {
        const int_t x = rightX + 7;
        const int_t maxTextW = rightW - 14;
        int_t y = listY + 6;
        const char *st = MusicPlayer::statusText();
        drawStatusLine(fontRenderer, x, y, st,
            active && !paused && !finished ? COL_STATUS_ACTIVE : 0xffffffff, maxTextW);
        y += 11;
        char buf[96];
        std::snprintf(buf, sizeof(buf), "Loop: %s", MusicPlayer::loopName());
        drawStatusLine(fontRenderer, x, y, buf, 0xffffffff, maxTextW);
        y += 11;
        std::snprintf(buf, sizeof(buf), "Shuffle: %s", MusicPlayer::shuffle() ? "On" : "Off");
        drawStatusLine(fontRenderer, x, y, buf, 0xffffffff, maxTextW);
        y += 11;
        std::snprintf(buf, sizeof(buf), "Volume: %d/10", MusicPlayer::volume());
        drawStatusLine(fontRenderer, x, y, buf, 0xffffffff, maxTextW);
        y += 11;
        drawSliderBar(x, y, maxTextW, static_cast<float>(MusicPlayer::volume()) / 10.0f);
        y += 14;
        if (count > 0)
        {
            std::snprintf(buf, sizeof(buf), "Selected: %s", MusicPlayer::trackLabel(sel));
            drawStatusLine(fontRenderer, x, y, buf, 0xffd8d8d8, maxTextW);
            y += 11;
        }
        if (active && dur > 0)
        {
            char curT[16], durT[16];
            formatTime(pos, curT, sizeof(curT));
            formatTime(dur, durT, sizeof(durT));
            std::snprintf(buf, sizeof(buf), "Time: %s / %s", curT, durT);
            drawStatusLine(fontRenderer, x, y, buf, 0xffd8d8d8, maxTextW);
        }
    }

    // Two compact hint rows, matching the OCH-EX music screen.
    {
        static const char *const row1Buttons[6] = {"D-Pad", "Cross", "Square", "Triangle", "Select", "Circle"};
        static const char *const row1Actions[6] = {"Select", "Play/Pause", "Stop", "Loop", "Shuffle", "Back"};
        static const char *const row2Buttons[5] = {"L1", "R1", "L2", "R2", "Start"};
        static const char *const row2Actions[5] = {"Prev", "Next", "Seek -10s", "Seek +10s", "Refresh"};
        drawHintRow(mc, width, height - 46, row1Buttons, row1Actions, 6);
        drawHintRow(mc, width, height - 30, row2Buttons, row2Actions, 5);
    }

    GuiScreen::drawScreen(mouseX, mouseY, partialTick);
}

#endif // PS2_PLATFORM
