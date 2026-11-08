#include "pc/render/software/PcSoftwareRasterizer.h"

#if PLATFORM_PC

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "pc/render/software/PcSoftwareContext.h"
#include "pc/render/software/PcSoftwareInternal.h"
#include "pc/render/software/PcSoftwareTextures.h"

namespace
{

inline bool depthPass(RenderCompare func, float z, float depthBuf)
{
    switch (func)
    {
    case RenderCompare::Never: return false;
    case RenderCompare::Less: return z < depthBuf;
    case RenderCompare::Equal: return std::abs(z - depthBuf) < 0.0001f;
    case RenderCompare::LessEqual: return z <= depthBuf;
    case RenderCompare::Greater: return z > depthBuf;
    case RenderCompare::NotEqual: return std::abs(z - depthBuf) >= 0.0001f;
    case RenderCompare::GreaterEqual: return z >= depthBuf;
    case RenderCompare::Always: return true;
    }
    return true;
}

inline bool alphaPass(RenderCompare func, float a, float ref)
{
    switch (func)
    {
    case RenderCompare::Never: return false;
    case RenderCompare::Less: return a < ref;
    case RenderCompare::Equal: return std::abs(a - ref) < 0.01f;
    case RenderCompare::LessEqual: return a <= ref;
    case RenderCompare::Greater: return a > ref;
    case RenderCompare::NotEqual: return std::abs(a - ref) >= 0.01f;
    case RenderCompare::GreaterEqual: return a >= ref;
    case RenderCompare::Always: return true;
    }
    return true;
}

inline void getBlendFactor(RenderBlendFactor factor,
                           float sr, float sg, float sb, float sa,
                           float dr, float dg, float db, float da,
                           float& fr, float& fg, float& fb, float& fa)
{
    switch (factor)
    {
    case RenderBlendFactor::Zero: fr = fg = fb = fa = 0.0f; break;
    case RenderBlendFactor::One: fr = fg = fb = fa = 1.0f; break;
    case RenderBlendFactor::SrcColor: fr = sr; fg = sg; fb = sb; fa = sa; break;
    case RenderBlendFactor::OneMinusSrcColor: fr = 1.0f - sr; fg = 1.0f - sg; fb = 1.0f - sb; fa = 1.0f - sa; break;
    case RenderBlendFactor::SrcAlpha: fr = fg = fb = fa = sa; break;
    case RenderBlendFactor::OneMinusSrcAlpha: fr = fg = fb = fa = 1.0f - sa; break;
    case RenderBlendFactor::DstAlpha: fr = fg = fb = fa = da; break;
    case RenderBlendFactor::OneMinusDstAlpha: fr = fg = fb = fa = 1.0f - da; break;
    case RenderBlendFactor::DstColor: fr = dr; fg = dg; fb = db; fa = da; break;
    case RenderBlendFactor::OneMinusDstColor: fr = 1.0f - dr; fg = 1.0f - dg; fb = 1.0f - db; fa = 1.0f - da; break;
    }
}

inline void blendPixels(RenderBlendFactor srcF, RenderBlendFactor dstF,
                        float sr, float sg, float sb, float sa,
                        float dr, float dg, float db, float da,
                        float& or_, float& og, float& ob, float& oa)
{
    float sFr, sFg, sFb, sFa;
    float dFr, dFg, dFb, dFa;
    getBlendFactor(srcF, sr, sg, sb, sa, dr, dg, db, da, sFr, sFg, sFb, sFa);
    getBlendFactor(dstF, sr, sg, sb, sa, dr, dg, db, da, dFr, dFg, dFb, dFa);
    or_ = std::clamp(sr * sFr + dr * dFr, 0.0f, 1.0f);
    og = std::clamp(sg * sFg + dg * dFg, 0.0f, 1.0f);
    ob = std::clamp(sb * sFb + db * dFb, 0.0f, 1.0f);
    oa = std::clamp(sa * sFa + da * dFa, 0.0f, 1.0f);
}

inline void applyFog(const PcSoftwareState& s, float z, float& r, float& g, float& b)
{
    if (!s.fogEnabled)
        return;

    float f = 1.0f;
    if (s.fogMode == RenderFogMode::Exp)
    {
        f = std::exp(-s.fogDensity * z);
    }
    else if (s.fogMode == RenderFogMode::Exp2)
    {
        const float d = s.fogDensity * z;
        f = std::exp(-d * d);
    }
    else
    {
        if (s.fogEnd > s.fogStart)
            f = (s.fogEnd - z) / (s.fogEnd - s.fogStart);
    }
    f = std::clamp(f, 0.0f, 1.0f);
    r = f * r + (1.0f - f) * s.fogColor[0];
    g = f * g + (1.0f - f) * s.fogColor[1];
    b = f * b + (1.0f - f) * s.fogColor[2];
}

inline void mapToScreen(PcSoftwareVertex& v, int vpX, int vpY, int vpW, int vpH)
{
    v.invW = 1.0f / v.w;
    const float ndcX = v.x * v.invW;
    const float ndcY = v.y * v.invW;
    const float ndcZ = v.z * v.invW;
    v.sx = vpX + (ndcX + 1.0f) * 0.5f * vpW;
    v.sy = vpY + (ndcY + 1.0f) * 0.5f * vpH;
    v.sz = std::clamp((ndcZ + 1.0f) * 0.5f, 0.0f, 1.0f);
}

inline PcSoftwareVertex lerpVertex(const PcSoftwareVertex& a, const PcSoftwareVertex& b, float t)
{
    PcSoftwareVertex res;
    res.x = a.x + t * (b.x - a.x);
    res.y = a.y + t * (b.y - a.y);
    res.z = a.z + t * (b.z - a.z);
    res.w = a.w + t * (b.w - a.w);
    res.u0 = a.u0 + t * (b.u0 - a.u0);
    res.v0 = a.v0 + t * (b.v0 - a.v0);
    res.u1 = a.u1 + t * (b.u1 - a.u1);
    res.v1 = a.v1 + t * (b.v1 - a.v1);
    res.r = a.r + t * (b.r - a.r);
    res.g = a.g + t * (b.g - a.g);
    res.b = a.b + t * (b.b - a.b);
    res.a = a.a + t * (b.a - a.a);
    res.nx = a.nx + t * (b.nx - a.nx);
    res.ny = a.ny + t * (b.ny - a.ny);
    res.nz = a.nz + t * (b.nz - a.nz);
    return res;
}

}

void pcSoftwareDrawTriangle(const PcSoftwareVertex& v0, const PcSoftwareVertex& v1, const PcSoftwareVertex& v2)
{
    const auto& state = pcSoftwareState();
    auto& colorBuf = pcSoftwareColorBuffer();
    auto& depthBuf = pcSoftwareDepthBuffer();
    const int fbW = pcSoftwareBufferWidth();
    const int fbH = pcSoftwareBufferHeight();

    if (colorBuf.empty() || depthBuf.empty() || fbW <= 0 || fbH <= 0)
        return;

    // Signed triangle 2D area (in screen space)
    const float area = (v1.sx - v0.sx) * (v2.sy - v0.sy) - (v1.sy - v0.sy) * (v2.sx - v0.sx);

    // Culling
    if (state.cullEnabled)
    {
        const bool ccw = (area > 0.0f);
        if (state.cullFace == RenderFace::Back && !ccw)
            return;
        if (state.cullFace == RenderFace::Front && ccw)
            return;
    }

    if (std::abs(area) < 0.00001f)
        return;

    const float invArea = 1.0f / area;

    // Clamped screen bounding box
    const int minX = std::max(state.viewport[0], std::max(0, static_cast<int>(std::floor(std::min({v0.sx, v1.sx, v2.sx})))));
    const int maxX = std::min(state.viewport[0] + state.viewport[2] - 1, std::min(fbW - 1, static_cast<int>(std::ceil(std::max({v0.sx, v1.sx, v2.sx})))));
    const int minY = std::max(state.viewport[1], std::max(0, static_cast<int>(std::floor(std::min({v0.sy, v1.sy, v2.sy})))));
    const int maxY = std::min(state.viewport[1] + state.viewport[3] - 1, std::min(fbH - 1, static_cast<int>(std::ceil(std::max({v0.sy, v1.sy, v2.sy})))));

    if (minX > maxX || minY > maxY)
        return;

    const float dw0_dx = (v1.sy - v2.sy) * invArea;
    const float dw0_dy = (v2.sx - v1.sx) * invArea;
    const float dw1_dx = (v2.sy - v0.sy) * invArea;
    const float dw1_dy = (v0.sx - v2.sx) * invArea;
    const float dw2_dx = (v0.sy - v1.sy) * invArea;
    const float dw2_dy = (v1.sx - v0.sx) * invArea;

    const float startX = minX + 0.5f;
    const float startY = minY + 0.5f;

    float rowW0 = ((startX - v1.sx) * (v1.sy - v2.sy) - (startY - v1.sy) * (v1.sx - v2.sx)) * invArea;
    float rowW1 = ((startX - v2.sx) * (v2.sy - v0.sy) - (startY - v2.sy) * (v2.sx - v0.sx)) * invArea;
    float rowW2 = ((startX - v0.sx) * (v0.sy - v1.sy) - (startY - v0.sy) * (v0.sx - v1.sx)) * invArea;

    // Pre-multiply attributes by invW for perspective-correct interpolation
    const float pR_0 = v0.r * v0.invW, pR_1 = v1.r * v1.invW, pR_2 = v2.r * v2.invW;
    const float pG_0 = v0.g * v0.invW, pG_1 = v1.g * v1.invW, pG_2 = v2.g * v2.invW;
    const float pB_0 = v0.b * v0.invW, pB_1 = v1.b * v1.invW, pB_2 = v2.b * v2.invW;
    const float pA_0 = v0.a * v0.invW, pA_1 = v1.a * v1.invW, pA_2 = v2.a * v2.invW;

    const float pU0_0 = v0.u0 * v0.invW, pU0_1 = v1.u0 * v1.invW, pU0_2 = v2.u0 * v2.invW;
    const float pV0_0 = v0.v0 * v0.invW, pV0_1 = v1.v0 * v1.invW, pV0_2 = v2.v0 * v2.invW;

    const float pU1_0 = v0.u1 * v0.invW, pU1_1 = v1.u1 * v1.invW, pU1_2 = v2.u1 * v2.invW;
    const float pV1_0 = v0.v1 * v0.invW, pV1_1 = v1.v1 * v1.invW, pV1_2 = v2.v1 * v2.invW;

    // Cache texture parameters once per triangle
    const PcSoftwareTextureRecord* texRec0 = nullptr;
    if (state.textureEnabled[0])
    {
        texRec0 = pcSoftwareGetTextureRecord(pcSoftwareGetBoundTexture(0));
        if (texRec0 != nullptr && (texRec0->pixels.empty() || texRec0->width <= 0 || texRec0->height <= 0))
            texRec0 = nullptr;
    }

    const PcSoftwareTextureRecord* texRec1 = nullptr;
    if (state.textureEnabled[1])
    {
        texRec1 = pcSoftwareGetTextureRecord(pcSoftwareGetBoundTexture(1));
        if (texRec1 != nullptr && (texRec1->pixels.empty() || texRec1->width <= 0 || texRec1->height <= 0))
            texRec1 = nullptr;
    }

    const int texW0 = texRec0 ? texRec0->width : 0;
    const int texH0 = texRec0 ? texRec0->height : 0;
    const std::uint32_t* texPix0 = texRec0 ? texRec0->pixels.data() : nullptr;
    const bool texClamp0 = texRec0 ? texRec0->clamp : false;

    const int texW1 = texRec1 ? texRec1->width : 0;
    const int texH1 = texRec1 ? texRec1->height : 0;
    const std::uint32_t* texPix1 = texRec1 ? texRec1->pixels.data() : nullptr;
    const bool texClamp1 = texRec1 ? texRec1->clamp : false;

    const bool depthTest = state.depthTestEnabled;
    const bool depthMask = state.depthMaskEnabled;
    const bool alphaTest = state.alphaTestEnabled;
    const bool blend = state.blendEnabled;
    const bool fog = state.fogEnabled;
    const bool standardAlphaBlend = (blend && state.blendSrc == RenderBlendFactor::SrcAlpha &&
                                     state.blendDst == RenderBlendFactor::OneMinusSrcAlpha);

    constexpr float edgeTolerance = -0.0001f;

    for (int y = minY; y <= maxY; ++y)
    {
        float w0 = rowW0;
        float w1 = rowW1;
        float w2 = rowW2;
        const std::size_t rowOffset = static_cast<std::size_t>(y) * fbW;

        for (int x = minX; x <= maxX; ++x)
        {
            if (w0 >= edgeTolerance && w1 >= edgeTolerance && w2 >= edgeTolerance)
            {
                const std::size_t idx = rowOffset + x;
                float sz = w0 * v0.sz + w1 * v1.sz + w2 * v2.sz;
                if (state.polygonOffsetEnabled)
                    sz += state.polygonOffsetUnits * 0.00005f;
                sz = std::clamp(sz, 0.0f, 1.0f);

                // 1. Depth test
                if (!depthTest || depthPass(state.depthFunc, sz, depthBuf[idx]))
                {
                    // 2. Perspective recovery
                    const float curInvW = w0 * v0.invW + w1 * v1.invW + w2 * v2.invW;
                    const float w = (curInvW != 0.0f) ? (1.0f / curInvW) : 1.0f;
                    float r = (w0 * pR_0 + w1 * pR_1 + w2 * pR_2) * w;
                    float g = (w0 * pG_0 + w1 * pG_1 + w2 * pG_2) * w;
                    float b = (w0 * pB_0 + w1 * pB_1 + w2 * pB_2) * w;
                    float a = (w0 * pA_0 + w1 * pA_1 + w2 * pA_2) * w;

                    // 3. Texture Unit 0
                    if (texPix0 != nullptr)
                    {
                        float u = (w0 * pU0_0 + w1 * pU0_1 + w2 * pU0_2) * w;
                        float v = (w0 * pV0_0 + w1 * pV0_1 + w2 * pV0_2) * w;
                        if (texClamp0)
                        {
                            if (u < 0.0f) u = 0.0f; else if (u > 1.0f) u = 1.0f;
                            if (v < 0.0f) v = 0.0f; else if (v > 1.0f) v = 1.0f;
                        }
                        else
                        {
                            if (u < 0.0f || u >= 1.0f) { u = u - std::floor(u); if (u < 0.0f) u += 1.0f; }
                            if (v < 0.0f || v >= 1.0f) { v = v - std::floor(v); if (v < 0.0f) v += 1.0f; }
                        }
                        int px = static_cast<int>(u * texW0);
                        int py = static_cast<int>(v * texH0);
                        if (px < 0) px = 0; else if (px >= texW0) px = texW0 - 1;
                        if (py < 0) py = 0; else if (py >= texH0) py = texH0 - 1;

                        const std::uint32_t val = texPix0[static_cast<std::size_t>(py) * texW0 + px];
                        r *= static_cast<float>((val >> 16) & 0xFF) * (1.0f / 255.0f);
                        g *= static_cast<float>((val >> 8) & 0xFF) * (1.0f / 255.0f);
                        b *= static_cast<float>(val & 0xFF) * (1.0f / 255.0f);
                        a *= static_cast<float>((val >> 24) & 0xFF) * (1.0f / 255.0f);
                    }

                    // 4. Texture Unit 1 (Lightmap)
                    if (texPix1 != nullptr)
                    {
                        float u = (w0 * pU1_0 + w1 * pU1_1 + w2 * pU1_2) * w;
                        float v = (w0 * pV1_0 + w1 * pV1_1 + w2 * pV1_2) * w;
                        if (texClamp1)
                        {
                            if (u < 0.0f) u = 0.0f; else if (u > 1.0f) u = 1.0f;
                            if (v < 0.0f) v = 0.0f; else if (v > 1.0f) v = 1.0f;
                        }
                        else
                        {
                            if (u < 0.0f || u >= 1.0f) { u = u - std::floor(u); if (u < 0.0f) u += 1.0f; }
                            if (v < 0.0f || v >= 1.0f) { v = v - std::floor(v); if (v < 0.0f) v += 1.0f; }
                        }
                        int px = static_cast<int>(u * texW1);
                        int py = static_cast<int>(v * texH1);
                        if (px < 0) px = 0; else if (px >= texW1) px = texW1 - 1;
                        if (py < 0) py = 0; else if (py >= texH1) py = texH1 - 1;

                        const std::uint32_t val = texPix1[static_cast<std::size_t>(py) * texW1 + px];
                        r *= static_cast<float>((val >> 16) & 0xFF) * (1.0f / 255.0f);
                        g *= static_cast<float>((val >> 8) & 0xFF) * (1.0f / 255.0f);
                        b *= static_cast<float>(val & 0xFF) * (1.0f / 255.0f);
                    }

                    // 5. Alpha test
                    if (!alphaTest || alphaPass(state.alphaFunc, a, state.alphaRef))
                    {
                        // 6. Fog (use eye distance w)
                        if (fog)
                            applyFog(state, w, r, g, b);

                        std::uint32_t ur = static_cast<std::uint32_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
                        std::uint32_t ug = static_cast<std::uint32_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
                        std::uint32_t ub = static_cast<std::uint32_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
                        std::uint32_t ua = static_cast<std::uint32_t>(std::clamp(a * 255.0f, 0.0f, 255.0f));

                        // 7. Blending
                        if (blend)
                        {
                            if (standardAlphaBlend)
                            {
                                if (ua == 0)
                                    goto skip_pixel;
                                if (ua < 255)
                                {
                                    const std::uint32_t dstVal = colorBuf[idx];
                                    const std::uint32_t dr = (dstVal >> 16) & 0xFF;
                                    const std::uint32_t dg = (dstVal >> 8) & 0xFF;
                                    const std::uint32_t db = dstVal & 0xFF;
                                    const std::uint32_t invA = 255 - ua;

                                    ur = (ur * ua + dr * invA) / 255;
                                    ug = (ug * ua + dg * invA) / 255;
                                    ub = (ub * ua + db * invA) / 255;
                                    ua = 255;
                                }
                            }
                            else
                            {
                                const std::uint32_t dstVal = colorBuf[idx];
                                const float dr = static_cast<float>((dstVal >> 16) & 0xFF) * (1.0f / 255.0f);
                                const float dg = static_cast<float>((dstVal >> 8) & 0xFF) * (1.0f / 255.0f);
                                const float db = static_cast<float>(dstVal & 0xFF) * (1.0f / 255.0f);
                                const float da = static_cast<float>((dstVal >> 24) & 0xFF) * (1.0f / 255.0f);

                                float fr, fg, fb, fa;
                                blendPixels(state.blendSrc, state.blendDst, r, g, b, a, dr, dg, db, da, fr, fg, fb, fa);
                                ur = static_cast<std::uint32_t>(std::clamp(fr * 255.0f, 0.0f, 255.0f));
                                ug = static_cast<std::uint32_t>(std::clamp(fg * 255.0f, 0.0f, 255.0f));
                                ub = static_cast<std::uint32_t>(std::clamp(fb * 255.0f, 0.0f, 255.0f));
                                ua = static_cast<std::uint32_t>(std::clamp(fa * 255.0f, 0.0f, 255.0f));
                            }
                        }

                        // 8. Write Color
                        if (!state.colorMaskR) ur = (colorBuf[idx] >> 16) & 0xFF;
                        if (!state.colorMaskG) ug = (colorBuf[idx] >> 8) & 0xFF;
                        if (!state.colorMaskB) ub = colorBuf[idx] & 0xFF;
                        if (!state.colorMaskA) ua = (colorBuf[idx] >> 24) & 0xFF;

                        colorBuf[idx] = (ua << 24) | (ur << 16) | (ug << 8) | ub;

                        // 9. Write Depth
                        if (depthMask)
                            depthBuf[idx] = sz;

                        if (state.activeOcclusionQuery > 0)
                            pcSoftwareState().occlusionSamples++;

                    skip_pixel:;
                    }
                }
            }

            w0 += dw0_dx;
            w1 += dw1_dx;
            w2 += dw2_dx;
        }

        rowW0 += dw0_dy;
        rowW1 += dw1_dy;
        rowW2 += dw2_dy;
    }
}

void pcSoftwareDrawLine(const PcSoftwareVertex& v0, const PcSoftwareVertex& v1)
{
    const auto& state = pcSoftwareState();
    auto& colorBuf = pcSoftwareColorBuffer();
    auto& depthBuf = pcSoftwareDepthBuffer();
    const int fbW = pcSoftwareBufferWidth();
    const int fbH = pcSoftwareBufferHeight();

    if (colorBuf.empty() || depthBuf.empty() || fbW <= 0 || fbH <= 0)
        return;

    int x0 = static_cast<int>(std::round(v0.sx));
    int y0 = static_cast<int>(std::round(v0.sy));
    int x1 = static_cast<int>(std::round(v1.sx));
    int y1 = static_cast<int>(std::round(v1.sy));

    int dx = std::abs(x1 - x0);
    int dy = std::abs(y1 - y0);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;

    const float totalSteps = std::max(1, std::max(dx, dy));
    float step = 0.0f;

    const std::uint32_t color = (static_cast<std::uint32_t>(std::clamp(v0.a * 255.0f, 0.0f, 255.0f)) << 24) |
                                (static_cast<std::uint32_t>(std::clamp(v0.r * 255.0f, 0.0f, 255.0f)) << 16) |
                                (static_cast<std::uint32_t>(std::clamp(v0.g * 255.0f, 0.0f, 255.0f)) << 8) |
                                static_cast<std::uint32_t>(std::clamp(v0.b * 255.0f, 0.0f, 255.0f));

    while (true)
    {
        if (x0 >= state.viewport[0] && x0 < state.viewport[0] + state.viewport[2] &&
            y0 >= state.viewport[1] && y0 < state.viewport[1] + state.viewport[3] &&
            x0 >= 0 && x0 < fbW && y0 >= 0 && y0 < fbH)
        {
            const float t = step / totalSteps;
            const float z = v0.sz + t * (v1.sz - v0.sz);
            const std::size_t idx = static_cast<std::size_t>(y0) * fbW + x0;
            if (!state.depthTestEnabled || depthPass(state.depthFunc, z, depthBuf[idx]))
            {
                colorBuf[idx] = color;
                if (state.depthMaskEnabled)
                    depthBuf[idx] = z;
            }
        }

        if (x0 == x1 && y0 == y1)
            break;

        int e2 = 2 * err;
        if (e2 > -dy)
        {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx)
        {
            err += dx;
            y0 += sy;
        }
        step += 1.0f;
    }
}

void pcSoftwareDrawPoint(const PcSoftwareVertex& v0)
{
    const auto& state = pcSoftwareState();
    auto& colorBuf = pcSoftwareColorBuffer();
    auto& depthBuf = pcSoftwareDepthBuffer();
    const int fbW = pcSoftwareBufferWidth();
    const int fbH = pcSoftwareBufferHeight();

    const int x = static_cast<int>(std::round(v0.sx));
    const int y = static_cast<int>(std::round(v0.sy));

    if (x >= state.viewport[0] && x < state.viewport[0] + state.viewport[2] &&
        y >= state.viewport[1] && y < state.viewport[1] + state.viewport[3] &&
        x >= 0 && x < fbW && y >= 0 && y < fbH)
    {
        const std::size_t idx = static_cast<std::size_t>(y) * fbW + x;
        if (!state.depthTestEnabled || depthPass(state.depthFunc, v0.sz, depthBuf[idx]))
        {
            colorBuf[idx] = (static_cast<std::uint32_t>(std::clamp(v0.a * 255.0f, 0.0f, 255.0f)) << 24) |
                            (static_cast<std::uint32_t>(std::clamp(v0.r * 255.0f, 0.0f, 255.0f)) << 16) |
                            (static_cast<std::uint32_t>(std::clamp(v0.g * 255.0f, 0.0f, 255.0f)) << 8) |
                            static_cast<std::uint32_t>(std::clamp(v0.b * 255.0f, 0.0f, 255.0f));
            if (state.depthMaskEnabled)
                depthBuf[idx] = v0.sz;
        }
    }
}

static void clipAndDrawTriangle(PcSoftwareVertex v0, PcSoftwareVertex v1, PcSoftwareVertex v2)
{
    constexpr float wNear = 0.0001f;
    const bool in0 = (v0.w >= wNear);
    const bool in1 = (v1.w >= wNear);
    const bool in2 = (v2.w >= wNear);
    const int inCount = (in0 ? 1 : 0) + (in1 ? 1 : 0) + (in2 ? 1 : 0);

    const auto& s = pcSoftwareState();
    const int vpX = s.viewport[0];
    const int vpY = s.viewport[1];
    const int vpW = s.viewport[2];
    const int vpH = s.viewport[3];

    if (inCount == 3)
    {
        mapToScreen(v0, vpX, vpY, vpW, vpH);
        mapToScreen(v1, vpX, vpY, vpW, vpH);
        mapToScreen(v2, vpX, vpY, vpW, vpH);
        pcSoftwareDrawTriangle(v0, v1, v2);
    }
    else if (inCount == 1)
    {
        PcSoftwareVertex a = in0 ? v0 : (in1 ? v1 : v2);
        PcSoftwareVertex b = in0 ? v1 : (in1 ? v2 : v0);
        PcSoftwareVertex c = in0 ? v2 : (in1 ? v0 : v1);

        const float t0 = (wNear - a.w) / (b.w - a.w);
        const float t1 = (wNear - a.w) / (c.w - a.w);
        PcSoftwareVertex vB = lerpVertex(a, b, t0);
        PcSoftwareVertex vC = lerpVertex(a, c, t1);

        mapToScreen(a, vpX, vpY, vpW, vpH);
        mapToScreen(vB, vpX, vpY, vpW, vpH);
        mapToScreen(vC, vpX, vpY, vpW, vpH);
        pcSoftwareDrawTriangle(a, vB, vC);
    }
    else if (inCount == 2)
    {
        PcSoftwareVertex a = !in0 ? v0 : (!in1 ? v1 : v2);
        PcSoftwareVertex b = !in0 ? v1 : (!in1 ? v2 : v0);
        PcSoftwareVertex c = !in0 ? v2 : (!in1 ? v0 : v1);

        const float t0 = (wNear - b.w) / (a.w - b.w);
        const float t1 = (wNear - c.w) / (a.w - c.w);
        PcSoftwareVertex vB = lerpVertex(b, a, t0);
        PcSoftwareVertex vC = lerpVertex(c, a, t1);

        mapToScreen(b, vpX, vpY, vpW, vpH);
        mapToScreen(c, vpX, vpY, vpW, vpH);
        mapToScreen(vB, vpX, vpY, vpW, vpH);
        mapToScreen(vC, vpX, vpY, vpW, vpH);

        pcSoftwareDrawTriangle(b, c, vB);
        pcSoftwareDrawTriangle(c, vC, vB);
    }
}

bool pcSoftwareDrawInterleaved(const RenderInterleavedMesh& mesh)
{
    if (mesh.data == nullptr || mesh.stride <= 0 || mesh.count <= 0)
        return false;

    const auto& state = pcSoftwareState();
    const PcSoftwareMatrix& mvp = pcSoftwareGetMvp();
    const unsigned char* raw = static_cast<const unsigned char*>(mesh.data) +
                               static_cast<std::size_t>(mesh.first) * static_cast<std::size_t>(mesh.stride);

    static thread_local std::vector<PcSoftwareVertex> s_tempVertices;
    s_tempVertices.resize(mesh.count);
    auto& vertices = s_tempVertices;

    for (int i = 0; i < mesh.count; ++i)
    {
        const unsigned char* vSource = raw + static_cast<std::size_t>(i) * mesh.stride;
        auto& vert = vertices[i];

        // Position
        float objX = 0.0f, objY = 0.0f, objZ = 0.0f;
        if (mesh.positionShort)
        {
            const std::int16_t* p = reinterpret_cast<const std::int16_t*>(vSource);
            objX = static_cast<float>(p[0]);
            objY = static_cast<float>(p[1]);
            objZ = static_cast<float>(p[2]);
        }
        else
        {
            const float* p = reinterpret_cast<const float*>(vSource);
            objX = p[0];
            objY = p[1];
            objZ = p[2];
        }

        // Texture Unit 0
        if (mesh.hasTexture)
        {
            const float* p = reinterpret_cast<const float*>(vSource + mesh.texCoordOffset);
            vert.u0 = p[0];
            vert.v0 = p[1];
        }
        else
        {
            vert.u0 = state.currentTexCoord[0][0];
            vert.v0 = state.currentTexCoord[0][1];
        }

        // Color
        if (mesh.hasColor)
        {
            const unsigned char* c = vSource + mesh.colorOffset;
            vert.r = static_cast<float>(c[0]) * (1.0f / 255.0f);
            vert.g = static_cast<float>(c[1]) * (1.0f / 255.0f);
            vert.b = static_cast<float>(c[2]) * (1.0f / 255.0f);
            vert.a = static_cast<float>(c[3]) * (1.0f / 255.0f);
        }
        else
        {
            vert.r = state.currentColor[0];
            vert.g = state.currentColor[1];
            vert.b = state.currentColor[2];
            vert.a = state.currentColor[3];
        }

        // Normal
        if (mesh.hasNormals)
        {
            const std::int8_t* n = reinterpret_cast<const std::int8_t*>(vSource + mesh.normalOffset);
            vert.nx = static_cast<float>(n[0]) * (1.0f / 127.0f);
            vert.ny = static_cast<float>(n[1]) * (1.0f / 127.0f);
            vert.nz = static_cast<float>(n[2]) * (1.0f / 127.0f);
        }
        else
        {
            vert.nx = state.currentNormal[0];
            vert.ny = state.currentNormal[1];
            vert.nz = state.currentNormal[2];
        }

        // Brightness / Texture Unit 1
        if (mesh.hasBrightness)
        {
            const std::int16_t* b = reinterpret_cast<const std::int16_t*>(vSource + mesh.brightnessOffset);
            vert.u1 = static_cast<float>(b[0]) * (1.0f / 256.0f);
            vert.v1 = static_cast<float>(b[1]) * (1.0f / 256.0f);
        }
        else
        {
            vert.u1 = state.currentTexCoord[1][0];
            vert.v1 = state.currentTexCoord[1][1];
        }

        // Lighting calculation if enabled
        if (state.lightingEnabled)
        {
            float tnx, tny, tnz;
            pcSoftwareTransformNormal(state.modelView.top(), vert.nx, vert.ny, vert.nz, tnx, tny, tnz);
            const float len = std::sqrt(tnx * tnx + tny * tny + tnz * tnz);
            if (len > 0.0001f)
            {
                tnx /= len;
                tny /= len;
                tnz /= len;
            }

            const float dot = std::max(0.0f, tnx * state.light0Dir[0] + tny * state.light0Dir[1] + tnz * state.light0Dir[2]);
            const float lr = state.ambientLight[0] + dot * state.light0Diffuse[0];
            const float lg = state.ambientLight[1] + dot * state.light0Diffuse[1];
            const float lb = state.ambientLight[2] + dot * state.light0Diffuse[2];

            vert.r = std::clamp(vert.r * lr, 0.0f, 1.0f);
            vert.g = std::clamp(vert.g * lg, 0.0f, 1.0f);
            vert.b = std::clamp(vert.b * lb, 0.0f, 1.0f);
        }

        // Transform position to clip space
        pcSoftwareTransformVec4(mvp, objX, objY, objZ, 1.0f, vert.x, vert.y, vert.z, vert.w);
    }

    // Assemble and rasterize primitives
    switch (mesh.primitive)
    {
    case RenderPrimitive::Triangles:
        for (int i = 0; i + 2 < mesh.count; i += 3)
            clipAndDrawTriangle(vertices[i], vertices[i + 1], vertices[i + 2]);
        break;

    case RenderPrimitive::Quads:
        for (int i = 0; i + 3 < mesh.count; i += 4)
        {
            clipAndDrawTriangle(vertices[i], vertices[i + 1], vertices[i + 2]);
            clipAndDrawTriangle(vertices[i], vertices[i + 2], vertices[i + 3]);
        }
        break;

    case RenderPrimitive::TriangleStrip:
        for (int i = 0; i + 2 < mesh.count; ++i)
        {
            if ((i & 1) == 0)
                clipAndDrawTriangle(vertices[i], vertices[i + 1], vertices[i + 2]);
            else
                clipAndDrawTriangle(vertices[i], vertices[i + 2], vertices[i + 1]);
        }
        break;

    case RenderPrimitive::TriangleFan:
        for (int i = 1; i + 1 < mesh.count; ++i)
            clipAndDrawTriangle(vertices[0], vertices[i], vertices[i + 1]);
        break;

    case RenderPrimitive::Lines:
        for (int i = 0; i + 1 < mesh.count; i += 2)
        {
            if (vertices[i].w >= 0.0001f && vertices[i + 1].w >= 0.0001f)
            {
                mapToScreen(vertices[i], state.viewport[0], state.viewport[1], state.viewport[2], state.viewport[3]);
                mapToScreen(vertices[i + 1], state.viewport[0], state.viewport[1], state.viewport[2], state.viewport[3]);
                pcSoftwareDrawLine(vertices[i], vertices[i + 1]);
            }
        }
        break;

    case RenderPrimitive::LineStrip:
        for (int i = 0; i + 1 < mesh.count; ++i)
        {
            if (vertices[i].w >= 0.0001f && vertices[i + 1].w >= 0.0001f)
            {
                mapToScreen(vertices[i], state.viewport[0], state.viewport[1], state.viewport[2], state.viewport[3]);
                mapToScreen(vertices[i + 1], state.viewport[0], state.viewport[1], state.viewport[2], state.viewport[3]);
                pcSoftwareDrawLine(vertices[i], vertices[i + 1]);
            }
        }
        break;

    case RenderPrimitive::LineLoop:
        for (int i = 0; i < mesh.count; ++i)
        {
            int next = (i + 1 < mesh.count) ? (i + 1) : 0;
            if (vertices[i].w >= 0.0001f && vertices[next].w >= 0.0001f)
            {
                mapToScreen(vertices[i], state.viewport[0], state.viewport[1], state.viewport[2], state.viewport[3]);
                mapToScreen(vertices[next], state.viewport[0], state.viewport[1], state.viewport[2], state.viewport[3]);
                pcSoftwareDrawLine(vertices[i], vertices[next]);
            }
        }
        break;

    case RenderPrimitive::Points:
        for (int i = 0; i < mesh.count; ++i)
        {
            if (vertices[i].w >= 0.0001f)
            {
                mapToScreen(vertices[i], state.viewport[0], state.viewport[1], state.viewport[2], state.viewport[3]);
                pcSoftwareDrawPoint(vertices[i]);
            }
        }
        break;
    }

    return true;
}

#endif
