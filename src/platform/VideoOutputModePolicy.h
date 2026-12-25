#pragma once

#include "java/Type.h"
#include "platform/PlatformConfig.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

namespace VideoOutputMode
{
enum Mode : int_t
{
    Default = 0,
    Worst = 1,
    Best = 2,
    HD1080i = 3,
    Min128 = 4,
    Min64 = 5,
    Count = 6
};

#if PLATFORM_PS2
inline constexpr bool kPlatformSupports1080i = true;
#else
inline constexpr bool kPlatformSupports1080i = false;
#endif

namespace detail
{
// Left-to-right slider ladder:
//   PS2: 64x64 -> 128x128 -> 256x224 -> Default -> 480p -> 1080i
//   PC:  64x64 -> 128x128 -> 320x240 -> Default -> Max
inline constexpr std::array<int_t, 6> kPs2Order = {
    Min64, Min128, Worst, Default, Best, HD1080i
};
inline constexpr std::array<int_t, 5> kPcOrder = {
    Min64, Min128, Worst, Default, Best
};
} // namespace detail

inline int_t stopCount(bool allow1080i = kPlatformSupports1080i)
{
    return static_cast<int_t>(allow1080i ? detail::kPs2Order.size() : detail::kPcOrder.size());
}

inline int_t modeFromSliderIndex(int_t index, bool allow1080i = kPlatformSupports1080i)
{
    const int_t maxIdx = stopCount(allow1080i) - 1;
    const std::size_t safeIdx = static_cast<std::size_t>(
        index < 0 ? 0 : (index > maxIdx ? maxIdx : index));
    return allow1080i ? detail::kPs2Order[safeIdx] : detail::kPcOrder[safeIdx];
}

inline int_t sliderIndexFromMode(int_t mode, bool allow1080i = kPlatformSupports1080i)
{
    const int_t count = stopCount(allow1080i);
    for (int_t i = 0; i < count; ++i)
    {
        if (modeFromSliderIndex(i, allow1080i) == mode)
            return i;
    }
    for (int_t i = 0; i < count; ++i)
    {
        if (modeFromSliderIndex(i, allow1080i) == Default)
            return i;
    }
    return 0;
}

inline int_t clamp(int_t mode, bool allow1080i = kPlatformSupports1080i)
{
    return modeFromSliderIndex(sliderIndexFromMode(mode, allow1080i), allow1080i);
}

inline int_t cycle(int_t mode, int_t delta, bool allow1080i = kPlatformSupports1080i)
{
    const int_t count = stopCount(allow1080i);
    const int_t idx = sliderIndexFromMode(mode, allow1080i);
    int_t nextIdx = (idx + delta) % count;
    if (nextIdx < 0)
        nextIdx += count;
    return modeFromSliderIndex(nextIdx, allow1080i);
}

inline float_t sliderStep(bool allow1080i = kPlatformSupports1080i)
{
    const int_t gaps = stopCount(allow1080i) - 1;
    return gaps > 0 ? (1.0f / static_cast<float_t>(gaps)) : 1.0f;
}

inline float_t sliderFractionFromMode(int_t mode, bool allow1080i = kPlatformSupports1080i)
{
    const int_t gaps = stopCount(allow1080i) - 1;
    if (gaps <= 0)
        return 0.0f;
    return static_cast<float_t>(sliderIndexFromMode(mode, allow1080i)) /
        static_cast<float_t>(gaps);
}

inline int_t modeFromSliderFraction(float_t value, bool allow1080i = kPlatformSupports1080i)
{
    const float_t clamped = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
    const int_t gaps = stopCount(allow1080i) - 1;
    const int_t stop = static_cast<int_t>(clamped * static_cast<float_t>(gaps) + 0.5f);
    return modeFromSliderIndex(stop, allow1080i);
}

inline const char *modeName(int_t mode, bool ps2Labels = kPlatformSupports1080i)
{
    switch (clamp(mode, true))
    {
    case Min64:
    case Min128:
    case Worst:
        return "";
    case Best:
        return ps2Labels ? "480p" : "Max";
    case HD1080i:
        return "1080i";
    case Default:
    default:
        return "Default";
    }
}

inline std::string formatOptionLabel(const std::string &prefix, int_t mode, int_t width, int_t height,
    bool ps2Labels = kPlatformSupports1080i)
{
    const int_t safeW = width > 0 ? width : 0;
    const int_t safeH = height > 0 ? height : 0;
    const std::string res = std::to_string(safeW) + "x" + std::to_string(safeH);
    const char *tag = modeName(mode, ps2Labels);
    if (tag[0] == '\0')
        return prefix + res;
    return prefix + tag + " (" + res + ")";
}

// Normalizes the logical GUI/aspect input size to the platform's Default video
// output dimensions so lower (64x64, 128x128, Worst) and higher (480p, 1080i,
// Max) modes preserve the exact same logical GUI scale and framing as Default.
inline void resolveNormalizedCanvasDimensions(int_t physicalW, int_t physicalH,
    int_t defaultW, int_t defaultH, int_t activeMode, bool alwaysNormalize,
    bool isSplitScreen, bool verticalSplit, int_t &outW, int_t &outH)
{
    const int_t safeW = physicalW > 0 ? physicalW : 1;
    const int_t safeH = physicalH > 0 ? physicalH : 1;
    const bool useDefault = defaultW > 0 && defaultH > 0 &&
        (alwaysNormalize || clamp(activeMode) != Default);
    if (!useDefault)
    {
        outW = safeW;
        outH = safeH;
        return;
    }

    if (isSplitScreen)
    {
        outW = verticalSplit ? std::max<int_t>(1, defaultW / 2) : defaultW;
        outH = verticalSplit ? defaultH : std::max<int_t>(1, defaultH / 2);
    }
    else
    {
        outW = defaultW;
        outH = defaultH;
    }
}
}

// Tracks a sustained blind-safe controller/hotkey hold and fires once per hold
// after kHoldTicksThreshold consecutive held ticks.
class VideoResetComboTracker
{
public:
    static constexpr int_t kHoldTicksThreshold = 15;

    bool tick(bool comboHeld)
    {
        if (!comboHeld)
        {
            heldTicks = 0;
            triggeredThisHold = false;
            return false;
        }
        if (triggeredThisHold)
            return false;
        if (heldTicks < kHoldTicksThreshold)
            ++heldTicks;
        if (heldTicks >= kHoldTicksThreshold)
        {
            triggeredThisHold = true;
            return true;
        }
        return false;
    }

    void reset()
    {
        heldTicks = 0;
        triggeredThisHold = false;
    }

    int_t getHeldTicks() const { return heldTicks; }

private:
    int_t heldTicks = 0;
    bool triggeredThisHold = false;
};
