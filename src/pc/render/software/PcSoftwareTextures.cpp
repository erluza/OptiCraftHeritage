#include "pc/render/software/PcSoftwareTextures.h"

#if PLATFORM_PC

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

#include "pc/render/software/PcSoftwareInternal.h"

namespace
{
std::unordered_map<int, PcSoftwareTextureRecord> g_textures;
int g_nextTextureId = 1;
int g_boundTextures[2] = {0, 0};

inline int getActiveBoundTextureId()
{
    const int unit = pcSoftwareState().activeTextureUnit;
    return (unit >= 0 && unit < 2) ? g_boundTextures[unit] : g_boundTextures[0];
}
}

void pcSoftwareGenerateTextures(int count, int* textures)
{
    if (textures == nullptr || count <= 0)
        return;
    for (int i = 0; i < count; ++i)
    {
        const int id = g_nextTextureId++;
        g_textures[id] = PcSoftwareTextureRecord{};
        textures[i] = id;
    }
}

void pcSoftwareDeleteTextures(int count, const int* textures)
{
    if (textures == nullptr || count <= 0)
        return;
    for (int i = 0; i < count; ++i)
    {
        const int id = textures[i];
        g_textures.erase(id);
        if (g_boundTextures[0] == id)
            g_boundTextures[0] = 0;
        if (g_boundTextures[1] == id)
            g_boundTextures[1] = 0;
    }
}

bool pcSoftwareTextureIsValid(int texture)
{
    return texture > 0 && g_textures.find(texture) != g_textures.end();
}

void pcSoftwareBindTexture(int unit, int texture)
{
    if (unit >= 0 && unit < 2)
        g_boundTextures[unit] = texture;
}

int pcSoftwareGetBoundTexture(int unit)
{
    if (unit >= 0 && unit < 2)
        return g_boundTextures[unit];
    return 0;
}

PcSoftwareTextureRecord* pcSoftwareGetTextureRecord(int texture)
{
    auto it = g_textures.find(texture);
    return it != g_textures.end() ? &it->second : nullptr;
}

void pcSoftwareTextureImageRgba(int level, int width, int height, const void* pixels)
{
    (void)level;
    const int currentId = getActiveBoundTextureId();
    if (currentId <= 0 || width <= 0 || height <= 0)
        return;

    auto& rec = g_textures[currentId];
    rec.width = width;
    rec.height = height;
    rec.pixels.resize(static_cast<std::size_t>(width) * height);

    if (pixels != nullptr)
    {
        const unsigned char* src = static_cast<const unsigned char*>(pixels);
        const std::size_t total = static_cast<std::size_t>(width) * height;
        for (std::size_t i = 0; i < total; ++i)
        {
            const std::uint32_t r = src[i * 4 + 0];
            const std::uint32_t g = src[i * 4 + 1];
            const std::uint32_t b = src[i * 4 + 2];
            const std::uint32_t a = src[i * 4 + 3];
            rec.pixels[i] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    else
    {
        std::fill(rec.pixels.begin(), rec.pixels.end(), 0xFFFFFFFFu);
    }
}

void pcSoftwareTextureSubImageRgba(int level, int x, int y, int width, int height, const void* pixels)
{
    (void)level;
    const int currentId = getActiveBoundTextureId();
    if (currentId <= 0 || pixels == nullptr || width <= 0 || height <= 0)
        return;

    auto it = g_textures.find(currentId);
    if (it == g_textures.end())
        return;

    auto& rec = it->second;
    if (rec.width <= 0 || rec.height <= 0 || rec.pixels.empty())
        return;

    const unsigned char* src = static_cast<const unsigned char*>(pixels);
    for (int row = 0; row < height; ++row)
    {
        const int dstY = y + row;
        if (dstY < 0 || dstY >= rec.height)
            continue;

        for (int col = 0; col < width; ++col)
        {
            const int dstX = x + col;
            if (dstX < 0 || dstX >= rec.width)
                continue;

            const std::size_t srcIdx = (static_cast<std::size_t>(row) * width + col) * 4u;
            const std::uint32_t r = src[srcIdx + 0];
            const std::uint32_t g = src[srcIdx + 1];
            const std::uint32_t b = src[srcIdx + 2];
            const std::uint32_t a = src[srcIdx + 3];
            rec.pixels[static_cast<std::size_t>(dstY) * rec.width + dstX] =
                (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
}

void pcSoftwareTextureParameters(bool blur, bool mipmaps, bool clamp)
{
    (void)mipmaps;
    const int currentId = getActiveBoundTextureId();
    auto it = g_textures.find(currentId);
    if (it != g_textures.end())
    {
        it->second.blur = blur;
        it->second.clamp = clamp;
    }
}

bool pcSoftwareTextureBeginUpload(int texture, int width, int height, int maxLevel,
                                  bool blur, bool clamp, bool tileAtlas, bool highPrecision)
{
    (void)tileAtlas;
    (void)highPrecision;
    auto& rec = g_textures[texture];
    rec.width = width;
    rec.height = height;
    rec.maxLevel = maxLevel;
    rec.blur = blur;
    rec.clamp = clamp;
    rec.pixels.resize(static_cast<std::size_t>(width) * height);
    return true;
}

void pcSoftwareResetTextures()
{
    g_textures.clear();
    g_boundTextures[0] = 0;
    g_boundTextures[1] = 0;
}

void pcSoftwareSampleTexture(int unit, float u, float v, float& r, float& g, float& b, float& a)
{
    if (unit < 0 || unit >= 2)
    {
        r = g = b = a = 1.0f;
        return;
    }

    const int texId = g_boundTextures[unit];
    auto it = g_textures.find(texId);
    if (it == g_textures.end() || it->second.pixels.empty() ||
        it->second.width <= 0 || it->second.height <= 0)
    {
        r = g = b = a = 1.0f;
        return;
    }

    const auto& rec = it->second;

    if (rec.clamp)
    {
        u = std::clamp(u, 0.0f, 1.0f);
        v = std::clamp(v, 0.0f, 1.0f);
    }
    else
    {
        u = u - std::floor(u);
        v = v - std::floor(v);
        if (u < 0.0f) u += 1.0f;
        if (v < 0.0f) v += 1.0f;
    }

    int px = static_cast<int>(u * rec.width);
    int py = static_cast<int>(v * rec.height);
    if (px < 0) px = 0; else if (px >= rec.width) px = rec.width - 1;
    if (py < 0) py = 0; else if (py >= rec.height) py = rec.height - 1;

    const std::uint32_t val = rec.pixels[static_cast<std::size_t>(py) * rec.width + px];
    r = static_cast<float>((val >> 16) & 0xFF) * (1.0f / 255.0f);
    g = static_cast<float>((val >> 8) & 0xFF) * (1.0f / 255.0f);
    b = static_cast<float>(val & 0xFF) * (1.0f / 255.0f);
    a = static_cast<float>((val >> 24) & 0xFF) * (1.0f / 255.0f);
}

#endif
