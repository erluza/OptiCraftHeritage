#include "platform/VideoOutputModePolicy.h"

#include <cstdlib>
#include <iostream>

#define EXPECT_TRUE(cond) \
    do \
    { \
        if (!(cond)) \
        { \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": " #cond << "\n"; \
            return 1; \
        } \
    } while (0)

#define EXPECT_EQ(a, b) \
    do \
    { \
        if ((a) != (b)) \
        { \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ \
                      << ": expected " << (b) << ", got " << (a) << "\n"; \
            return 1; \
        } \
    } while (0)

int main()
{
    // Clamping invalid persisted values safely restores Default (0).
    EXPECT_EQ(VideoOutputMode::clamp(-1, false), VideoOutputMode::Default);
    EXPECT_EQ(VideoOutputMode::clamp(0, false), VideoOutputMode::Default);
    EXPECT_EQ(VideoOutputMode::clamp(1, false), VideoOutputMode::Worst);
    EXPECT_EQ(VideoOutputMode::clamp(2, false), VideoOutputMode::Best);
    EXPECT_EQ(VideoOutputMode::clamp(3, false), VideoOutputMode::Default);
    EXPECT_EQ(VideoOutputMode::clamp(4, false), VideoOutputMode::Min128);
    EXPECT_EQ(VideoOutputMode::clamp(5, false), VideoOutputMode::Min64);
    EXPECT_EQ(VideoOutputMode::clamp(99, false), VideoOutputMode::Default);
    EXPECT_EQ(VideoOutputMode::clamp(VideoOutputMode::HD1080i, true), VideoOutputMode::HD1080i);

    EXPECT_EQ(VideoOutputMode::stopCount(false), 5);
    EXPECT_EQ(VideoOutputMode::stopCount(true), 6);

    // Left-to-right ladder:
    //   PC (5 stops):  64x64 -> 128x128 -> Worst -> Default -> Max
    //   PS2 (6 stops): 64x64 -> 128x128 -> Worst -> Default -> 480p -> 1080i
    EXPECT_EQ(VideoOutputMode::sliderIndexFromMode(VideoOutputMode::Min64, false), 0);
    EXPECT_EQ(VideoOutputMode::sliderIndexFromMode(VideoOutputMode::Min128, false), 1);
    EXPECT_EQ(VideoOutputMode::sliderIndexFromMode(VideoOutputMode::Worst, false), 2);
    EXPECT_EQ(VideoOutputMode::sliderIndexFromMode(VideoOutputMode::Default, false), 3);
    EXPECT_EQ(VideoOutputMode::sliderIndexFromMode(VideoOutputMode::Best, false), 4);

    EXPECT_EQ(VideoOutputMode::sliderIndexFromMode(VideoOutputMode::Min64, true), 0);
    EXPECT_EQ(VideoOutputMode::sliderIndexFromMode(VideoOutputMode::Min128, true), 1);
    EXPECT_EQ(VideoOutputMode::sliderIndexFromMode(VideoOutputMode::Worst, true), 2);
    EXPECT_EQ(VideoOutputMode::sliderIndexFromMode(VideoOutputMode::Default, true), 3);
    EXPECT_EQ(VideoOutputMode::sliderIndexFromMode(VideoOutputMode::Best, true), 4);
    EXPECT_EQ(VideoOutputMode::sliderIndexFromMode(VideoOutputMode::HD1080i, true), 5);

    // Slider fractions round to the expected stops.
    EXPECT_EQ(VideoOutputMode::modeFromSliderFraction(0.0f, true), VideoOutputMode::Min64);
    EXPECT_EQ(VideoOutputMode::modeFromSliderFraction(0.20f, true), VideoOutputMode::Min128);
    EXPECT_EQ(VideoOutputMode::modeFromSliderFraction(0.40f, true), VideoOutputMode::Worst);
    EXPECT_EQ(VideoOutputMode::modeFromSliderFraction(0.60f, true), VideoOutputMode::Default);
    EXPECT_EQ(VideoOutputMode::modeFromSliderFraction(0.80f, true), VideoOutputMode::Best);
    EXPECT_EQ(VideoOutputMode::modeFromSliderFraction(1.0f, true), VideoOutputMode::HD1080i);

    EXPECT_EQ(VideoOutputMode::modeFromSliderFraction(0.0f, false), VideoOutputMode::Min64);
    EXPECT_EQ(VideoOutputMode::modeFromSliderFraction(0.25f, false), VideoOutputMode::Min128);
    EXPECT_EQ(VideoOutputMode::modeFromSliderFraction(0.50f, false), VideoOutputMode::Worst);
    EXPECT_EQ(VideoOutputMode::modeFromSliderFraction(0.75f, false), VideoOutputMode::Default);
    EXPECT_EQ(VideoOutputMode::modeFromSliderFraction(1.0f, false), VideoOutputMode::Best);

    // Cycling wraps forward and backward across the active ladder.
    EXPECT_EQ(VideoOutputMode::cycle(VideoOutputMode::Min64, 1, false), VideoOutputMode::Min128);
    EXPECT_EQ(VideoOutputMode::cycle(VideoOutputMode::Min128, 1, false), VideoOutputMode::Worst);
    EXPECT_EQ(VideoOutputMode::cycle(VideoOutputMode::Default, 1, false), VideoOutputMode::Best);
    EXPECT_EQ(VideoOutputMode::cycle(VideoOutputMode::Best, 1, false), VideoOutputMode::Min64);
    EXPECT_EQ(VideoOutputMode::cycle(VideoOutputMode::Min64, -1, false), VideoOutputMode::Best);
    EXPECT_EQ(VideoOutputMode::cycle(VideoOutputMode::Best, 1, true), VideoOutputMode::HD1080i);
    EXPECT_EQ(VideoOutputMode::cycle(VideoOutputMode::HD1080i, 1, true), VideoOutputMode::Min64);

    // Option labels show Resolution: <WxH> or <Term (WxH)>.
    EXPECT_EQ(VideoOutputMode::formatOptionLabel("Resolution: ", VideoOutputMode::Min64, 64, 64, true),
              std::string("Resolution: 64x64"));
    EXPECT_EQ(VideoOutputMode::formatOptionLabel("Resolution: ", VideoOutputMode::Min128, 128, 128, true),
              std::string("Resolution: 128x128"));
    EXPECT_EQ(VideoOutputMode::formatOptionLabel("Resolution: ", VideoOutputMode::Worst, 256, 224, true),
              std::string("Resolution: 256x224"));
    EXPECT_EQ(VideoOutputMode::formatOptionLabel("Resolution: ", VideoOutputMode::Default, 640, 512, true),
              std::string("Resolution: Default (640x512)"));
    EXPECT_EQ(VideoOutputMode::formatOptionLabel("Resolution: ", VideoOutputMode::Best, 704, 480, true),
              std::string("Resolution: 480p (704x480)"));
    EXPECT_EQ(VideoOutputMode::formatOptionLabel("Resolution: ", VideoOutputMode::HD1080i, 640, 540, true),
              std::string("Resolution: 1080i (640x540)"));
    EXPECT_EQ(VideoOutputMode::formatOptionLabel("Resolution: ", VideoOutputMode::Default, 854, 480, false),
              std::string("Resolution: Default (854x480)"));
    EXPECT_EQ(VideoOutputMode::formatOptionLabel("Resolution: ", VideoOutputMode::Best, 1920, 1080, false),
              std::string("Resolution: Max (1920x1080)"));

    // Main Menu secret reset hold fires once after kHoldTicksThreshold ticks,
    // stays latched while still held, and resets cleanly when released.
    VideoResetComboTracker tracker;
    for (int_t t = 0; t < VideoResetComboTracker::kHoldTicksThreshold - 1; ++t)
        EXPECT_TRUE(!tracker.tick(true));

    // Releasing early cancels the partial hold.
    EXPECT_TRUE(!tracker.tick(false));
    EXPECT_EQ(tracker.getHeldTicks(), 0);

    // Full hold triggers once at threshold.
    for (int_t t = 0; t < VideoResetComboTracker::kHoldTicksThreshold - 1; ++t)
        EXPECT_TRUE(!tracker.tick(true));
    EXPECT_TRUE(tracker.tick(true));

    // Continuing to hold must not spam resets every frame.
    EXPECT_TRUE(!tracker.tick(true));
    EXPECT_TRUE(!tracker.tick(true));

    // Releasing allows a subsequent hold to trigger again.
    EXPECT_TRUE(!tracker.tick(false));
    for (int_t t = 0; t < VideoResetComboTracker::kHoldTicksThreshold - 1; ++t)
        EXPECT_TRUE(!tracker.tick(true));
    EXPECT_TRUE(tracker.tick(true));

    // Normalized canvas dimensions keep Default GUI scale & framing across lower/higher modes.
    {
        int_t w = 0;
        int_t h = 0;
        // PS2 (alwaysNormalize=true): 64x64, 128x128, 256x224, 480p, 1080i -> 640x448.
        VideoOutputMode::resolveNormalizedCanvasDimensions(64, 64, 640, 448,
            VideoOutputMode::Min64, true, false, false, w, h);
        EXPECT_EQ(w, 640);
        EXPECT_EQ(h, 448);

        VideoOutputMode::resolveNormalizedCanvasDimensions(128, 128, 640, 448,
            VideoOutputMode::Min128, true, false, false, w, h);
        EXPECT_EQ(w, 640);
        EXPECT_EQ(h, 448);

        VideoOutputMode::resolveNormalizedCanvasDimensions(256, 224, 640, 448,
            VideoOutputMode::Worst, true, false, false, w, h);
        EXPECT_EQ(w, 640);
        EXPECT_EQ(h, 448);

        VideoOutputMode::resolveNormalizedCanvasDimensions(704, 480, 640, 448,
            VideoOutputMode::Best, true, false, false, w, h);
        EXPECT_EQ(w, 640);
        EXPECT_EQ(h, 448);

        VideoOutputMode::resolveNormalizedCanvasDimensions(640, 540, 640, 448,
            VideoOutputMode::HD1080i, true, false, false, w, h);
        EXPECT_EQ(w, 640);
        EXPECT_EQ(h, 448);

        // PS2 split-screen keeps half of Default (e.g. 1080i 640x270 -> 640x224 horizontal, 320x448 vertical).
        VideoOutputMode::resolveNormalizedCanvasDimensions(640, 270, 640, 448,
            VideoOutputMode::HD1080i, true, true, false, w, h);
        EXPECT_EQ(w, 640);
        EXPECT_EQ(h, 224);

        VideoOutputMode::resolveNormalizedCanvasDimensions(320, 540, 640, 448,
            VideoOutputMode::HD1080i, true, true, true, w, h);
        EXPECT_EQ(w, 320);
        EXPECT_EQ(h, 448);

        // PC (alwaysNormalize=false): non-Default modes normalize to 854x480; Default manual resize keeps physical.
        VideoOutputMode::resolveNormalizedCanvasDimensions(64, 64, 854, 480,
            VideoOutputMode::Min64, false, false, false, w, h);
        EXPECT_EQ(w, 854);
        EXPECT_EQ(h, 480);

        VideoOutputMode::resolveNormalizedCanvasDimensions(128, 128, 854, 480,
            VideoOutputMode::Min128, false, false, false, w, h);
        EXPECT_EQ(w, 854);
        EXPECT_EQ(h, 480);

        VideoOutputMode::resolveNormalizedCanvasDimensions(320, 240, 854, 480,
            VideoOutputMode::Worst, false, false, false, w, h);
        EXPECT_EQ(w, 854);
        EXPECT_EQ(h, 480);

        VideoOutputMode::resolveNormalizedCanvasDimensions(1920, 1080, 854, 480,
            VideoOutputMode::Best, false, false, false, w, h);
        EXPECT_EQ(w, 854);
        EXPECT_EQ(h, 480);

        VideoOutputMode::resolveNormalizedCanvasDimensions(1280, 720, 854, 480,
            VideoOutputMode::Default, false, false, false, w, h);
        EXPECT_EQ(w, 1280);
        EXPECT_EQ(h, 720);
    }

    std::cout << "VideoOutputModeTests passed\n";
    return 0;
}
