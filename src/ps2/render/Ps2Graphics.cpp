#ifdef PS2_PLATFORM

#include "platform/Log.h"
#include "platform/VideoOutputModePolicy.h"
#include "ps2/input/Ps2Pointer.h"
#include "ps2/render/Ps2Draw2D.h"
#include "ps2/render/Ps2Graphics.h"
#include "ps2/render/Ps2RenderBackend.h"
#include "ps2/render/Ps2RenderGsState.h"
#include "ps2/render/Ps2Texture.h"
#include "ps2/render/Ps2Viewport.h"
#include "ps2/tuning/Ps2CoreTuning.h"

#include <cstdio>

#include <dma.h>
#include <dmaKit.h>
#include <graph.h>
#include <libvux.h>

GSGLOBAL* gsGlobal = nullptr;


namespace
{

static const int PS2_GS_VRAM_BYTES = 4 * 1024 * 1024;

// GSQUEUE keeps pool[2] — the pool is double-buffered, so this constant costs
// twice its value in EE RAM. The guard in the PS2 renderer guarantees that a
// draw flushes before it can exceed the remaining packet space.
// Telemetry across terrain streaming and the F3 overlay measured qpeak at
// 53-86KB, qdraw at 23-45KB and qover=0. Keep roughly 3x the observed peak for
// menus/weather spikes. This releases 1.5MB from the double-buffered queue.
static const int PS2_GSKIT_OS_QUEUE_BYTES = 256 * 1024;
static const int PS2_GSKIT_PER_QUEUE_BYTES = 64 * 1024;

struct Ps2VideoSpec
{
    s16 mode;
    s16 interlace;
    s16 field;
    int width;
    int height;
};

int s_videoOutputMode = VideoOutputMode::Default;
bool s_regionDetected = false;
bool s_palRegion = false;

bool detectPalRegion()
{
    if (!s_regionDetected)
    {
        const int region = graph_get_region();
        s_palRegion = (region == GRAPH_MODE_PAL);
        s_regionDetected = true;
        MC_LOG_INFO("render", "[PS2] video region: %s\n", s_palRegion ? "PAL" : "NTSC");
    }
    return s_palRegion;
}

Ps2VideoSpec resolveVideoSpec(int mode, bool palRegion)
{
    const int safeMode = static_cast<int>(VideoOutputMode::clamp(mode));
    if (safeMode == VideoOutputMode::Min64 || safeMode == VideoOutputMode::Min128)
    {
        // Ultra-low square modes (64x64 / 128x128) over NTSC/PAL CRT timings;
        // programGsScreen() clamps GS DISPLAY MAGH <= 15 / MAGV <= 3 and centers the raster.
        const s16 dim = (safeMode == VideoOutputMode::Min64) ? 64 : 128;
        return {
            static_cast<s16>(palRegion ? GS_MODE_PAL : GS_MODE_NTSC),
            static_cast<s16>(GS_INTERLACED),
            static_cast<s16>(GS_FIELD),
            dim,
            dim
        };
    }
    if (safeMode == VideoOutputMode::Worst)
    {
        // Lowest hardware-clean GS mode: 256px (4 * 64px FBW, MAGH = 10)
        // non-interlaced 224p NTSC / 256p PAL.
        return {
            static_cast<s16>(palRegion ? GS_MODE_PAL : GS_MODE_NTSC),
            static_cast<s16>(GS_NONINTERLACED),
            static_cast<s16>(GS_FRAME),
            256,
            palRegion ? 256 : 224
        };
    }
    if (safeMode == VideoOutputMode::HD1080i)
    {
        // HDTV 1080i interlaced field mode (640x540 buffer magnified 3x H x 2x V
        // to 1920x1080i scanout). Keeps ~1.9 MB of the 4 MB GS VRAM free for textures.
        return {
            static_cast<s16>(GS_MODE_DTV_1080I),
            static_cast<s16>(GS_INTERLACED),
            static_cast<s16>(GS_FIELD),
            640,
            540
        };
    }
    if (safeMode == VideoOutputMode::Best)
    {
        // Highest progressive PS2 mode within 4 MB GS VRAM that leaves ~2 MB for terrain,
        // UI and New Features textures: EDTV 480p progressive (11 * 64 = 704).
        return {
            static_cast<s16>(GS_MODE_DTV_480P),
            static_cast<s16>(GS_NONINTERLACED),
            static_cast<s16>(GS_FRAME),
            704,
            480
        };
    }
#ifdef PS2_NTSC_MODE
    return {
        static_cast<s16>(palRegion ? GS_MODE_PAL : GS_MODE_NTSC),
        static_cast<s16>(GS_INTERLACED),
        static_cast<s16>(GS_FIELD),
        PS2_FB_WIDTH,
        palRegion ? 512 : PS2_FB_HEIGHT
    };
#else
    return {
        static_cast<s16>(GS_MODE_DTV_480P),
        static_cast<s16>(GS_NONINTERLACED),
        static_cast<s16>(GS_FRAME),
        PS2_FB_WIDTH,
        PS2_FB_HEIGHT + 32
    };
#endif
}

/// Aligns GS_MODE_DTV_1080I to the interlaced CRTC origin (DX=238, DY=80).
/// gsKit defaults StartY=38 (missing the 2x interlaced vertical scale of DY=40),
/// shifting the picture up ~42-44 lines and leaving a black bar at the bottom.
static bool align1080iOrigin(const Ps2VideoSpec& spec)
{
    if (spec.mode != GS_MODE_DTV_1080I)
        return false;

    gsGlobal->StartX = 238;
    gsGlobal->StartY = 80;
    if (gsGlobal->Interlace == GS_INTERLACED)
        gsGlobal->StartY &= ~1;
    return true;
}

/// Clamps GS DISPLAY MAGH (4 bits: 0..15) and MAGV (2 bits: 0..3) and centers
/// ultra-narrow/low buffers such as 64x64 and 128x128 in the active CRT raster.
static bool clampDisplayMagnificationAndCenter(const Ps2VideoSpec& spec)
{
    if (gsGlobal->MagH <= 15 && gsGlobal->MagV <= 3)
        return false;

    if (gsGlobal->MagH > 15)
    {
        gsGlobal->MagH = 15;
        const int clampedDw = (gsGlobal->MagH + 1) * gsGlobal->Width;
        if (clampedDw < 2560)
            gsGlobal->StartX += (2560 - clampedDw) / 2;
        gsGlobal->DW = clampedDw;
    }
    if (gsGlobal->MagV > 3)
    {
        gsGlobal->MagV = 3;
        gsGlobal->DH = (gsGlobal->MagV + 1) * gsGlobal->Height;
    }
    if (spec.height < 400 && (gsGlobal->Mode == GS_MODE_NTSC || gsGlobal->Mode == GS_MODE_PAL))
    {
        const int targetHeight = (gsGlobal->Mode == GS_MODE_PAL) ? 512 : 448;
        if (gsGlobal->DH < targetHeight)
        {
            gsGlobal->StartY += (targetHeight - gsGlobal->DH) / 2;
            if (gsGlobal->Interlace == GS_INTERLACED)
                gsGlobal->StartY &= ~1;
        }
    }
    return true;
}

static void writeDisplayRegisters()
{
    const int dx = gsGlobal->StartX + gsGlobal->StartXOffset;
    const int dy = gsGlobal->StartY + gsGlobal->StartYOffset;
    const int dw = gsGlobal->DW - 1;
    const int dh = gsGlobal->DH - 1;
    GS_SET_DISPLAY1(dx, dy, gsGlobal->MagH, gsGlobal->MagV, dw, dh);
    GS_SET_DISPLAY2(dx, dy, gsGlobal->MagH, gsGlobal->MagV, dw, dh);
}

void programGsScreen(const Ps2VideoSpec& spec)
{
    gsGlobal->Mode = spec.mode;
    gsGlobal->Interlace = spec.interlace;
    gsGlobal->Field = spec.field;
    gsGlobal->Width = spec.width;
    gsGlobal->Height = spec.height;
    gsGlobal->PSM = GS_PSM_CT16;
    gsGlobal->PSMZ = GS_PSMZ_16;
    gsGlobal->DoubleBuffering = GS_SETTING_ON;
    gsGlobal->ZBuffering = GS_SETTING_ON;
    // gsKit_init_screen reads OffsetX/OffsetY to program XYOFFSET_1 without
    // resetting them; restore gsKit_init_global defaults before re-init.
    gsGlobal->OffsetX = 32768;
    gsGlobal->OffsetY = 32768;
    gsGlobal->ActiveBuffer = 1;

    gsKit_init_screen(gsGlobal);
    const bool aligned1080i = align1080iOrigin(spec);
    const bool clampedMag = clampDisplayMagnificationAndCenter(spec);
    if (aligned1080i || clampedMag)
        writeDisplayRegisters();
    gsKit_mode_switch(gsGlobal, GS_ONESHOT);
    gsKit_set_test(gsGlobal, GS_ZTEST_ON);
    gsKit_set_test(gsGlobal, GS_ATEST_ON);
    gsGlobal->Test->AFAIL = 0;
    gsGlobal->PrimAlpha = GS_SETREG_ALPHA(0, 1, 0, 1, 0);
    gsKit_set_primalpha(gsGlobal, gsGlobal->PrimAlpha, 0);
}

} // namespace

extern "C" long ps2_dbg_gs_queue_ram_bytes()
{
    return static_cast<long>(PS2_GSKIT_OS_QUEUE_BYTES + PS2_GSKIT_PER_QUEUE_BYTES) * 2;
}

namespace Ps2Graphics
{

void initialize()
{
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
#ifdef PS2_ENABLE_VU1_TERRAIN
    // VIF1 uses PS2SDK libdma rather than dmaKit. dmaKit's normal-send helper
    // does not program the VIF1 QWC register, while libdma does. Keep VIF1
    // outside dmaKit's fast-wait mask so GIF submissions stay independent.
    dma_channel_initialize(DMA_CHANNEL_VIF1, nullptr, 0);
#endif

    gsGlobal = gsKit_init_global_custom(PS2_GSKIT_OS_QUEUE_BYTES,
                                        PS2_GSKIT_PER_QUEUE_BYTES);

    const bool palRegion = detectPalRegion();
    s_videoOutputMode = VideoOutputMode::Default;
    const Ps2VideoSpec spec = resolveVideoSpec(s_videoOutputMode, palRegion);
#ifndef PS2_NTSC_MODE
    MC_LOG_INFO("render", "[PS2] video mode: 480p progressive\n");
#endif
    programGsScreen(spec);
    ps2_viewport_reset_base();

    VuInit();
    (void)PS2_GS_VRAM_BYTES;
}

void queryVideoOutputResolution(int mode, int& outWidth, int& outHeight)
{
    const Ps2VideoSpec spec = resolveVideoSpec(mode, detectPalRegion());
    outWidth = spec.width;
    outHeight = spec.height;
}

int currentVideoOutputMode()
{
    return s_videoOutputMode;
}

bool applyVideoOutputMode(int mode)
{
    const int clamped = static_cast<int>(VideoOutputMode::clamp(mode));
    s_videoOutputMode = clamped;
    if (!gsGlobal)
        return false;

    const Ps2VideoSpec spec = resolveVideoSpec(clamped, detectPalRegion());
    if (gsGlobal->Mode == spec.mode &&
        gsGlobal->Interlace == spec.interlace &&
        gsGlobal->Field == spec.field &&
        gsGlobal->Width == spec.width &&
        gsGlobal->Height == spec.height)
    {
        return false;
    }

    ps2_draw_2d_flush_pending();
    ps2_render_release_path1();
    dmaKit_wait_fast();
    if (gsGlobal->Os_Queue != nullptr)
        gsKit_queue_reset(gsGlobal->Os_Queue);
    if (gsGlobal->Per_Queue != nullptr)
        gsKit_queue_reset(gsGlobal->Per_Queue);

    ps2_texture_reset_vram();
    programGsScreen(spec);

    for (int buffer = 0; buffer < 2; ++buffer)
    {
        gsKit_clear(gsGlobal, GS_SETREG_RGBAQ(0, 0, 0, 0x80, 0));
        gsKit_queue_exec(gsGlobal);
        gsKit_sync_flip(gsGlobal);
        gsKit_queue_reset(gsGlobal->Os_Queue);
    }

    ps2_gs_state_invalidate_after_clear();
    ps2_render_invalidate_framebuffer_state();
    ps2_viewport_reset_base();
    Ps2Pointer::clampToScreen();

    MC_LOG_INFO("render", "[PS2] video output switched: mode=%d (%dx%d)\n",
                clamped, spec.width, spec.height);
    return true;
}

GSGLOBAL* context()
{
    return gsGlobal;
}

int width()
{
    return gsGlobal ? static_cast<int>(gsGlobal->Width) : PS2_FB_WIDTH;
}

int height()
{
    return gsGlobal ? static_cast<int>(gsGlobal->Height) : PS2_FB_HEIGHT;
}

bool isPal()
{
    return gsGlobal && gsGlobal->Mode == GS_MODE_PAL;
}

} // namespace Ps2Graphics

#endif // PS2_PLATFORM
