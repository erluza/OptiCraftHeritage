#include "GuiConfirmTexturePackInstall.h"
#include "GuiButton.h"
#include "Minecraft.h"
#include "FontRenderer.h"
#include "SoundManager.h"
#include "TexturePackList.h"
#include "GuiTexturePacks.h"
#include "platform/Storage.h"

#include <cstdio>
#include <vector>

#if PLATFORM_PS2 || PLATFORM_WII
#include "platform/Input.h"
#endif

static std::string resolveSourcePath(const std::string &path)
{
    std::vector<std::string> candidates;
    candidates.push_back(path);

    size_t colon = path.find(':');
    if (colon != std::string::npos)
    {
        std::string scheme = path.substr(0, colon + 1);
        std::string rest = path.substr(colon + 1);
        while (!rest.empty() && (rest.front() == '/' || rest.front() == '\\'))
            rest.erase(rest.begin());

        std::string restSlash = rest;
        for (char &c : restSlash) if (c == '\\') c = '/';
        std::string restBs = rest;
        for (char &c : restBs) if (c == '/') c = '\\';

        candidates.push_back(scheme + restSlash);
        candidates.push_back(scheme + "/" + restSlash);
        candidates.push_back(scheme + "\\" + restBs);

        std::string altScheme = scheme;
        if (scheme == "mass:") altScheme = "mass0:";
        else if (scheme == "mass0:") altScheme = "mass:";
        if (altScheme != scheme)
        {
            candidates.push_back(altScheme + restSlash);
            candidates.push_back(altScheme + "/" + restSlash);
            candidates.push_back(altScheme + "\\" + restBs);
        }

        candidates.push_back(restSlash);
        candidates.push_back("./" + restSlash);
    }
    else
    {
        std::string slashPath = path;
        for (char &c : slashPath) if (c == '\\') c = '/';
        candidates.push_back(slashPath);
        std::string bsPath = path;
        for (char &c : bsPath) if (c == '/') c = '\\';
        candidates.push_back(bsPath);
        candidates.push_back("./" + slashPath);
    }

    for (const auto &cand : candidates)
    {
        FILE *f = std::fopen(cand.c_str(), "rb");
        if (f)
        {
            std::fclose(f);
            return cand;
        }
    }
    return path;
}

static bool copyFileChunked(const std::string &srcPath, const std::string &dstPath)
{
    std::string resolved = resolveSourcePath(srcPath);
    FILE *in = std::fopen(resolved.c_str(), "rb");
    if (!in)
        return false;

    FILE *out = std::fopen(dstPath.c_str(), "wb");
    if (!out)
    {
        std::fclose(in);
        return false;
    }

    std::vector<char> buffer(32768);
    size_t n = 0;
    bool ok = true;
    while ((n = std::fread(buffer.data(), 1, buffer.size(), in)) > 0)
    {
        if (std::fwrite(buffer.data(), 1, n, out) != n)
        {
            ok = false;
            break;
        }
    }

    std::fclose(in);
    std::fclose(out);
    return ok;
}

GuiConfirmTexturePackInstall::GuiConfirmTexturePackInstall(GuiScreen *parent, const TexturePackCandidate &pack)
    : parentScreen(parent)
    , packInfo(pack)
{
}

void GuiConfirmTexturePackInstall::initGui()
{
    controlList.clear();

    std::string btnText = packInfo.isInstalled ? "Update / Reinstall" : "Install";
    GuiButton *installBtn = new GuiButton(1, width / 2 - 155, height / 4 + 115, 150, 20, btnText);

    if (packInfo.type == "mod")
    {
        installBtn->enabled = false;
        statusMessage = "Error: Este paquete es un mod de juego (.ochpack), no un pack de texturas.";
        isError = true;
    }

    controlList.push_back(installBtn);
    controlList.push_back(new GuiButton(2, width / 2 + 5, height / 4 + 115, 150, 20, "Cancel"));
}

void GuiConfirmTexturePackInstall::actionPerformed(GuiButton *button)
{
    if (!button->enabled)
        return;

    if (button->id == 1) // Install
    {
        std::string targetDir = mc != nullptr && mc->texturePackList != nullptr
            ? mc->texturePackList->getTexturePackDir()
            : "texturepacks";

        PlatformStorage::mkdirs(targetDir);
        std::string destPath = PlatformStorage::join(targetDir, packInfo.fileName);

        bool ok = copyFileChunked(packInfo.filePath, destPath);
        if (ok)
        {
            if (mc != nullptr && mc->sndManager != nullptr)
                mc->sndManager->playSoundFX("random.click", 1.0f, 1.0f);

            if (mc != nullptr && mc->texturePackList != nullptr)
                mc->texturePackList->updateAvailableTexturePacks();

            // Navigate back to the texture pack manager screen
            mc->displayGuiScreen(new GuiTexturePacks(nullptr));
        }
        else
        {
            statusMessage = "Error al copiar el archivo al directorio de texturas.";
            isError = true;
        }
    }
    else if (button->id == 2) // Cancel
    {
        mc->displayGuiScreen(parentScreen);
    }
}

void GuiConfirmTexturePackInstall::keyTyped(char_t c, int_t key)
{
    if (key == 1) // ESC
    {
        mc->displayGuiScreen(parentScreen);
        return;
    }
    GuiScreen::keyTyped(c, key);
}

void GuiConfirmTexturePackInstall::handleSpecializedMenuInput()
{
#if PLATFORM_PS2 || PLATFORM_WII
    const PlatformTextInputSnapshot pad = platformTextInputSnapshot(platformMenuPad());
    if ((pad.pressed & (PLATFORM_TEXT_BACK | PLATFORM_TEXT_CLOSE)) != 0)
    {
        mc->displayGuiScreen(parentScreen);
        return;
    }
#endif
}

void GuiConfirmTexturePackInstall::drawScreen(int_t mouseX, int_t mouseY, float_t partialTick)
{
    drawDefaultBackground();

    // Title
    drawCenteredString(fontRenderer, "Install Texture Pack", width / 2, 20, 0xFFFFFF);

    // Box details
    int_t startY = height / 4 + 10;

    std::string nameLine = std::string("\xc2\xa7") + "e" + packInfo.name;
    drawCenteredString(fontRenderer, nameLine, width / 2, startY, 0xFFFFFF);

    std::string authorLine = std::string("\xc2\xa7") + "7" + "By: " + (packInfo.author.empty() ? "Unknown" : packInfo.author);
    drawCenteredString(fontRenderer, authorLine, width / 2, startY + 16, 0x888888);

    std::string descLine = std::string("\xc2\xa7") + "8" + packInfo.description;
    drawCenteredString(fontRenderer, descLine, width / 2, startY + 32, 0x888888);

    std::string pkgLine = std::string("\xc2\xa7") + "f" + "Package Version: " + std::string("\xc2\xa7") + "a" + packInfo.version;
    drawCenteredString(fontRenderer, pkgLine, width / 2, startY + 54, 0xFFFFFF);

    std::string instLine;
    if (!packInfo.isInstalled)
    {
        instLine = std::string("\xc2\xa7") + "f" + "Status: " + std::string("\xc2\xa7") + "c" + "Not Installed";
    }
    else
    {
        instLine = std::string("\xc2\xa7") + "f" + "Status: " + std::string("\xc2\xa7") + "a" + "Installed";
    }
    drawCenteredString(fontRenderer, instLine, width / 2, startY + 70, 0xFFFFFF);

    if (!statusMessage.empty())
    {
        int_t color = isError ? 0xFF5555 : 0x55FF55;
        drawCenteredString(fontRenderer, statusMessage, width / 2, startY + 92, color);
    }

    GuiScreen::drawScreen(mouseX, mouseY, partialTick);
}
