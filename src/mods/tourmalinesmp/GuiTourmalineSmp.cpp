#include "mods/tourmalinesmp/GuiTourmalineSmp.h"
#include "mods/tourmalinesmp/TourmalineSmpMod.h"
#include "mods/tourmalinesmp/SkinRestorer.h"

#include "mods/ModIcons.h"

#include "client/Minecraft.h"
#include "net/minecraft/src/BiomeGenBase.h"
#include "net/minecraft/src/ControlIcon.h"
#include "net/minecraft/src/EntityPlayer.h"
#include "net/minecraft/src/EntityPlayerSP.h"
#include "net/minecraft/src/FontRenderer.h"
#include "net/minecraft/src/Gui.h"
#include "net/minecraft/src/GuiChat.h"
#include "net/minecraft/src/GuiPlayerInfo.h"
#include "net/minecraft/src/NetClientHandler.h"
#include "net/minecraft/src/RenderEngine.h"
#include "net/minecraft/src/SoundManager.h"
#include "net/minecraft/src/StringTranslate.h"
#include "net/minecraft/src/World.h"
#include "net/minecraft/src/WorldProvider.h"
#include "net/minecraft/src/WorldInfo.h"
#include "net/minecraft/src/legacy/LegacyMenuHints.h"
#include "net/minecraft/src/legacy/LegacyUiTexture.h"
#include "net/minecraft/src/legacy/LegacyUiTheme.h"
#include "platform/Input.h"
#include "platform/PlatformConfig.h"
#include "java/System.h"
#include "pc/lwjgl/Keyboard.h"
#include "pc/lwjgl/Mouse.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>

namespace
{
constexpr int COL_PANEL_TEXT = 0xff2f3838;
constexpr int COL_PANEL_MUTED = 0xff4a5b5b;
constexpr int COL_CARD_DARK = 0xff14181e;
constexpr int COL_CARD_FILL = 0xff1d232c;
constexpr int COL_CARD_LINE = 0xff303a48;
constexpr int COL_CARD_HI = 0xff3f4d60;
constexpr int COL_TEXT = 0xfff0f0f0;
constexpr int COL_TEXT_DIM = 0xff9da8b7;
constexpr int COL_TEXT_MUTED = 0xff77818f;
constexpr int COL_ACCENT = 0xff63e6d5;
constexpr int COL_ACCENT_DIM = 0xff3fa89f;
constexpr int COL_SELECTED = 0xffffff8a;
constexpr int COL_SELECTED_TOP = 0xff627b98;
constexpr int COL_SELECTED_BOTTOM = 0xff42566f;
constexpr int COL_GREEN = 0xff8cff8c;
constexpr int COL_RED = 0xffff7b7b;
constexpr int COL_AMBER = 0xffffc66b;
constexpr int COL_ORANGE = 0xffff9a4d;
constexpr int COL_ROW_DARK = 0xff222932;
constexpr int COL_ROW_EDGE = 0xff313b47;

LegacyUiTexture g_tickBox("/legacy/tickbox.png");
LegacyUiTexture g_tickBoxHovered("/legacy/tickbox_hovered.png");
LegacyUiTexture g_tick("/legacy/tick.png");

bool isSpanishLanguage()
{
    StringTranslate *tr = StringTranslate::getInstance();
    if (tr == nullptr)
        return false;
    const std::string &lang = tr->getCurrentLanguage();
    return lang.rfind("es", 0) == 0;
}

bool pointInRect(int_t x, int_t y, int_t rx, int_t ry, int_t rw, int_t rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

bool equalsIgnoreCaseAscii(const std::string &a, const std::string &b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        unsigned char ca = static_cast<unsigned char>(a[i]);
        unsigned char cb = static_cast<unsigned char>(b[i]);
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb - 'A' + 'a');
        if (ca != cb)
            return false;
    }
    return true;
}

std::string lowerAscii(const std::string &text)
{
    std::string out = text;
    for (char &c : out)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

void drawEmbossed(FontRenderer *font, const std::string &text, int_t x, int_t y, int_t color)
{
    if (font == nullptr || text.empty())
        return;
    font->drawString(text, x + 1, y + 1, static_cast<int_t>(0xfff4f4f4u));
    font->drawString(text, x, y, color);
}

void drawLegacyPanelFrame(int_t left, int_t top, int_t width, int_t height)
{
    const LegacyUiTheme &theme = legacyUiTheme();
    const int_t right = left + width;
    const int_t bottom = top + height;
    const int_t cut = theme.panelCornerCut;

    const auto roundedFill = [cut](int_t l, int_t t, int_t r, int_t b, int_t color)
    {
        Gui::drawRect(l + cut, t, r - cut, b, color);
        Gui::drawRect(l, t + cut, r, b - cut, color);
        Gui::drawRect(l + 1, t + 1, r - 1, t + cut, color);
        Gui::drawRect(l + 1, b - cut, r - 1, b - 1, color);
    };

    roundedFill(left + 2, top + 2, right + 2, bottom + 2, theme.panelDropShadowColor);
    roundedFill(left - 1, top - 1, right + 1, bottom + 1, theme.panelBorderColor);
    roundedFill(left, top, right, bottom, static_cast<int_t>(0xffc4c4c4u));

    Gui::drawRect(left + 2, top + 1, right - 2, top + 2, theme.panelHighlightColor);
    Gui::drawRect(left + 1, top + 2, left + 2, bottom - 2, theme.panelHighlightColor);
    Gui::drawRect(left + 2, bottom - 2, right - 2, bottom - 1, theme.panelShadowColor);
    Gui::drawRect(right - 2, top + 2, right - 1, bottom - 2, theme.panelShadowColor);
}

void drawRecessedCard(int_t x, int_t y, int_t w, int_t h)
{
    Gui::drawRect(x, y, x + w, y + h, COL_CARD_DARK);
    Gui::drawRect(x + 1, y + 1, x + w - 1, y + h - 1, COL_CARD_FILL);
    Gui::drawRect(x + 1, y + 1, x + w - 1, y + 2, COL_CARD_LINE);
    Gui::drawRect(x + 1, y + 1, x + 2, y + h - 1, COL_CARD_LINE);
    Gui::drawRect(x + 1, y + h - 2, x + w - 1, y + h - 1, 0xff11141a);
    Gui::drawRect(x + w - 2, y + 1, x + w - 1, y + h - 1, 0xff11141a);
}

void drawGem(int_t x, int_t y, int_t size, const std::string &name, bool self)
{
    struct Palette { std::uint32_t base; std::uint32_t light; std::uint32_t dark; };
    static const Palette palettes[] = {
        {0xff2ec7b8u, 0xff9cf7eeu, 0xff1b8a82u},
        {0xff3fa8e8u, 0xffa9ddffu, 0xff286e9cu},
        {0xffd65aa0u, 0xffffb4d6u, 0xff92386bu},
        {0xff55c96au, 0xffb9ffbeu, 0xff318a44u},
        {0xffe0b23fu, 0xffffe7a3u, 0xff9a741eu},
        {0xffa06ee8u, 0xffd8bcffu, 0xff683f9eu},
        {0xffff8652u, 0xffffc6a6u, 0xffb0522eu},
        {0xff7cd67au, 0xffd6ffd2u, 0xff4a9348u},
    };
    std::uint32_t hash = 2166136261u;
    for (unsigned char c : name)
    {
        hash ^= c;
        hash *= 16777619u;
    }
    const Palette &pal = palettes[self ? 0u : (hash % 8u)];
    Gui::drawRect(x, y, x + size, y + size, 0xff0a0f14);
    const int_t edge = std::max<int_t>(1, size / 8);
    const int_t in = edge;
    const int_t mid = size / 2;
    Gui::drawRect(x + in, y + in * 2, x + size - in, y + size - in * 2, static_cast<int_t>(pal.base));
    Gui::drawRect(x + in * 2, y + in, x + size - in * 2, y + size - in, static_cast<int_t>(pal.base));
    Gui::drawRect(x + in * 2, y + in * 2, x + mid + in, y + mid + in, static_cast<int_t>(pal.light));
    Gui::drawRect(x + mid, y + mid, x + size - in * 2, y + size - in * 2, static_cast<int_t>(pal.dark));
    Gui::drawRect(x + in * 2, y + in * 2, x + in * 3, y + in * 3, 0xffffffff);
}

int pingLevel(int ping)
{
    if (ping <= 0 || ping < 150) return 0;
    if (ping < 300) return 1;
    if (ping < 600) return 2;
    if (ping < 1000) return 3;
    return 4;
}

int pingColor(int ping)
{
    switch (pingLevel(ping))
    {
        case 0: return 0xff63e67a;
        case 1: return 0xff9cff6b;
        case 2: return 0xffe8e45a;
        case 3: return COL_ORANGE;
        default: return COL_RED;
    }
}

// 5 signal bars, right-aligned at rightX. Returns the left edge of the bars.
int_t drawPingBars(int_t rightX, int_t y, int ping)
{
    const int levels = 5 - pingLevel(ping);
    const int_t color = pingColor(ping);
    for (int i = 0; i < 5; ++i)
    {
        const int_t bx = rightX - 14 + i * 3;
        const int_t h = 2 + i;
        Gui::drawRect(bx, y + 8 - h, bx + 2, y + 8, 0xff343c48);
        if (i < levels)
            Gui::drawRect(bx, y + 8 - h, bx + 2, y + 8, color);
    }
    return rightX - 14;
}

std::string formatDuration(long_t ms)
{
    if (ms < 0) ms = 0;
    const long_t totalSec = ms / 1000;
    const long_t h = totalSec / 3600;
    const long_t m = (totalSec / 60) % 60;
    const long_t s = totalSec % 60;
    char buf[32];
    if (h > 0)
        std::snprintf(buf, sizeof(buf), "%lld:%02lld:%02lld", static_cast<long long>(h),
            static_cast<long long>(m), static_cast<long long>(s));
    else
        std::snprintf(buf, sizeof(buf), "%02lld:%02lld", static_cast<long long>(m),
            static_cast<long long>(s));
    return buf;
}

void drawLegacyCheckbox(Minecraft *mc, int_t x, int_t y, bool checked, bool selected)
{
    if (mc != nullptr && mc->renderEngine != nullptr)
    {
        const int_t boxTex = (selected ? g_tickBoxHovered : g_tickBox).resolve(mc->renderEngine);
        if (boxTex >= 0)
            legacyDrawUiTexture(boxTex, x, y, 12, 12, 0.0f);
        else
        {
            Gui::drawRect(x, y, x + 12, y + 12, static_cast<int_t>(0xff303030u));
            Gui::drawRect(x + 1, y + 1, x + 11, y + 11,
                selected ? static_cast<int_t>(0xff7f87bfu) : static_cast<int_t>(0xff878787u));
            Gui::drawRect(x + 1, y + 10, x + 11, y + 11, 0xfff0f0f0);
        }
        if (checked)
        {
            const int_t tickTex = g_tick.resolve(mc->renderEngine);
            if (tickTex >= 0)
                legacyDrawUiTexture(tickTex, x - 1, y - 3, 16, 14, 0.0f);
            else
            {
                Gui::drawRect(x + 2, y + 4, x + 4, y + 6, 0xffffff00);
                Gui::drawRect(x + 4, y + 5, x + 6, y + 8, 0xffffff00);
                Gui::drawRect(x + 6, y + 2, x + 8, y + 7, 0xffffff00);
            }
        }
    }
}

void drawActionButton(FontRenderer *font, int_t x, int_t y, int_t w, int_t h,
    const std::string &label, const std::string &keyHint, bool hovered, bool disabled)
{
    if (font == nullptr)
        return;
    const int_t border = disabled ? 0xff12151a : (hovered ? 0xff7ce0d6 : 0xff0c1015);
    Gui::drawRect(x, y, x + w, y + h, border);
    if (disabled)
    {
        Gui::drawRect(x + 1, y + 1, x + w - 1, y + h - 1, 0xff232932);
    }
    else
    {
        Gui::drawRect(x + 1, y + 1, x + w - 1, y + h - 1, hovered ? 0xff3b5d6d : 0xff294652);
        Gui::drawRect(x + 1, y + 1, x + w - 1, y + 2, hovered ? 0xff9cf7ee : 0xff4d7f86);
        Gui::drawRect(x + 1, y + h - 2, x + w - 1, y + h - 1, 0xff152a32);
    }
    const int_t textY = y + (h - 8) / 2;
    const std::string hint = keyHint.empty() ? std::string() : ("[" + keyHint + "]");
    const int_t hintW = hint.empty() ? 0 : font->getStringWidth(hint) + 4;
    const std::string shown = font->trimStringToWidth(label, std::max<int_t>(1, w - 8 - hintW));
    font->drawStringWithShadow(shown, x + 5, textY, disabled ? COL_TEXT_MUTED : COL_TEXT);
    if (!hint.empty())
        font->drawStringWithShadow(hint, x + w - font->getStringWidth(hint) - 4, textY,
            disabled ? COL_TEXT_MUTED : COL_ACCENT);
}

const char *primaryKeyLabel()
{
#if PLATFORM_PS2 || PLATFORM_PSP
    return "Cross";
#elif PLATFORM_WII || PLATFORM_3DS
    return "A";
#else
    return "Enter";
#endif
}

const char *secondaryKeyLabel()
{
#if PLATFORM_PS2 || PLATFORM_PSP
    return "Square";
#elif PLATFORM_WII || PLATFORM_3DS
    return "X";
#else
    return "M";
#endif
}

class GuiTourmalineNotice : public GuiScreen
{
public:
    explicit GuiTourmalineNotice(GuiScreen *parent) : m_parent(parent) {}

    void keyTyped(char_t c, int_t key) override
    {
        (void)c;
        if (key == lwjgl::Keyboard::KEY_ESCAPE || key == lwjgl::Keyboard::KEY_RETURN ||
            key == lwjgl::Keyboard::KEY_SPACE)
        {
            closeNotice();
            return;
        }
        GuiScreen::keyTyped(c, key);
    }

    void mouseClicked(int_t x, int_t y, int_t button) override
    {
        (void)x;
        (void)y;
        if (button == 0)
            closeNotice();
    }

    void handleSpecializedMenuInput() override
    {
#if PLATFORM_PS2 || PLATFORM_WII || PLATFORM_PSP || PLATFORM_3DS
        if (platformTextInputSnapshot(0).pressed &
            (PLATFORM_TEXT_CLOSE | PLATFORM_TEXT_TYPE | PLATFORM_TEXT_ENTER | PLATFORM_TEXT_BACK))
            closeNotice();
#endif
    }

    bool usesSpecializedMenuNavigation() const override { return true; }

    void drawScreen(int_t mouseX, int_t mouseY, float_t partialTick) override
    {
        drawDefaultBackground();
        const bool es = isSpanishLanguage();
        const int_t panelW = std::min<int_t>(288, width - 20);
        const int_t panelH = 90;
        const int_t panelX = (width - panelW) / 2;
        const int_t panelY = (height - panelH) / 2 - 4;
        drawLegacyPanelFrame(panelX, panelY, panelW, panelH);
        drawModIcon("tourmalinesmp", panelX + 9, panelY + 9, 16);
        drawEmbossed(fontRenderer, "Tourmaline SMP Utils", panelX + 31, panelY + 13, COL_PANEL_TEXT);
        Gui::drawRect(panelX + 8, panelY + 30, panelX + panelW - 8, panelY + 31, 0xff8f9b9b);
        const std::string line1 = es ? "Disponible solo en mundos multijugador."
                                     : "Available in multiplayer worlds only.";
        const std::string line2 = es ? "Conectate a un servidor para abrir el menu."
                                     : "Join a server to open the menu.";
        drawCenteredString(fontRenderer, fontRenderer->trimStringToWidth(line1, panelW - 16),
            panelX + panelW / 2, panelY + 39, 0xff2f3838);
        drawCenteredString(fontRenderer, fontRenderer->trimStringToWidth(line2, panelW - 16),
            panelX + panelW / 2, panelY + 53, 0xff4d5f5f);

        const int_t hintY = legacyHintRowY(height, mc != nullptr && mc->isSplitScreenActive());
#if PLATFORM_PS2 || PLATFORM_PSP
        const std::string buttons[] = {"Circle"};
#elif PLATFORM_WII || PLATFORM_3DS
        const std::string buttons[] = {"B"};
#else
        const std::string buttons[] = {"Esc"};
#endif
        const std::string actions[] = {es ? "Volver" : "Back"};
        drawControlHintRow(mc, width, hintY, buttons, actions, 1);
        GuiScreen::drawScreen(mouseX, mouseY, partialTick);
    }

private:
    void closeNotice()
    {
        if (mc == nullptr)
            return;
        if (m_parent != nullptr)
            mc->displayGuiScreen(m_parent);
        else
        {
            mc->displayGuiScreen(nullptr);
            mc->setIngameFocus();
        }
    }

    GuiScreen *m_parent = nullptr;
};
} // namespace

GuiScreen *createTourmalineSmpUnavailableScreen(GuiScreen *parent)
{
    return new GuiTourmalineNotice(parent);
}

GuiTourmalineSmp::GuiTourmalineSmp(TourmalineSmpMod *mod, GuiScreen *parent, int playerIndex)
    : m_mod(mod), m_parentScreen(parent), m_playerIndex(playerIndex)
{
}

bool GuiTourmalineSmp::isSpanish() const
{
    return isSpanishLanguage();
}

std::string GuiTourmalineSmp::tr(const char *english, const char *spanish) const
{
    return isSpanish() ? spanish : english;
}

std::string GuiTourmalineSmp::fitText(const std::string &text, int_t maxWidth) const
{
    if (fontRenderer == nullptr || maxWidth <= 0)
        return "";
    if (fontRenderer->getStringWidth(text) <= maxWidth)
        return text;
    const std::string ellipsis = "...";
    const int_t ellipsisWidth = fontRenderer->getStringWidth(ellipsis);
    if (maxWidth <= ellipsisWidth)
        return fontRenderer->trimStringToWidth(text, maxWidth);
    std::string trimmed = fontRenderer->trimStringToWidth(text, maxWidth - ellipsisWidth);
    while (!trimmed.empty() && fontRenderer->getStringWidth(trimmed) + ellipsisWidth > maxWidth)
        trimmed.pop_back();
    return trimmed + ellipsis;
}

EntityPlayerSP *GuiTourmalineSmp::localPlayer() const
{
    if (mc == nullptr)
        return nullptr;
    if (mc->isSplitScreenActive())
    {
        if (m_playerIndex == 1 && mc->thePlayer2 != nullptr)
            return mc->thePlayer2;
        if (m_playerIndex == 0 && mc->thePlayerOne != nullptr)
            return mc->thePlayerOne;
    }
    if (mc->thePlayer != nullptr)
        return mc->thePlayer;
    return mc->thePlayerOne;
}

NetClientHandler *GuiTourmalineSmp::handler() const
{
    return TourmalineSmpMod::getHandler(mc);
}

void GuiTourmalineSmp::initGui()
{
    m_tab = 0;
    m_playerSel = 0;
    m_playerScroll = 0;
    m_toolSel = 0;
    m_skinSel = 1;
    refreshPlayers();
    refreshServer();
    rebuildTools();
    rebuildSkinRows();
    for (std::size_t i = 0; i < m_tools.size(); ++i)
    {
        if (m_tools[i].kind != TOOL_HEADER &&
            (m_tools[i].kind != TOOL_LAST_DEATH || m_tools[i].enabled))
        {
            m_toolSel = static_cast<int>(i);
            break;
        }
    }
    validateSkinSelection();
    clampPlayerSelection();
    m_layout = computeLayout();
}

void GuiTourmalineSmp::updateScreen()
{
    GuiScreen::updateScreen();
    if (mc == nullptr || m_mod == nullptr)
        return;
    refreshPlayers();
    refreshServer();
    rebuildTools();
    rebuildSkinRows();
    validateSkinSelection();
    clampPlayerSelection();
    if (m_toolSel < 0 || m_toolSel >= static_cast<int>(m_tools.size()) ||
        m_tools[static_cast<std::size_t>(m_toolSel)].kind == TOOL_HEADER ||
        (m_tools[static_cast<std::size_t>(m_toolSel)].kind == TOOL_LAST_DEATH &&
         !m_tools[static_cast<std::size_t>(m_toolSel)].enabled))
    {
        int found = -1;
        for (std::size_t i = 0; i < m_tools.size(); ++i)
        {
            if (m_tools[i].kind != TOOL_HEADER &&
                (m_tools[i].kind != TOOL_LAST_DEATH || m_tools[i].enabled))
            {
                found = static_cast<int>(i);
                break;
            }
        }
        m_toolSel = found;
    }
    m_layout = computeLayout();
}

void GuiTourmalineSmp::handleSpecializedMenuInput()
{
#if PLATFORM_PS2 || PLATFORM_WII || PLATFORM_3DS || PLATFORM_PSP
    const PlatformTextInputSnapshot pad = platformTextInputSnapshot(m_playerIndex);
    if (!pad.connected || pad.pressed == 0)
        return;
    const std::uint32_t pressed = pad.pressed;
    if ((pressed & PLATFORM_TEXT_CLOSE) != 0)
    {
        closeScreen();
        return;
    }
    if ((pressed & PLATFORM_TEXT_PREV_PAGE) != 0 || (pressed & PLATFORM_TEXT_LEFT) != 0)
        changeTab(-1);
    if ((pressed & PLATFORM_TEXT_NEXT_PAGE) != 0 || (pressed & PLATFORM_TEXT_RIGHT) != 0)
        changeTab(1);
    if ((pressed & PLATFORM_TEXT_UP) != 0)
        moveSelection(-1);
    if ((pressed & PLATFORM_TEXT_DOWN) != 0)
        moveSelection(1);
    if ((pressed & PLATFORM_TEXT_TYPE) != 0)
        primaryAction();
    if ((pressed & PLATFORM_TEXT_BACK) != 0)
        secondaryAction();
#endif
}

void GuiTourmalineSmp::keyTyped(char_t c, int_t key)
{
    (void)c;
    if (key == lwjgl::Keyboard::KEY_ESCAPE)
    {
        closeScreen();
        return;
    }
    if (key == lwjgl::Keyboard::KEY_UP)
    {
        moveSelection(-1);
        return;
    }
    if (key == lwjgl::Keyboard::KEY_DOWN)
    {
        moveSelection(1);
        return;
    }
    if (key == lwjgl::Keyboard::KEY_LEFT || key == lwjgl::Keyboard::KEY_PRIOR)
    {
        changeTab(-1);
        return;
    }
    if (key == lwjgl::Keyboard::KEY_RIGHT || key == lwjgl::Keyboard::KEY_NEXT ||
        key == lwjgl::Keyboard::KEY_TAB)
    {
        changeTab(1);
        return;
    }
    if (key == lwjgl::Keyboard::KEY_RETURN || key == lwjgl::Keyboard::KEY_SPACE)
    {
        primaryAction();
        return;
    }
    if (key == lwjgl::Keyboard::KEY_M)
    {
        secondaryAction();
        return;
    }
    if (key == lwjgl::Keyboard::KEY_C && m_tab == 1)
    {
        secondaryAction();
        return;
    }
    GuiScreen::keyTyped(c, key);
}

void GuiTourmalineSmp::handleMouseInput()
{
    GuiScreen::handleMouseInput();
    if (mc == nullptr)
        return;
    const int wheel = lwjgl::Mouse::getEventDWheel();
    if (wheel == 0)
        return;
    if (m_tab == 0 && !m_players.empty())
        moveSelection(wheel > 0 ? -1 : 1);
    else if (m_tab == 2 || m_tab == 3)
        moveSelection(wheel > 0 ? -1 : 1);
}

void GuiTourmalineSmp::mouseClicked(int_t x, int_t y, int_t button)
{
    if (button != 0)
        return;
    for (int i = 0; i < 4; ++i)
    {
        if (pointInRect(x, y, m_layout.tabX[i], m_layout.tabY, m_layout.tabW[i], m_layout.tabH))
        {
            setTab(i);
            return;
        }
    }
    if (m_tab == 0)
    {
        if (!m_players.empty())
        {
            const int_t rowW = std::max<int_t>(1, m_layout.listW - 6);
            for (int slot = 0; slot < m_layout.visibleRows; ++slot)
            {
                const int index = m_playerScroll + slot;
                if (index < 0 || index >= static_cast<int>(m_players.size()))
                    break;
                const int_t rowY = m_layout.listY + slot * m_layout.rowPitch;
                if (pointInRect(x, y, m_layout.listX, rowY, rowW, m_layout.rowH))
                {
                    if (m_playerSel != index)
                    {
                        m_playerSel = index;
                        playSound("random.focus", 1.0f);
                    }
                    return;
                }
            }
        }
        for (int i = 0; i < m_layout.playerActionCount; ++i)
        {
            if (pointInRect(x, y, m_layout.playerActionX[i], m_layout.playerActionY[i],
                    m_layout.playerActionW[i], m_layout.playerActionH[i]))
            {
                if (i == 0)
                    primaryAction();
                else
                    secondaryAction();
                return;
            }
        }
    }
    else if (m_tab == 1)
    {
        if (m_layout.serverActionW > 0 &&
            pointInRect(x, y, m_layout.serverActionX, m_layout.serverActionY,
                m_layout.serverActionW, m_layout.serverActionH))
        {
            primaryAction();
            return;
        }
    }
    else if (m_tab == 2)
    {
        for (std::size_t i = 0; i < m_tools.size(); ++i)
        {
            if (m_tools[i].kind == TOOL_HEADER)
                continue;
            const int_t ry = m_layout.toolRowY[i];
            const int_t rh = m_layout.toolRowH[i];
            if (rh <= 0 || !pointInRect(x, y, m_layout.contentX + 3, ry, m_layout.contentW - 6, rh))
                continue;
            if (m_tools[i].kind == TOOL_LAST_DEATH && !m_tools[i].enabled)
                return;
            m_toolSel = static_cast<int>(i);
            playSound("random.focus", 1.0f);
            primaryAction();
            return;
        }
    }
    else if (m_tab == 3)
    {
        for (std::size_t i = 0; i < m_skinRows.size(); ++i)
        {
            if (m_skinRows[i].kind == TOOL_HEADER || !isSkinRowSelectable(m_skinRows[i]))
                continue;
            const int_t ry = m_layout.toolRowY[i];
            const int_t rh = m_layout.toolRowH[i];
            if (rh <= 0 || !pointInRect(x, y, m_layout.contentX + 3, ry, m_layout.contentW - 6, rh))
                continue;
            m_skinSel = static_cast<int>(i);
            playSound("random.focus", 1.0f);
            primaryAction();
            return;
        }
    }
}

void GuiTourmalineSmp::refreshPlayers()
{
    std::string previousName;
    if (m_playerSel >= 0 && m_playerSel < static_cast<int>(m_players.size()))
        previousName = m_players[static_cast<std::size_t>(m_playerSel)].name;

    m_players.clear();
    const NetClientHandler *net = handler();
    if (net == nullptr || mc == nullptr || mc->theWorld == nullptr)
        return;

    EntityPlayerSP *local = localPlayer();
    const std::string localName = local != nullptr ? std::string(local->username) : std::string();
    const std::vector<GuiPlayerInfo *> &list = net->getPlayerNames();
    m_players.reserve(list.size());

    for (GuiPlayerInfo *info : list)
    {
        if (info == nullptr || info->name.empty())
            continue;
        PlayerRow row;
        row.name = info->name;
        row.ping = info->responseTime;
        row.self = !localName.empty() && equalsIgnoreCaseAscii(row.name, localName);
        if (!row.self && local != nullptr)
        {
            for (EntityPlayer *entity : mc->theWorld->playerEntities)
            {
                if (entity == nullptr || entity == local)
                    continue;
                if (!equalsIgnoreCaseAscii(entity->username, row.name))
                    continue;
                const double dx = entity->posX - local->posX;
                const double dy = entity->posY - local->posY;
                const double dz = entity->posZ - local->posZ;
                row.near = true;
                row.distance = static_cast<int>(std::floor(std::sqrt(dx * dx + dy * dy + dz * dz) + 0.5));
                const double angle = std::atan2(dx, -dz);
                const double sector = std::floor((angle + 3.14159265358979323846 / 8.0) /
                                                 (3.14159265358979323846 / 4.0));
                int dir = static_cast<int>(sector) % 8;
                if (dir < 0) dir += 8;
                row.dir = dir;
                break;
            }
        }
        m_players.push_back(row);
    }

    std::sort(m_players.begin(), m_players.end(),
        [](const PlayerRow &a, const PlayerRow &b)
        {
            if (a.self != b.self)
                return a.self;
            return lowerAscii(a.name) < lowerAscii(b.name);
        });

    if (!previousName.empty())
    {
        for (std::size_t i = 0; i < m_players.size(); ++i)
        {
            if (m_players[i].name == previousName)
            {
                m_playerSel = static_cast<int>(i);
                break;
            }
        }
    }
    clampPlayerSelection();
}

void GuiTourmalineSmp::clampPlayerSelection()
{
    if (m_players.empty())
    {
        m_playerSel = 0;
        m_playerScroll = 0;
        return;
    }
    if (m_playerSel < 0)
        m_playerSel = 0;
    if (m_playerSel >= static_cast<int>(m_players.size()))
        m_playerSel = static_cast<int>(m_players.size()) - 1;
    const int visible = std::max<int_t>(1, m_layout.visibleRows);
    if (m_playerSel < m_playerScroll)
        m_playerScroll = m_playerSel;
    if (m_playerSel >= m_playerScroll + visible)
        m_playerScroll = m_playerSel - visible + 1;
    const int maxScroll = std::max(0, static_cast<int>(m_players.size()) - visible);
    if (m_playerScroll < 0)
        m_playerScroll = 0;
    if (m_playerScroll > maxScroll)
        m_playerScroll = maxScroll;
}

int GuiTourmalineSmp::selectedPlayerIndex() const
{
    if (m_players.empty() || m_playerSel < 0 || m_playerSel >= static_cast<int>(m_players.size()))
        return -1;
    return m_playerSel;
}

int GuiTourmalineSmp::selectedToolIndex() const
{
    if (m_toolSel < 0 || m_toolSel >= static_cast<int>(m_tools.size()))
        return -1;
    const ToolRow &row = m_tools[static_cast<std::size_t>(m_toolSel)];
    if (row.kind == TOOL_HEADER)
        return -1;
    if (row.kind == TOOL_LAST_DEATH && !row.enabled)
        return -1;
    return m_toolSel;
}

void GuiTourmalineSmp::refreshServer()
{
    m_server = ServerSnapshot{};
    if (mc == nullptr || m_mod == nullptr)
        return;
    const NetClientHandler *net = handler();
    if (net == nullptr)
        return;

    m_server.valid = true;
    m_server.host = net->getServerHostname();
    m_server.maxPlayers = net->currentServerMaxPlayers > 0 ? net->currentServerMaxPlayers : 0;
    m_server.listAvailable = !net->getPlayerNames().empty();
    m_server.online = static_cast<int>(net->getPlayerNames().size());
    m_server.sessionMs = System::currentTimeMillis() - m_mod->sessionStartMs();
    if (m_server.sessionMs < 0)
        m_server.sessionMs = 0;

    EntityPlayerSP *player = localPlayer();
    if (player != nullptr)
    {
        m_server.selfName = player->username;
        m_server.x = static_cast<int>(std::floor(player->posX));
        m_server.y = static_cast<int>(std::floor(player->posY));
        m_server.z = static_cast<int>(std::floor(player->posZ));
        m_server.yaw = player->rotationYaw;
        m_server.dim = player->dimension;
        World *world = player->worldObj != nullptr ? player->worldObj : mc->theWorld;
        if (world != nullptr)
        {
            if (world->worldProvider != nullptr)
                m_server.dim = world->worldProvider->worldType;
            BiomeGenBase *biome = world->getBiomeGenForCoords(m_server.x, m_server.z);
            if (biome != nullptr)
                m_server.biome = biome->biomeName;
            const long_t worldTime = world->getWorldTime();
            const long_t clampedTime = worldTime < 0 ? 0 : worldTime;
            m_server.day = static_cast<int>(clampedTime / 24000LL) + 1;
            const long_t ticks = clampedTime % 24000LL;
            m_server.hour = static_cast<int>((ticks / 1000LL + 6LL) % 24LL);
            m_server.minute = static_cast<int>((ticks % 1000LL) * 60LL / 1000LL);
            if (world->isThundering())
                m_server.weather = 2;
            else if (world->isRaining())
                m_server.weather = 1;
            else
                m_server.weather = 0;
            m_server.difficulty = std::max(0, std::min(3, world->difficultySetting));
        }
    }
}

void GuiTourmalineSmp::rebuildTools()
{
    m_tools.clear();
    const bool alerts = m_mod != nullptr && m_mod->alertsEnabled();
    m_tools.push_back({TOOL_HEADER, tr("SETTINGS", "AJUSTES"), "", false});
    m_tools.push_back({TOOL_TOGGLE_ALERTS, tr("Connection alerts", "Avisos de conexion"),
        alerts ? tr("ON", "SI") : tr("OFF", "NO"), alerts});
    m_tools.push_back({TOOL_HEADER, tr("QUICK MESSAGES", "MENSAJES RAPIDOS"), "", false});
    m_tools.push_back({TOOL_QUICK_COORDS, tr("Share location", "Compartir ubicacion"), "", true});
    m_tools.push_back({TOOL_QUICK_ON_WAY, tr("On my way", "Voy en camino"), "", true});
    m_tools.push_back({TOOL_QUICK_HELP, tr("Need help", "Necesito ayuda"), "", true});
    m_tools.push_back({TOOL_QUICK_NEARBY, tr("Anyone nearby?", "Alguien cerca?"), "", true});
    m_tools.push_back({TOOL_HEADER, tr("LAST DEATH", "ULTIMA MUERTE"), "", false});

    const bool hasDeath = m_mod != nullptr && m_mod->lastDeath().valid;
    std::string deathValue = tr("None", "Sin registro");
    if (hasDeath)
    {
        const TourmalineSmpMod::DeathRecord &d = m_mod->lastDeath();
        char buf[64];
        std::snprintf(buf, sizeof(buf), "X:%d Y:%d Z:%d", d.x, d.y, d.z);
        deathValue = buf;
    }
    m_tools.push_back({TOOL_LAST_DEATH, tr("Share last death", "Compartir ultima muerte"),
        deathValue, hasDeath});
}

void GuiTourmalineSmp::rebuildSkinRows()
{
    m_skinRows.clear();
    const bool master = m_mod != nullptr && m_mod->skinRestorerEnabled();
    const bool prefer = m_mod != nullptr && m_mod->preferPremiumSkin();
    m_skinRows.push_back({TOOL_HEADER, "SKIN RESTORER", "", false});
    m_skinRows.push_back({TOOL_SKIN_ENABLE, tr("Enable Skin Restorer", "Activar Skin Restorer"),
        master ? tr("ON", "SI") : tr("OFF", "NO"), master});
    m_skinRows.push_back({TOOL_SKIN_PREFER, tr("Skin to wear", "Skin a usar"),
        prefer ? tr("Premium", "Premium") : tr("Heritage", "Heritage"), prefer});
    m_skinRows.push_back({TOOL_SKIN_REFRESH, tr("Refresh skins", "Actualizar skins"), "", true});
}

bool GuiTourmalineSmp::isSkinRowSelectable(const ToolRow &row) const
{
    if (row.kind == TOOL_HEADER)
        return false;
    if (!SkinRestorer::instance().platformSupported() || m_mod == nullptr)
        return false;
    if (row.kind == TOOL_SKIN_ENABLE)
        return true;
    if (row.kind == TOOL_SKIN_PREFER || row.kind == TOOL_SKIN_REFRESH)
        return m_mod->skinRestorerEnabled();
    return false;
}

int GuiTourmalineSmp::selectedSkinIndex() const
{
    if (m_skinSel < 0 || m_skinSel >= static_cast<int>(m_skinRows.size()))
        return -1;
    if (!isSkinRowSelectable(m_skinRows[static_cast<std::size_t>(m_skinSel)]))
        return -1;
    return m_skinSel;
}

void GuiTourmalineSmp::validateSkinSelection()
{
    if (selectedSkinIndex() >= 0)
        return;
    for (std::size_t i = 0; i < m_skinRows.size(); ++i)
    {
        if (isSkinRowSelectable(m_skinRows[i]))
        {
            m_skinSel = static_cast<int>(i);
            return;
        }
    }
    m_skinSel = -1;
}

std::string GuiTourmalineSmp::dimensionName(int dim) const
{
    if (dim == 0) return tr("Overworld", "Superficie");
    if (dim == -1) return "Nether";
    if (dim == 1) return tr("The End", "El End");
    return tr("Dim ", "Dim ") + std::to_string(dim);
}

std::string GuiTourmalineSmp::facingLabel(float yaw) const
{
    const double rad = static_cast<double>(yaw) * 3.14159265358979323846 / 180.0;
    const double dx = -std::sin(rad);
    const double dz = std::cos(rad);
    const double angle = std::atan2(dx, -dz);
    const double sector = std::floor((angle + 3.14159265358979323846 / 8.0) /
                                     (3.14159265358979323846 / 4.0));
    int dir = static_cast<int>(sector) % 8;
    if (dir < 0) dir += 8;
    static const char *en[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    static const char *es[] = {"N", "NE", "E", "SE", "S", "SO", "O", "NO"};
    return isSpanish() ? es[dir] : en[dir];
}

std::string GuiTourmalineSmp::weatherLabel(int weather) const
{
    if (weather == 2) return tr("Thunderstorm", "Tormenta");
    if (weather == 1) return tr("Rain", "Lluvia");
    return tr("Clear", "Despejado");
}

std::string GuiTourmalineSmp::difficultyLabel(int difficulty) const
{
    switch (difficulty)
    {
        case 0: return tr("Peaceful", "Pacifico");
        case 1: return tr("Easy", "Facil");
        case 2: return "Normal";
        default: return tr("Hard", "Dificil");
    }
}

std::string GuiTourmalineSmp::coordsPlain() const
{
    char buf[80];
    std::snprintf(buf, sizeof(buf), "X: %d, Y: %d, Z: %d",
        m_server.x, m_server.y, m_server.z);
    return buf;
}

std::string GuiTourmalineSmp::coordsWithDimension() const
{
    std::string out = coordsPlain();
    if (m_server.dim != 0)
        out += " (" + dimensionName(m_server.dim) + ")";
    return out;
}

std::string GuiTourmalineSmp::shareCoordsMessage() const
{
    if (isSpanish())
        return "Estoy en " + coordsWithDimension();
    return "I'm at " + coordsWithDimension();
}

std::string GuiTourmalineSmp::deathMessage() const
{
    if (m_mod == nullptr || !m_mod->lastDeath().valid)
        return "";
    const TourmalineSmpMod::DeathRecord &d = m_mod->lastDeath();
    char coords[96];
    std::snprintf(coords, sizeof(coords), "X: %d, Y: %d, Z: %d", d.x, d.y, d.z);
    std::string out = tr("Death point: ", "Punto de muerte: ") + std::string(coords);
    if (d.dim != 0)
        out += " (" + dimensionName(d.dim) + ")";
    return out;
}

std::string GuiTourmalineSmp::biomeLabel(const std::string &raw) const
{
    if (raw.empty())
        return "--";
    if (!isSpanish())
        return raw;
    if (raw == "Ocean") return "Oceano";
    if (raw == "Plains") return "Llanura";
    if (raw == "Desert") return "Desierto";
    if (raw == "Extreme Hills") return "Montanas";
    if (raw == "Forest") return "Bosque";
    if (raw == "Taiga") return "Taiga";
    if (raw == "Swampland") return "Pantano";
    if (raw == "River") return "Rio";
    if (raw == "Hell") return "Inframundo";
    if (raw == "Sky") return "El End";
    if (raw == "FrozenOcean") return "Oceano helado";
    if (raw == "FrozenRiver") return "Rio helado";
    if (raw == "Ice Plains") return "Llanura helada";
    if (raw == "Ice Mountains") return "Montanas heladas";
    if (raw == "MushroomIsland") return "Isla de champinones";
    if (raw == "MushroomIslandShore") return "Costa de champinones";
    if (raw == "Beach") return "Playa";
    if (raw == "DesertHills") return "Colinas del desierto";
    if (raw == "ForestHills") return "Colinas del bosque";
    if (raw == "TaigaHills") return "Colinas de taiga";
    if (raw == "Extreme Hills Edge") return "Borde de montanas";
    if (raw == "Jungle") return "Jungla";
    if (raw == "JungleHills") return "Colinas de jungla";
    return raw;
}

std::string GuiTourmalineSmp::serverHostText() const
{
    if (m_server.host.empty())
        return tr("Unknown", "Desconocido");
    return m_server.host;
}

void GuiTourmalineSmp::playSound(const char *name, float pitch)
{
    if (mc != nullptr && mc->sndManager != nullptr && name != nullptr)
        mc->sndManager->playSoundFX(name, 1.0f, pitch);
}

void GuiTourmalineSmp::openChatWith(const std::string &text)
{
    if (mc == nullptr)
        return;
    if (mc->isSplitScreenActive() && mc->isPlayerScreenActive(m_playerIndex))
        mc->closePlayerScreen(m_playerIndex);
    mc->displayGuiScreen(new GuiChat(text));
}

void GuiTourmalineSmp::shareCoords()
{
    playSound("random.click", 1.0f);
    openChatWith(shareCoordsMessage());
}

void GuiTourmalineSmp::copyServerHost()
{
#if !PLATFORM_PS2 && !PLATFORM_WII && !PLATFORM_3DS && !PLATFORM_PSP
    if (!m_server.host.empty())
    {
        GuiScreen::setClipboardString(m_server.host);
        playSound("random.click", 1.0f);
    }
#endif
}

void GuiTourmalineSmp::closeScreen()
{
    if (mc == nullptr)
        return;
    playSound("random.back", 1.0f);
    if (mc->isSplitScreenActive() && mc->isPlayerScreenActive(m_playerIndex))
    {
        mc->closePlayerScreen(m_playerIndex);
        return;
    }
    if (m_parentScreen != nullptr)
    {
        mc->displayGuiScreen(m_parentScreen);
        return;
    }
    mc->displayGuiScreen(nullptr);
    mc->setIngameFocus();
}

void GuiTourmalineSmp::setTab(int tab)
{
    if (tab < 0 || tab > 3 || tab == m_tab)
        return;
    m_tab = tab;
    playSound("random.focus", 1.0f);
}

void GuiTourmalineSmp::changeTab(int delta)
{
    setTab((m_tab + delta + 4) % 4);
}

void GuiTourmalineSmp::moveSelection(int delta)
{
    if (m_tab == 0)
    {
        if (m_players.empty())
            return;
        const int count = static_cast<int>(m_players.size());
        m_playerSel = ((m_playerSel + delta) % count + count) % count;
        playSound("random.focus", 1.0f);
    }
    else if (m_tab == 2)
    {
        if (m_tools.empty())
            return;
        int index = m_toolSel;
        const int count = static_cast<int>(m_tools.size());
        for (int step = 0; step < count; ++step)
        {
            index = ((index + delta) % count + count) % count;
            const ToolRow &row = m_tools[static_cast<std::size_t>(index)];
            if (row.kind == TOOL_HEADER)
                continue;
            if (row.kind == TOOL_LAST_DEATH && !row.enabled)
                continue;
            m_toolSel = index;
            playSound("random.focus", 1.0f);
            return;
        }
    }
    else if (m_tab == 3)
    {
        if (m_skinRows.empty())
            return;
        int index = m_skinSel;
        const int count = static_cast<int>(m_skinRows.size());
        for (int step = 0; step < count; ++step)
        {
            index = ((index + delta) % count + count) % count;
            if (!isSkinRowSelectable(m_skinRows[static_cast<std::size_t>(index)]))
                continue;
            m_skinSel = index;
            playSound("random.focus", 1.0f);
            return;
        }
    }
}

void GuiTourmalineSmp::primaryAction()
{
    if (mc == nullptr || m_mod == nullptr)
        return;
    if (m_tab == 0)
    {
        const int index = selectedPlayerIndex();
        if (index < 0)
            return;
        const PlayerRow &row = m_players[static_cast<std::size_t>(index)];
        if (row.self)
        {
            shareCoords();
            return;
        }
        playSound("random.click", 1.0f);
        openChatWith("/msg " + row.name + " ");
        return;
    }
    if (m_tab == 1)
    {
        shareCoords();
        return;
    }
    if (m_tab == 3)
    {
        const int skinIndex = selectedSkinIndex();
        if (skinIndex < 0)
            return;
        const ToolKind kind = m_skinRows[static_cast<std::size_t>(skinIndex)].kind;
        if (kind == TOOL_SKIN_ENABLE)
        {
            playSound("random.click", 1.0f);
            m_mod->setSkinRestorerEnabled(!m_mod->skinRestorerEnabled());
            rebuildSkinRows();
            validateSkinSelection();
        }
        else if (kind == TOOL_SKIN_PREFER)
        {
            if (!m_mod->skinRestorerEnabled())
                return;
            playSound("random.click", 1.0f);
            m_mod->setPreferPremiumSkin(!m_mod->preferPremiumSkin());
            rebuildSkinRows();
            validateSkinSelection();
        }
        else if (kind == TOOL_SKIN_REFRESH)
        {
            if (!m_mod->skinRestorerEnabled())
                return;
            playSound("random.click", 1.0f);
            SkinRestorer::instance().requestRefresh();
        }
        return;
    }
    const int index = selectedToolIndex();
    if (index < 0)
        return;
    const ToolRow &row = m_tools[static_cast<std::size_t>(index)];
    switch (row.kind)
    {
        case TOOL_TOGGLE_ALERTS:
            m_mod->setAlertsEnabled(!m_mod->alertsEnabled());
            playSound("random.click", 1.0f);
            rebuildTools();
            break;
        case TOOL_QUICK_COORDS:
            shareCoords();
            break;
        case TOOL_QUICK_ON_WAY:
            playSound("random.click", 1.0f);
            openChatWith(tr("On my way", "Voy en camino"));
            break;
        case TOOL_QUICK_HELP:
            playSound("random.click", 1.0f);
            openChatWith(tr("I need help at ", "Necesito ayuda en ") + coordsWithDimension());
            break;
        case TOOL_QUICK_NEARBY:
            playSound("random.click", 1.0f);
            openChatWith(tr("Is anyone near ", "Alguien cerca de ") + coordsWithDimension() + "?");
            break;
        case TOOL_LAST_DEATH:
            if (row.enabled)
            {
                playSound("random.click", 1.0f);
                openChatWith(deathMessage());
            }
            break;
        default:
            break;
    }
}

void GuiTourmalineSmp::secondaryAction()
{
    if (mc == nullptr)
        return;
    if (m_tab == 0)
    {
        const int index = selectedPlayerIndex();
        if (index < 0)
            return;
        const PlayerRow &row = m_players[static_cast<std::size_t>(index)];
        if (row.self)
            return;
        playSound("random.click", 1.0f);
        openChatWith("@" + row.name + " ");
    }
    else if (m_tab == 1)
    {
        copyServerHost();
    }
}

GuiTourmalineSmp::Layout GuiTourmalineSmp::computeLayout() const
{
    Layout l;
    const bool split = mc != nullptr && mc->isSplitScreenActive();
    l.hintY = legacyHintRowY(height, split);
    l.wide = width >= 380;
    l.panelX = l.wide ? 4 : 8;
    l.panelW = width - l.panelX * 2;
    if (l.panelW < 200)
    {
        l.panelX = 0;
        l.panelW = width;
    }
    l.panelY = 4;
    int bottom = l.hintY - 4;
    if (bottom < l.panelY + 110)
        bottom = height - 4;
    l.panelH = std::max<int_t>(104, bottom - l.panelY);
    l.iconX = l.panelX + 7;
    l.iconY = l.panelY + 5;
    l.titleX = l.iconX + 19;
    l.titleY = l.panelY + 8;
    l.tabY = l.panelY + 22;
    l.tabH = 14;
    l.contentX = l.panelX + 6;
    l.contentY = l.tabY + l.tabH + 4;
    l.contentW = l.panelW - 12;
    const int bottomEdge = l.panelY + l.panelH - 5;
    l.contentH = std::max<int_t>(60, bottomEdge - l.contentY);

    const int gap = 2;
    const int avail = std::max<int_t>(30, l.contentW - gap * 3);
    const int baseW = avail / 4;
    const int rem = avail - baseW * 4;
    int x = l.contentX;
    for (int i = 0; i < 4; ++i)
    {
        l.tabX[i] = x;
        l.tabW[i] = baseW + (i == 3 ? rem : 0);
        x += l.tabW[i] + gap;
    }

    const int pad = l.wide ? 3 : 2;
    if (l.wide)
    {
        l.listX = l.contentX + pad;
        l.listY = l.contentY + pad;
        l.listH = l.contentH - pad * 2;
        l.listW = (l.contentW - pad * 2) * 53 / 100;
        l.rowPitch = 18;
        l.rowH = 16;
        l.detailX = l.listX + l.listW + 5;
        l.detailY = l.listY;
        l.detailW = l.contentW - pad * 2 - l.listW - 5;
        l.detailH = l.listH;
    }
    else
    {
        l.detailH = 38;
        l.listX = l.contentX + pad;
        l.listY = l.contentY + pad;
        l.listW = l.contentW - pad * 2;
        l.listH = std::max<int_t>(l.rowPitch, l.contentH - pad * 2 - l.detailH - 2);
        l.rowPitch = 17;
        l.rowH = 15;
        l.detailX = l.listX;
        l.detailY = l.listY + l.listH + 2;
        l.detailW = l.listW;
    }
    l.visibleRows = std::max<int_t>(1, (l.listH - 2) / l.rowPitch);
    return l;
}

void GuiTourmalineSmp::drawPanelFrame(const Layout &layout) const
{
    drawLegacyPanelFrame(layout.panelX, layout.panelY, layout.panelW, layout.panelH);
}

void GuiTourmalineSmp::drawTabs(const Layout &layout, int_t mouseX, int_t mouseY)
{
    const char *names[4] = {
        isSpanish() ? "Jugadores" : "Players",
        isSpanish() ? "Servidor" : "Server",
        isSpanish() ? "Utilidades" : "Tools",
        "Skins"
    };
    for (int i = 0; i < 4; ++i)
    {
        const int_t x = layout.tabX[i];
        const int_t y = layout.tabY;
        const int_t w = layout.tabW[i];
        const int_t h = layout.tabH;
        const bool selected = (i == m_tab);
        const bool hovered = pointInRect(mouseX, mouseY, x, y, w, h);
        if (selected)
        {
            drawGradientRect(x, y, x + w, y + h, COL_SELECTED_TOP, COL_SELECTED_BOTTOM);
            Gui::drawRect(x, y, x + w, y + 1, 0xffc8d5ea);
            Gui::drawRect(x, y, x + 1, y + h, 0xffb0c0dc);
            Gui::drawRect(x, y + h - 1, x + w, y + h, 0xff2e3b52);
            Gui::drawRect(x + w - 1, y, x + w, y + h, 0xff2e3b52);
        }
        else
        {
            drawGradientRect(x, y, x + w, y + h,
                hovered ? 0xffd1d1d1 : 0xffb9b9b9,
                hovered ? 0xffb3b3b3 : 0xff989898);
            Gui::drawRect(x, y, x + w, y + 1, 0xffe4e4e4);
            Gui::drawRect(x, y, x + 1, y + h, 0xffdcdcdc);
            Gui::drawRect(x, y + h - 1, x + w, y + h, 0xff6e6e6e);
            Gui::drawRect(x + w - 1, y, x + w, y + h, 0xff6e6e6e);
        }
        const std::string label = names[i];
        const int_t tx = x + (w - fontRenderer->getStringWidth(label)) / 2;
        const int_t ty = y + (h - 8) / 2;
        if (selected)
            fontRenderer->drawStringWithShadow(label, tx, ty, 0xffffff9c);
        else
            drawEmbossed(fontRenderer, label, tx, ty, COL_PANEL_TEXT);
    }
}

void GuiTourmalineSmp::drawPlayersPage(const Layout &layout, int_t mouseX, int_t mouseY)
{
    const int sel = selectedPlayerIndex();
    const int_t rowW = std::max<int_t>(1, layout.listW - (m_players.size() > static_cast<std::size_t>(layout.visibleRows) ? 6 : 0));

    if (m_players.empty())
    {
        const std::string l1 = tr("No player list available.", "Lista de jugadores no disponible.");
        const std::string l2 = tr("This server does not publish player names.", "Este servidor no publica los nombres.");
        const int_t cy = layout.listY + std::max<int_t>(12, layout.listH / 2 - 8);
        drawCenteredString(fontRenderer, fontRenderer->trimStringToWidth(l1, layout.listW - 8),
            layout.listX + layout.listW / 2, cy, COL_TEXT);
        drawCenteredString(fontRenderer, fontRenderer->trimStringToWidth(l2, layout.listW - 8),
            layout.listX + layout.listW / 2, cy + 11, COL_TEXT_MUTED);
    }
    else
    {
        clampPlayerSelection();
        // Re-clamp against this layout's visible row count (keeps the selected
        // row visible if the layout changed after a resize).
        const int visible = layout.visibleRows;
        if (m_playerSel < m_playerScroll)
            m_playerScroll = m_playerSel;
        if (m_playerSel >= m_playerScroll + visible)
            m_playerScroll = m_playerSel - visible + 1;
        const int maxScroll = std::max(0, static_cast<int>(m_players.size()) - visible);
        if (m_playerScroll < 0) m_playerScroll = 0;
        if (m_playerScroll > maxScroll) m_playerScroll = maxScroll;

        for (int slot = 0; slot < visible; ++slot)
        {
            const int index = m_playerScroll + slot;
            if (index < 0 || index >= static_cast<int>(m_players.size()))
                break;
            const PlayerRow &row = m_players[static_cast<std::size_t>(index)];
            const int_t rx = layout.listX;
            const int_t ry = layout.listY + slot * layout.rowPitch;
            const bool selected = (index == m_playerSel);
            if (selected)
            {
                drawGradientRect(rx, ry, rx + rowW, ry + layout.rowH, COL_SELECTED_TOP, COL_SELECTED_BOTTOM);
                Gui::drawRect(rx, ry, rx + rowW, ry + 1, 0xffc8d5ea);
                Gui::drawRect(rx, ry, rx + 1, ry + layout.rowH, 0xffb0c0dc);
                Gui::drawRect(rx, ry + layout.rowH - 1, rx + rowW, ry + layout.rowH, 0xff2e3b52);
                Gui::drawRect(rx + rowW - 1, ry, rx + rowW, ry + layout.rowH, 0xff2e3b52);
                Gui::drawRect(rx + 1, ry + 1, rx + 3, ry + layout.rowH - 1, COL_ACCENT);
            }
            else
            {
                Gui::drawRect(rx, ry, rx + rowW, ry + layout.rowH, 0xff11161c);
                Gui::drawRect(rx + 1, ry + 1, rx + rowW - 1, ry + layout.rowH - 1, COL_ROW_DARK);
                Gui::drawRect(rx + 1, ry + 1, rx + rowW - 1, ry + 2, COL_ROW_EDGE);
                Gui::drawRect(rx + 1, ry + layout.rowH - 2, rx + rowW - 1, ry + layout.rowH - 1, 0xff171c23);
            }

            const int_t gemSize = layout.rowH >= 16 ? 10 : 9;
            drawGem(rx + 5, ry + (layout.rowH - gemSize) / 2, gemSize, row.name, row.self);

            const int_t pingRight = rx + rowW - 4;
            const int_t pingLeft = drawPingBars(pingRight, ry + (layout.rowH - 8) / 2, row.ping);
            const int_t nameX = rx + 5 + gemSize + 4;
            const int_t maxNameW = std::max<int_t>(8, pingLeft - nameX - 18);
            std::string shownName = fitText(row.name, maxNameW);
            fontRenderer->drawString(shownName, nameX, ry + (layout.rowH - 8) / 2,
                selected ? COL_SELECTED : COL_TEXT);
            if (row.self)
            {
                const int_t nameRight = nameX + fontRenderer->getStringWidth(shownName) + 4;
                if (nameRight < pingLeft - 10)
                    fontRenderer->drawString(isSpanish() ? "(Tu)" : "(You)", nameRight,
                        ry + (layout.rowH - 8) / 2, COL_ACCENT);
            }
            if (selected && layout.rowH >= 16)
            {
                // keep the selection highlight readable without extra chrome
            }
        }

        if (static_cast<int>(m_players.size()) > visible)
        {
            const int_t trackX = layout.listX + layout.listW - 4;
            const int_t trackY = layout.listY;
            const int_t trackH = std::max<int_t>(1, visible * layout.rowPitch - 2);
            Gui::drawRect(trackX, trackY, trackX + 3, trackY + trackH, 0xff11151b);
            Gui::drawRect(trackX + 1, trackY + 1, trackX + 2, trackY + trackH - 1, 0xff3f4b5b);
            const int_t total = static_cast<int>(m_players.size());
            const int_t thumbH = std::max<int_t>(8, (trackH * visible) / total);
            const int_t maxScroll = std::max(1, total - visible);
            const int_t thumbY = trackY + ((trackH - thumbH) * m_playerScroll) / maxScroll;
            Gui::drawRect(trackX, thumbY, trackX + 3, thumbY + thumbH, 0xff7fcfc6);
        }

        if (sel >= 0 && sel < static_cast<int>(m_players.size()))
        {
            const PlayerRow &row = m_players[static_cast<std::size_t>(sel)];
            m_layout.playerActionCount = 0;

            if (layout.wide)
            {
                Gui::drawRect(layout.detailX, layout.detailY,
                    layout.detailX + layout.detailW, layout.detailY + layout.detailH, 0xff0f1318);
                Gui::drawRect(layout.detailX + 1, layout.detailY + 1,
                    layout.detailX + layout.detailW - 1, layout.detailY + layout.detailH - 1,
                    0xff1a2029);
                Gui::drawRect(layout.detailX + 1, layout.detailY + 1,
                    layout.detailX + layout.detailW - 1, layout.detailY + 2, COL_CARD_HI);
                Gui::drawRect(layout.detailX + 1, layout.detailY + 1,
                    layout.detailX + 2, layout.detailY + layout.detailH - 1, COL_CARD_LINE);

                const int_t px = layout.detailX + 7;
                const int_t py = layout.detailY + 7;
                drawGem(px, py, 22, row.name, row.self);
                const int_t tx = px + 28;
                const int_t maxNameW = std::max<int_t>(12, layout.detailX + layout.detailW - 7 - tx);
                fontRenderer->drawStringWithShadow(fitText(row.name, maxNameW), tx, py + 1, COL_SELECTED);
                const std::string status = row.self ? tr("You", "Tu")
                                                    : tr("Connected", "Conectado");
                fontRenderer->drawStringWithShadow(status, tx, py + 12,
                    row.self ? COL_ACCENT : COL_GREEN);

                const int_t sepY = layout.detailY + 35;
                Gui::drawRect(px, sepY, layout.detailX + layout.detailW - 7, sepY + 1, 0xff374252);

                int_t infoY = sepY + 6;
                const int_t labelX = px;
                const int_t valueRight = layout.detailX + layout.detailW - 7;
                const auto drawInfo = [&](const std::string &label, const std::string &value, int_t color)
                {
                    fontRenderer->drawStringWithShadow(label, labelX, infoY, COL_TEXT_DIM);
                    const int_t maxW = std::max<int_t>(8, valueRight - labelX - 44);
                    fontRenderer->drawStringWithShadow(fitText(value, maxW),
                        valueRight - fontRenderer->getStringWidth(fitText(value, maxW)), infoY, color);
                    infoY += 11;
                };

                drawInfo(tr("Ping", "Ping"),
                    row.ping > 0 ? (std::to_string(row.ping) + " ms") : "--",
                    pingColor(row.ping));
                if (row.self)
                {
                    drawInfo(tr("Location", "Ubicacion"), coordsPlain(), COL_TEXT);
                }
                else if (row.near)
                {
                    static const char *dirEn[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
                    static const char *dirEs[] = {"N", "NE", "E", "SE", "S", "SO", "O", "NO"};
                    const char *dir = isSpanish() ? dirEs[row.dir] : dirEn[row.dir];
                    char distBuf[64];
                    std::snprintf(distBuf, sizeof(distBuf),
                        isSpanish() ? "A %dm al %s" : "%dm %s", row.distance, dir);
                    drawInfo(tr("Range", "Distancia"), distBuf, COL_ACCENT);
                }
                else
                {
                    drawInfo(tr("Range", "Distancia"),
                        tr("Out of range", "Fuera de rango"), COL_TEXT_MUTED);
                }
                drawInfo(tr("Dimension", "Dimension"), dimensionName(m_server.dim), COL_TEXT);

                const int_t btnH = 16;
                const int_t btnGap = 3;
                const int_t btnMargin = 6;
                const int count = row.self ? 1 : 2;
                int_t by = layout.detailY + layout.detailH - btnMargin - count * btnH - (count - 1) * btnGap;
                m_layout.playerActionCount = count;
                const int_t bx = layout.detailX + btnMargin;
                const int_t bw = layout.detailW - btnMargin * 2;
                for (int i = 0; i < count; ++i)
                {
                    const bool primary = (i == 0);
                    const std::string label = primary
                        ? (row.self ? tr("Share location", "Compartir ubicacion") : tr("Whisper", "Susurrar"))
                        : tr("Mention", "Mencionar");
                    const std::string key = primary ? primaryKeyLabel() : secondaryKeyLabel();
                    const bool hovered = pointInRect(mouseX, mouseY, bx, by, bw, btnH);
                    drawActionButton(fontRenderer, bx, by, bw, btnH, label, key, hovered, false);
                    m_layout.playerActionX[i] = bx;
                    m_layout.playerActionY[i] = by;
                    m_layout.playerActionW[i] = bw;
                    m_layout.playerActionH[i] = btnH;
                    by += btnH + btnGap;
                }
            }
            else
            {
                const int_t dx = layout.detailX;
                const int_t dy = layout.detailY;
                const int_t dw = layout.detailW;
                const int_t dh = layout.detailH;
                Gui::drawRect(dx, dy, dx + dw, dy + dh, 0xff11161c);
                Gui::drawRect(dx + 1, dy + 1, dx + dw - 1, dy + dh - 1, 0xff1b212a);
                Gui::drawRect(dx + 1, dy + 1, dx + dw - 1, dy + 2, COL_CARD_HI);
                Gui::drawRect(dx + 1, dy + 1, dx + 2, dy + dh - 1, COL_CARD_LINE);

                drawGem(dx + 4, dy + 4, 9, row.name, row.self);
                const int_t pingRight = dx + dw - 4;
                const int_t pingLeft = drawPingBars(pingRight, dy + 4, row.ping);
                const std::string pingText = row.ping > 0 ? (std::to_string(row.ping) + " ms") : "--";
                const int_t pingTextW = fontRenderer->getStringWidth(pingText);
                const int_t pingTextX = pingLeft - pingTextW - 4;
                if (pingTextX > dx + 60)
                    fontRenderer->drawString(pingText, pingTextX, dy + 4, pingColor(row.ping));
                const int_t nameX = dx + 16;
                const int_t nameMax = std::max<int_t>(8, pingTextX - nameX - 4);
                const std::string shown = fitText(row.name, nameMax);
                fontRenderer->drawString(shown, nameX, dy + 4, COL_SELECTED);
                if (row.self)
                {
                    const int_t nx = nameX + fontRenderer->getStringWidth(shown) + 4;
                    if (nx + 24 < pingTextX)
                        fontRenderer->drawString(isSpanish() ? "(Tu)" : "(You)", nx, dy + 4, COL_ACCENT);
                }

                std::string second;
                int_t secondColor = COL_TEXT_MUTED;
                if (row.self)
                {
                    second = tr("Connected to this server", "Conectado a este servidor");
                    secondColor = COL_ACCENT_DIM;
                }
                else if (row.near)
                {
                    static const char *dirEn[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
                    static const char *dirEs[] = {"N", "NE", "E", "SE", "S", "SO", "O", "NO"};
                    const char *dir = isSpanish() ? dirEs[row.dir] : dirEn[row.dir];
                    char buf[64];
                    std::snprintf(buf, sizeof(buf),
                        isSpanish() ? "Cerca: %dm al %s" : "Nearby: %dm %s", row.distance, dir);
                    second = buf;
                    secondColor = COL_ACCENT;
                }
                else
                {
                    second = tr("Out of render range", "Fuera de rango de render");
                }
                fontRenderer->drawString(fitText(second, dw - 8), dx + 4, dy + 14, secondColor);

                const int_t chipY = dy + 24;
                const int_t chipH = 11;
                if (row.self)
                {
                    const int_t bx = dx + 4;
                    const int_t bw = dw - 8;
                    const bool hovered = pointInRect(mouseX, mouseY, bx, chipY, bw, chipH);
                    drawActionButton(fontRenderer, bx, chipY, bw, chipH,
                        tr("Share location", "Compartir ubicacion"), std::string(), hovered, false);
                    m_layout.playerActionCount = 1;
                    m_layout.playerActionX[0] = bx;
                    m_layout.playerActionY[0] = chipY;
                    m_layout.playerActionW[0] = bw;
                    m_layout.playerActionH[0] = chipH;
                }
                else
                {
                    const int_t gap = 4;
                    const int_t bw = (dw - 8 - gap) / 2;
                    const int_t bx0 = dx + 4;
                    const int_t bx1 = bx0 + bw + gap;
                    const bool h0 = pointInRect(mouseX, mouseY, bx0, chipY, bw, chipH);
                    const bool h1 = pointInRect(mouseX, mouseY, bx1, chipY, bw, chipH);
                    drawActionButton(fontRenderer, bx0, chipY, bw, chipH,
                        tr("Whisper", "Susurrar"), std::string(), h0, false);
                    drawActionButton(fontRenderer, bx1, chipY, bw, chipH,
                        tr("Mention", "Mencionar"), std::string(), h1, false);
                    m_layout.playerActionCount = 2;
                    m_layout.playerActionX[0] = bx0;
                    m_layout.playerActionY[0] = chipY;
                    m_layout.playerActionW[0] = bw;
                    m_layout.playerActionH[0] = chipH;
                    m_layout.playerActionX[1] = bx1;
                    m_layout.playerActionY[1] = chipY;
                    m_layout.playerActionW[1] = bw;
                    m_layout.playerActionH[1] = chipH;
                }
            }
        }
    }
}

void GuiTourmalineSmp::drawServerPage(const Layout &layout, int_t mouseX, int_t mouseY)
{
    m_layout.serverActionW = 0;

    std::string onlineText = "?";
    if (m_server.listAvailable)
        onlineText = std::to_string(m_server.online);
    if (m_server.maxPlayers > 0)
        onlineText += " / " + std::to_string(m_server.maxPlayers);
    else if (!m_server.listAvailable)
        onlineText = "?";

    char timeBuf[64];
    std::snprintf(timeBuf, sizeof(timeBuf),
        isSpanish() ? "Dia %d, %02d:%02d" : "Day %d, %02d:%02d",
        m_server.day, m_server.hour, m_server.minute);

    std::string serverLabels[3] = {
        tr("Address", "Direccion"), tr("Players", "Jugadores"), tr("Session", "Sesion")
    };
    std::string serverValues[3] = {
        serverHostText(), onlineText, formatDuration(m_server.sessionMs)
    };
    std::string positionLabels[4] = {
        tr("Coordinates", "Coordenadas"), tr("Dimension", "Dimension"),
        tr("Facing", "Mirando"), tr("Biome", "Bioma")
    };
    std::string positionValues[4] = {
        coordsPlain(), dimensionName(m_server.dim), facingLabel(m_server.yaw),
        biomeLabel(m_server.biome)
    };
    std::string worldLabels[3] = {
        tr("Time", "Dia y hora"), tr("Weather", "Clima"), tr("Difficulty", "Dificultad")
    };
    std::string worldValues[3] = {
        timeBuf, weatherLabel(m_server.weather), difficultyLabel(m_server.difficulty)
    };

    const auto drawInfoCard = [&](int_t x, int_t y, int_t w, int_t h, const std::string &title,
                                  const std::string *labels, const std::string *values, int rowCount, int forcedPitch)
    {
        Gui::drawRect(x, y, x + w, y + h, 0xff11151a);
        Gui::drawRect(x + 1, y + 1, x + w - 1, y + h - 1, 0xff1a2029);
        Gui::drawRect(x + 1, y + 1, x + w - 1, y + 2, COL_CARD_HI);
        Gui::drawRect(x + 1, y + 1, x + 2, y + h - 1, COL_CARD_LINE);
        Gui::drawRect(x + 1, y + h - 2, x + w - 1, y + h - 1, 0xff0d1014);
        Gui::drawRect(x + 4, y + 3, x + 6, y + 10, COL_ACCENT);
        fontRenderer->drawStringWithShadow(fitText(title, w - 14), x + 9, y + 2, 0xff8ff1e6);
        Gui::drawRect(x + 4, y + 11, x + w - 4, y + 12, 0xff2a3442);

        const int_t availH = h - 15;
        int_t pitch = forcedPitch > 0 ? forcedPitch : std::max<int_t>(8, std::min<int_t>(12, availH / std::max(1, rowCount)));
        if (forcedPitch <= 0 && rowCount > 0)
        {
            while (pitch > 8 && pitch * rowCount > availH)
                --pitch;
        }
        int_t firstY = y + 13;
        if (rowCount > 0)
        {
            const int_t used = pitch * rowCount;
            if (availH > used)
                firstY += (availH - used) / 2;
        }
        for (int i = 0; i < rowCount; ++i)
        {
            const int_t ry = firstY + i * pitch;
            fontRenderer->drawString(labels[i], x + 5, ry, COL_TEXT_DIM);
            const int_t valMax = std::max<int_t>(8, w - 10 - fontRenderer->getStringWidth(labels[i]) - 6);
            const std::string val = fitText(values[i], valMax);
            fontRenderer->drawString(val, x + w - 5 - fontRenderer->getStringWidth(val), ry, COL_TEXT);
        }
    };

    if (layout.wide)
    {
        const int_t innerX = layout.contentX + 4;
        const int_t innerY = layout.contentY + 4;
        const int_t innerW = layout.contentW - 8;
        const int_t innerH = layout.contentH - 8;
        const int_t gap = 6;
        const int_t leftW = (innerW - gap) * 47 / 100;
        const int_t rightW = innerW - gap - leftW;
        const int_t rightX = innerX + leftW + gap;
        const int_t leftH1 = (innerH - gap) / 2;
        const int_t leftH2 = innerH - gap - leftH1;
        const int_t rightH1 = std::min<int_t>(innerH - gap - 44, 72);
        const int_t rightH2 = innerH - gap - rightH1;

        drawInfoCard(innerX, innerY, leftW, leftH1, tr("SERVER", "SERVIDOR"),
            serverLabels, serverValues, 3, 11);
        drawInfoCard(innerX, innerY + leftH1 + gap, leftW, leftH2, tr("WORLD", "MUNDO"),
            worldLabels, worldValues, 3, 11);
        drawInfoCard(rightX, innerY, rightW, rightH1, tr("YOUR POSITION", "TU POSICION"),
            positionLabels, positionValues, 4, 10);

        const int_t actY = innerY + rightH1 + gap;
        Gui::drawRect(rightX, actY, rightX + rightW, actY + rightH2, 0xff11151a);
        Gui::drawRect(rightX + 1, actY + 1, rightX + rightW - 1, actY + rightH2 - 1, 0xff1a2029);
        Gui::drawRect(rightX + 1, actY + 1, rightX + rightW - 1, actY + 2, COL_CARD_HI);
        Gui::drawRect(rightX + 4, actY + 4, rightX + 6, actY + 11, COL_ACCENT);
        fontRenderer->drawStringWithShadow(tr("ACTIONS", "ACCIONES"), rightX + 9, actY + 3, 0xff8ff1e6);
        Gui::drawRect(rightX + 4, actY + 12, rightX + rightW - 4, actY + 13, 0xff2a3442);
        const std::string desc = tr("Send your position to chat, ready to edit.",
            "Comparte tu posicion en el chat, lista para editar.");
        fontRenderer->drawString(fitText(desc, rightW - 12), rightX + 6, actY + 17, COL_TEXT_DIM);
        const int_t bw = rightW - 14;
        const int_t bh = 17;
        const int_t bx = rightX + 7;
        const int_t by = actY + rightH2 - 8 - bh;
        const bool hovered = pointInRect(mouseX, mouseY, bx, by, bw, bh);
        drawActionButton(fontRenderer, bx, by, bw, bh, tr("Share coordinates", "Compartir coordenadas"),
            primaryKeyLabel(), hovered, false);
        m_layout.serverActionX = bx;
        m_layout.serverActionY = by;
        m_layout.serverActionW = bw;
        m_layout.serverActionH = bh;
    }
    else
    {
        const int_t innerX = layout.contentX + 3;
        const int_t innerW = layout.contentW - 6;
        const int_t top = layout.contentY + 2;
        const int_t bottom = layout.contentY + layout.contentH - 2;
        const int_t actionH = 14;
        const int_t actionY = bottom - actionH;
        const int_t cardW = innerW;
        const int_t cardH3 = 40;
        const int_t cardH4 = 48;
        int_t y = top;
        drawInfoCard(innerX, y, cardW, cardH3, tr("SERVER", "SERVIDOR"),
            serverLabels, serverValues, 3, 8);
        y += cardH3 + 1;
        drawInfoCard(innerX, y, cardW, cardH4, tr("YOUR POSITION", "TU POSICION"),
            positionLabels, positionValues, 4, 8);
        y += cardH4 + 1;
        drawInfoCard(innerX, y, cardW, cardH3, tr("WORLD", "MUNDO"),
            worldLabels, worldValues, 3, 8);

        const int_t bx = innerX;
        const int_t bw = innerW;
        const bool hovered = pointInRect(mouseX, mouseY, bx, actionY, bw, actionH);
        drawActionButton(fontRenderer, bx, actionY, bw, actionH,
            tr("Share coordinates", "Compartir coordenadas"), primaryKeyLabel(), hovered, false);
        m_layout.serverActionX = bx;
        m_layout.serverActionY = actionY;
        m_layout.serverActionW = bw;
        m_layout.serverActionH = actionH;
    }
}

void GuiTourmalineSmp::drawToolsPage(const Layout &layout, int_t mouseX, int_t mouseY)
{
    if (m_tools.empty())
        return;

    int headerCount = 0;
    int itemCount = 0;
    for (const ToolRow &row : m_tools)
    {
        if (row.kind == TOOL_HEADER) ++headerCount;
        else ++itemCount;
    }
    const int_t top = layout.contentY + 3;
    const int_t avail = layout.contentH - 6;
    int_t itemH = layout.wide ? 20 : 16;
    int_t headerH = layout.wide ? 12 : 10;
    int totalH = static_cast<int>(headerCount * headerH + itemCount * itemH);
    while (totalH > avail && (itemH > 12 || headerH > 8))
    {
        if (itemH > 12) --itemH;
        if (headerH > 8) --headerH;
        totalH = static_cast<int>(headerCount * headerH + itemCount * itemH);
    }
    int_t y = top + std::max<int_t>(0, (avail - totalH) / 2);
    const int_t x = layout.contentX + 3;
    const int_t w = layout.contentW - 6;

    for (std::size_t i = 0; i < m_tools.size(); ++i)
    {
        const ToolRow &row = m_tools[i];
        if (row.kind == TOOL_HEADER)
        {
            m_layout.toolRowY[i] = y;
            m_layout.toolRowH[i] = headerH;
            const int_t barY = y + (headerH - 7) / 2;
            Gui::drawRect(x + 4, barY, x + 6, barY + 7, COL_ACCENT_DIM);
            const int_t ty = y + (headerH - 8) / 2;
            fontRenderer->drawString(row.label, x + 10, ty, 0xff7cd9d0);
            const int_t lineX = x + 10 + fontRenderer->getStringWidth(row.label) + 5;
            if (lineX < x + w - 2)
                Gui::drawRect(lineX, ty + 4, x + w - 2, ty + 5, 0xff2a3442);
            y += headerH;
            continue;
        }

        m_layout.toolRowY[i] = y;
        m_layout.toolRowH[i] = itemH;
        const bool selectable = !(row.kind == TOOL_LAST_DEATH && !row.enabled);
        const bool selected = (static_cast<int>(i) == m_toolSel) && selectable;
        const bool hovered = selectable && pointInRect(mouseX, mouseY, x, y, w, itemH);
        if (selected)
        {
            drawGradientRect(x, y, x + w, y + itemH, COL_SELECTED_TOP, COL_SELECTED_BOTTOM);
            Gui::drawRect(x, y, x + w, y + 1, 0xffc8d5ea);
            Gui::drawRect(x, y, x + 1, y + itemH, 0xffb0c0dc);
            Gui::drawRect(x, y + itemH - 1, x + w, y + itemH, 0xff2e3b52);
            Gui::drawRect(x + w - 1, y, x + w, y + itemH, 0xff2e3b52);
            Gui::drawRect(x + 1, y + 1, x + 3, y + itemH - 1, COL_ACCENT);
        }
        else
        {
            Gui::drawRect(x, y, x + w, y + itemH, hovered ? 0xff27323e : 0xff1b2129);
            Gui::drawRect(x + 1, y + 1, x + w - 1, y + 2, hovered ? 0xff3a4a5b : 0xff29323e);
            Gui::drawRect(x + 1, y + itemH - 2, x + w - 1, y + itemH - 1, 0xff11151a);
        }

        const int_t textY = y + (itemH - 8) / 2;
        const int_t textColor = !selectable ? COL_TEXT_MUTED : (selected ? COL_SELECTED : COL_TEXT);
        if (row.kind == TOOL_TOGGLE_ALERTS)
        {
            const int_t boxSize = 12;
            drawLegacyCheckbox(mc, x + 8, y + (itemH - boxSize) / 2, row.enabled, selected);
            const int_t labelX = x + 26;
            fontRenderer->drawString(fitText(row.label, w - 26 - 42), labelX, textY, textColor);
            const std::string status = row.enabled ? tr("ON", "SI") : tr("OFF", "NO");
            fontRenderer->drawString(status, x + w - 6 - fontRenderer->getStringWidth(status), textY,
                row.enabled ? COL_ACCENT : COL_TEXT_MUTED);
        }
        else
        {
            const int_t gemSize = 8;
            drawGem(x + 8, y + (itemH - gemSize) / 2, gemSize, row.label, false);
            const int_t labelX = x + 21;
            const bool showValue = row.kind == TOOL_LAST_DEATH;
            const int_t rightW = showValue ? std::min<int_t>(w / 2 - 6, fontRenderer->getStringWidth(row.value) + 4) : 10;
            fontRenderer->drawString(fitText(row.label, w - 21 - rightW - 8), labelX, textY, textColor);
            if (showValue)
            {
                const int_t valueColor = row.enabled ? (selected ? COL_TEXT : COL_TEXT_DIM) : COL_TEXT_MUTED;
                fontRenderer->drawString(fitText(row.value, w / 2 - 4),
                    x + w - 6 - fontRenderer->getStringWidth(fitText(row.value, w / 2 - 4)),
                    textY, valueColor);
            }
            else if (selectable)
            {
                fontRenderer->drawString(">", x + w - 10, textY, selected ? COL_ACCENT : COL_ACCENT_DIM);
            }
        }
        y += itemH;
    }
}

void GuiTourmalineSmp::drawSkinPage(const Layout &layout, int_t mouseX, int_t mouseY)
{
    if (m_skinRows.empty())
        return;
    const bool supported = SkinRestorer::instance().platformSupported();
    const bool master = m_mod != nullptr && m_mod->skinRestorerEnabled();
    const int_t x = layout.contentX + 3;
    const int_t w = layout.contentW - 6;
    const int_t top = layout.contentY + 3;
    const int_t headerH = layout.wide ? 12 : 10;
    const int_t itemH = layout.wide ? 20 : 16;
    int_t y = top;

    for (std::size_t i = 0; i < m_skinRows.size(); ++i)
    {
        const ToolRow &row = m_skinRows[i];
        if (row.kind == TOOL_HEADER)
        {
            m_layout.toolRowY[i] = y;
            m_layout.toolRowH[i] = headerH;
            const int_t barY = y + (headerH - 7) / 2;
            Gui::drawRect(x + 4, barY, x + 6, barY + 7, COL_ACCENT_DIM);
            const int_t ty = y + (headerH - 8) / 2;
            fontRenderer->drawString(row.label, x + 10, ty, 0xff7cd9d0);
            const int_t lineX = x + 10 + fontRenderer->getStringWidth(row.label) + 5;
            if (lineX < x + w - 2)
                Gui::drawRect(lineX, ty + 4, x + w - 2, ty + 5, 0xff2a3442);
            y += headerH;
            continue;
        }

        m_layout.toolRowY[i] = y;
        m_layout.toolRowH[i] = itemH;
        const bool selectable = isSkinRowSelectable(row);
        const bool selected = (static_cast<int>(i) == m_skinSel) && selectable;
        const bool hovered = selectable && pointInRect(mouseX, mouseY, x, y, w, itemH);
        if (selected)
        {
            drawGradientRect(x, y, x + w, y + itemH, COL_SELECTED_TOP, COL_SELECTED_BOTTOM);
            Gui::drawRect(x, y, x + w, y + 1, 0xffc8d5ea);
            Gui::drawRect(x, y, x + 1, y + itemH, 0xffb0c0dc);
            Gui::drawRect(x, y + itemH - 1, x + w, y + itemH, 0xff2e3b52);
            Gui::drawRect(x + w - 1, y, x + w, y + itemH, 0xff2e3b52);
            Gui::drawRect(x + 1, y + 1, x + 3, y + itemH - 1, COL_ACCENT);
        }
        else
        {
            Gui::drawRect(x, y, x + w, y + itemH, hovered ? 0xff27323e : 0xff1b2129);
            Gui::drawRect(x + 1, y + 1, x + w - 1, y + 2, hovered ? 0xff3a4a5b : 0xff29323e);
            Gui::drawRect(x + 1, y + itemH - 2, x + w - 1, y + itemH - 1, 0xff11151a);
        }

        const int_t textY = y + (itemH - 8) / 2;
        const int_t textColor = !selectable ? COL_TEXT_MUTED : (selected ? COL_SELECTED : COL_TEXT);
        if (row.kind == TOOL_SKIN_ENABLE || row.kind == TOOL_SKIN_PREFER)
        {
            const bool prefer = m_mod != nullptr && m_mod->preferPremiumSkin();
            const bool checked = (row.kind == TOOL_SKIN_ENABLE)
                ? master
                : (master && supported && prefer);
            drawLegacyCheckbox(mc, x + 8, y + (itemH - 12) / 2, checked, selected);
            const std::string value = (row.kind == TOOL_SKIN_ENABLE)
                ? (master ? tr("ON", "SI") : tr("OFF", "NO"))
                : (checked ? tr("Premium", "Premium") : tr("Heritage", "Heritage"));
            const int_t valueW = fontRenderer->getStringWidth(value);
            fontRenderer->drawString(fitText(row.label, w - 26 - valueW - 14), x + 26, textY, textColor);
            fontRenderer->drawString(value, x + w - 6 - valueW, textY,
                row.kind == TOOL_SKIN_ENABLE
                    ? (master ? COL_ACCENT : COL_TEXT_MUTED)
                    : (checked ? COL_ACCENT : COL_TEXT_DIM));
        }
        else
        {
            drawGem(x + 8, y + (itemH - 8) / 2, 8, row.label, false);
            fontRenderer->drawString(fitText(row.label, w - 34), x + 21, textY, textColor);
            if (selectable)
                fontRenderer->drawString(">", x + w - 10, textY, selected ? COL_ACCENT : COL_ACCENT_DIM);
        }
        y += itemH;
    }

    const int_t sx = x;
    const int_t sw = w;
    const int_t sy = y + 3;
    const int_t bottom = layout.contentY + layout.contentH - 3;
    const int_t sh = bottom - sy;
    if (sh < 16)
        return;
    Gui::drawRect(sx, sy, sx + sw, sy + sh, 0xff11151a);
    Gui::drawRect(sx + 1, sy + 1, sx + sw - 1, sy + sh - 1, 0xff171d26);
    Gui::drawRect(sx + 1, sy + 1, sx + sw - 1, sy + 2, COL_CARD_HI);
    Gui::drawRect(sx + 1, sy + 1, sx + 2, sy + sh - 1, COL_CARD_LINE);
    Gui::drawRect(sx + 1, sy + sh - 2, sx + sw - 1, sy + sh - 1, 0xff0d1014);
    Gui::drawRect(sx + 4, sy + 3, sx + 6, sy + 10, COL_ACCENT);
    fontRenderer->drawString(tr("STATUS", "ESTADO"), sx + 9, sy + 2, 0xff8ff1e6);
    Gui::drawRect(sx + 4, sy + 11, sx + sw - 4, sy + 12, 0xff2a3442);

    int_t lineY = sy + 15;
    const int_t lineStep = layout.wide ? 11 : 10;
    const int_t maxLineY = sy + sh - 3;
    const int_t textMaxW = sw - 8;
    const auto drawStatusLine = [&](const std::string &text, int_t color)
    {
        if (lineY + 8 > maxLineY || text.empty())
            return;
        fontRenderer->drawString(fitText(text, textMaxW), sx + 4, lineY, color);
        lineY += lineStep;
    };

    if (!supported)
    {
        drawStatusLine(tr("Online skin restore is not available here.",
            "La restauracion de skins online no esta disponible aqui."), COL_AMBER);
        drawStatusLine(tr("Premium skin lookup needs network/TLS support.",
            "La busqueda premium necesita red y soporte TLS."), COL_TEXT_MUTED);
    }
    else if (!master)
    {
        drawStatusLine(tr("Skin Restorer is off.", "Skin Restorer desactivado."), COL_TEXT);
        drawStatusLine(tr("Turn it on to restore premium skins by username.",
            "Activalo para restaurar skins premium por nombre."), COL_TEXT_DIM);
        drawStatusLine(tr("Other players and your own skin stay untouched.",
            "Los demas jugadores y tu skin quedan intactos."), COL_TEXT_MUTED);
    }
    else
    {
        if (m_mod != nullptr && m_mod->preferPremiumSkin())
            drawStatusLine(tr("Your skin: Premium by username.", "Tu skin: Premium por nombre."), COL_ACCENT);
        else
            drawStatusLine(tr("Your skin: Heritage local (not shown online).",
                "Tu skin: Heritage local (no se muestra online)."), COL_AMBER);

        const EntityPlayerSP *local = localPlayer();
        std::string selfName = local != nullptr ? std::string(local->username) : m_server.selfName;
        if (selfName.empty())
            selfName = "?";
        SkinRestorer::Status st = SkinRestorer::instance().status(selfName);
        if (st.selfPending)
        {
            drawStatusLine(tr("Looking up premium skin for ", "Buscando skin premium de ") + selfName + "...",
                COL_TEXT);
        }
        else if (st.selfResolved)
        {
            std::string model;
            if (st.selfModern && st.selfSlim)
                model = "Slim 64x64 (3 px)";
            else if (st.selfModern)
                model = tr("Classic 64x64 (4 px)", "Clasica 64x64 (4 px)");
            else
                model = tr("Legacy 64x32 (4 px)", "Legacy 64x32 (4 px)");
            drawStatusLine(tr("Premium skin: ", "Skin premium: ") + selfName + " - " + model, COL_ACCENT);
        }
        else if (st.selfNegative)
        {
            if (st.selfError == "not premium")
                drawStatusLine(tr("No premium account found for that name.",
                    "No hay cuenta premium con ese nombre."), COL_AMBER);
            else
                drawStatusLine(tr("Premium lookup failed: ", "Fallo la busqueda premium: ") +
                    (st.selfError.empty() ? std::string("error") : st.selfError), COL_AMBER);
        }
        else
        {
            drawStatusLine(tr("Waiting for premium lookup...", "Esperando consulta premium..."), COL_TEXT_DIM);
        }

        std::string restored = tr("Restored skins active: ", "Skins restauradas activas: ") +
            std::to_string(st.restoredPlayers);
        if (st.pendingCount > 0)
            restored += tr(" (lookups: ", " (en cola: ") + std::to_string(st.pendingCount) + ")";
        drawStatusLine(restored, COL_TEXT);
        drawStatusLine(tr("Premium skins use 64x64 textures with Slim/Classic models.",
            "Las skins premium usan texturas 64x64 y modelos Slim/Clasica."), COL_TEXT_MUTED);
    }
}

void GuiTourmalineSmp::drawFooterHints(const Layout &layout) const
{
    std::string buttons[5];
    std::string actions[5];
    int count = 0;
    const auto add = [&](const char *button, const std::string &action)
    {
        if (count >= 5) return;
        buttons[count] = button;
        actions[count] = action;
        ++count;
    };

#if PLATFORM_PS2 || PLATFORM_PSP
    const char *btnNav = "D-Pad";
    const char *btnPrimary = "Cross";
    const char *btnSecondary = "Square";
    const char *btnCopy = "";
    const char *btnTabs = "L1/R1";
    const char *btnBack = "Circle";
#elif PLATFORM_WII || PLATFORM_3DS
    const char *btnNav = "D-Pad";
    const char *btnPrimary = "A";
    const char *btnSecondary = "X";
    const char *btnCopy = "";
    const char *btnTabs = "L/R";
    const char *btnBack = "B";
#else
    const char *btnNav = "Up/Down";
    const char *btnPrimary = "Enter";
    const char *btnSecondary = "M";
    const char *btnCopy = "C";
    const char *btnTabs = "Tab";
    const char *btnBack = "Esc";
#endif

    if (m_tab == 0)
    {
        const int index = selectedPlayerIndex();
        if (index >= 0 && m_players.size() > 1)
            add(btnNav, tr("Move", "Mover"));
        if (index >= 0)
        {
            const bool self = m_players[static_cast<std::size_t>(index)].self;
            add(btnPrimary, self ? tr("Share", "Compartir") : tr("Whisper", "Susurrar"));
            if (!self)
                add(btnSecondary, tr("Mention", "Mencionar"));
        }
    }
    else if (m_tab == 1)
    {
        add(btnPrimary, tr("Share coords", "Compartir coords"));
#if !PLATFORM_PS2 && !PLATFORM_WII && !PLATFORM_3DS && !PLATFORM_PSP
        if (btnCopy[0] != '\0') add(btnCopy, tr("Copy address", "Copiar direccion"));
#endif
    }
    else if (m_tab == 2)
    {
        if (m_tools.size() > 1)
            add(btnNav, tr("Move", "Mover"));
        const int index = selectedToolIndex();
        const bool toggle = index >= 0 &&
            m_tools[static_cast<std::size_t>(index)].kind == TOOL_TOGGLE_ALERTS;
        add(btnPrimary, toggle ? tr("Toggle", "Alternar") : tr("Use", "Usar"));
    }
    else
    {
        if (m_skinRows.size() > 1)
            add(btnNav, tr("Move", "Mover"));
        const int index = selectedSkinIndex();
        if (index >= 0)
        {
            const ToolKind kind = m_skinRows[static_cast<std::size_t>(index)].kind;
            if (kind == TOOL_SKIN_REFRESH)
                add(btnPrimary, tr("Refresh", "Actualizar"));
            else
                add(btnPrimary, tr("Toggle", "Alternar"));
        }
    }
    add(btnTabs, tr("Section", "Seccion"));
    add(btnBack, tr("Back", "Volver"));
    drawControlHintRow(mc, width, layout.hintY, buttons, actions, count);
}

void GuiTourmalineSmp::drawScreen(int_t mouseX, int_t mouseY, float_t partialTick)
{
    if (mc == nullptr || fontRenderer == nullptr)
        return;
    refreshPlayers();
    refreshServer();
    rebuildTools();
    rebuildSkinRows();
    validateSkinSelection();
    clampPlayerSelection();
    m_layout = computeLayout();

    drawGradientRect(0, 0, width, height, 0xcc070a0f, 0xe80b1017);
    drawPanelFrame(m_layout);

    drawModIcon("tourmalinesmp", m_layout.iconX, m_layout.iconY, 14);
    std::string badge;
    if (m_server.listAvailable)
        badge = std::to_string(m_server.online) + (m_server.maxPlayers > 0 ? ("/" + std::to_string(m_server.maxPlayers)) : "");
    else
        badge = "?";
    const int_t badgeW = fontRenderer->getStringWidth(badge);
    const int_t badgeX = m_layout.panelX + m_layout.panelW - 9 - badgeW;
    const int_t badgeY = m_layout.titleY;
    const std::string title = fitText("Tourmaline SMP Utils",
        std::max<int_t>(24, badgeX - 10 - m_layout.titleX - 6));
    drawEmbossed(fontRenderer, title, m_layout.titleX, m_layout.titleY, COL_PANEL_TEXT);
    const int_t dotX = badgeX - 10;
    Gui::drawRect(dotX, badgeY + 2, dotX + 5, badgeY + 7, COL_ACCENT_DIM);
    Gui::drawRect(dotX + 1, badgeY + 1, dotX + 4, badgeY + 8, COL_ACCENT_DIM);
    drawEmbossed(fontRenderer, badge, badgeX, badgeY, COL_PANEL_MUTED);

    drawTabs(m_layout, mouseX, mouseY);
    drawRecessedCard(m_layout.contentX, m_layout.contentY, m_layout.contentW, m_layout.contentH);

    if (m_tab == 0)
        drawPlayersPage(m_layout, mouseX, mouseY);
    else if (m_tab == 1)
        drawServerPage(m_layout, mouseX, mouseY);
    else if (m_tab == 2)
        drawToolsPage(m_layout, mouseX, mouseY);
    else
        drawSkinPage(m_layout, mouseX, mouseY);

    drawFooterHints(m_layout);
    GuiScreen::drawScreen(mouseX, mouseY, partialTick);
}
