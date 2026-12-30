#pragma once

#include "net/minecraft/src/GuiScreen.h"
#include "java/Type.h"

#include <string>
#include <vector>

class Minecraft;
class TourmalineSmpMod;
class EntityPlayerSP;
class NetClientHandler;

// Legacy-styled notice shown when the player tries to open the multiplayer
// toolkit outside a live multiplayer session.
GuiScreen *createTourmalineSmpUnavailableScreen(GuiScreen *parent);

class GuiTourmalineSmp : public GuiScreen
{
public:
    GuiTourmalineSmp(TourmalineSmpMod *mod, GuiScreen *parent, int playerIndex = 0);
    ~GuiTourmalineSmp() override = default;

    void initGui() override;
    void drawScreen(int_t mouseX, int_t mouseY, float_t partialTick) override;
    void updateScreen() override;
    void handleSpecializedMenuInput() override;
    bool usesSpecializedMenuNavigation() const override { return true; }
    bool allowsPlatformPointerInput() const override { return true; }
    void onGuiClosed() override {}

protected:
    void keyTyped(char_t c, int_t key) override;
    void mouseClicked(int_t x, int_t y, int_t button) override;
    void handleMouseInput() override;

private:
    struct PlayerRow
    {
        std::string name;
        int ping = 0;
        bool self = false;
        bool near = false;
        int distance = 0;
        int dir = 0; // 0=N, 1=NE, ... clockwise
    };

    enum ToolKind
    {
        TOOL_HEADER,
        TOOL_TOGGLE_ALERTS,
        TOOL_QUICK_COORDS,
        TOOL_QUICK_ON_WAY,
        TOOL_QUICK_HELP,
        TOOL_QUICK_NEARBY,
        TOOL_LAST_DEATH,
        TOOL_SKIN_ENABLE,
        TOOL_SKIN_PREFER,
        TOOL_SKIN_REFRESH
    };

    struct ToolRow
    {
        ToolKind kind = TOOL_HEADER;
        std::string label;
        std::string value;
        bool enabled = false;
    };

    struct ServerSnapshot
    {
        bool valid = false;
        bool listAvailable = false;
        std::string host;
        std::string selfName;
        int online = 0;
        int maxPlayers = 0;
        long_t sessionMs = 0;
        int x = 0;
        int y = 0;
        int z = 0;
        int dim = 0;
        float yaw = 0.0f;
        std::string biome;
        int day = 0;
        int hour = 0;
        int minute = 0;
        int weather = 0; // 0 clear, 1 rain, 2 thunder
        int difficulty = 0;
    };

    struct Layout
    {
        bool wide = false;
        int hintY = 0;
        int panelX = 0;
        int panelY = 0;
        int panelW = 0;
        int panelH = 0;
        int iconX = 0;
        int iconY = 0;
        int titleX = 0;
        int titleY = 0;
        int tabY = 0;
        int tabH = 14;
        int tabX[4] = {0, 0, 0, 0};
        int tabW[4] = {0, 0, 0, 0};
        int contentX = 0;
        int contentY = 0;
        int contentW = 0;
        int contentH = 0;
        int listX = 0;
        int listY = 0;
        int listW = 0;
        int listH = 0;
        int rowPitch = 17;
        int rowH = 15;
        int visibleRows = 0;
        int detailX = 0;
        int detailY = 0;
        int detailW = 0;
        int detailH = 0;
        int playerActionX[2] = {0, 0};
        int playerActionY[2] = {0, 0};
        int playerActionW[2] = {0, 0};
        int playerActionH[2] = {0, 0};
        int playerActionCount = 0;
        int serverActionX = 0;
        int serverActionY = 0;
        int serverActionW = 0;
        int serverActionH = 0;
        int toolRowY[16] = {};
        int toolRowH[16] = {};
    };

    bool isSpanish() const;
    std::string tr(const char *english, const char *spanish) const;
    std::string fitText(const std::string &text, int_t maxWidth) const;

    EntityPlayerSP *localPlayer() const;
    NetClientHandler *handler() const;
    void refreshPlayers();
    void refreshServer();
    void rebuildTools();
    void rebuildSkinRows();
    void validateSkinSelection();
    bool isSkinRowSelectable(const ToolRow &row) const;
    int selectedSkinIndex() const;
    void clampPlayerSelection();
    int selectedPlayerIndex() const;
    int selectedToolIndex() const;

    void changeTab(int delta);
    void setTab(int tab);
    void moveSelection(int delta);
    void primaryAction();
    void secondaryAction();
    void copyServerHost();
    void shareCoords();
    void openChatWith(const std::string &text);
    void closeScreen();
    void playSound(const char *name, float pitch = 1.0f);

    std::string dimensionName(int dim) const;
    std::string facingLabel(float yaw) const;
    std::string weatherLabel(int weather) const;
    std::string difficultyLabel(int difficulty) const;
    std::string coordsPlain() const;
    std::string coordsWithDimension() const;
    std::string shareCoordsMessage() const;
    std::string deathMessage() const;
    std::string biomeLabel(const std::string &raw) const;
    std::string serverHostText() const;

    Layout computeLayout() const;
    void drawPanelFrame(const Layout &layout) const;
    void drawTabs(const Layout &layout, int_t mouseX, int_t mouseY);
    void drawPlayersPage(const Layout &layout, int_t mouseX, int_t mouseY);
    void drawServerPage(const Layout &layout, int_t mouseX, int_t mouseY);
    void drawToolsPage(const Layout &layout, int_t mouseX, int_t mouseY);
    void drawSkinPage(const Layout &layout, int_t mouseX, int_t mouseY);
    void drawFooterHints(const Layout &layout) const;

    TourmalineSmpMod *m_mod = nullptr;
    GuiScreen *m_parentScreen = nullptr;
    int m_playerIndex = 0;
    int m_tab = 0;

    std::vector<PlayerRow> m_players;
    int m_playerSel = 0;
    int m_playerScroll = 0;

    ServerSnapshot m_server;
    std::vector<ToolRow> m_tools;
    int m_toolSel = 0;
    std::vector<ToolRow> m_skinRows;
    int m_skinSel = 1;

    Layout m_layout;
};
