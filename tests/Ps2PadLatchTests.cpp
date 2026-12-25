#include <cstdio>

#include "platform/PadRepeatHelper.h"
#include "ps2/input/Ps2PadState.h"

namespace
{
int g_failures = 0;

#define CHECK(cond)                                                     \
    do                                                                  \
    {                                                                   \
        if (!(cond))                                                    \
        {                                                               \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                               \
        }                                                               \
    } while (0)
} // namespace

int main()
{
    ps2PadDisconnect(0);
    ps2PadClearLatchedPressed(0);

    // Frame 1: player taps L2 and Cross on a render frame between 20 Hz ticks.
    ps2PadUpdateSnapshot(0, true, 0.0f, 0.0f, 0.0f, 0.0f,
                         static_cast<unsigned short>(PS2_PAD_L2 | PS2_PAD_CROSS),
                         static_cast<unsigned short>(PS2_PAD_L2 | PS2_PAD_CROSS), 0);

    // Frame 2: next render frame before tick runs -- raw snapshot pressed clears to 0,
    // plus an intervening D-pad press occurs.
    ps2PadUpdateSnapshot(0, true, 0.0f, 0.0f, 0.0f, 0.0f,
                         PS2_PAD_RIGHT, PS2_PAD_RIGHT,
                         static_cast<unsigned short>(PS2_PAD_L2 | PS2_PAD_CROSS));

    // Frame 3: another render frame with no new edges before tick runs.
    ps2PadUpdateSnapshot(0, true, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, PS2_PAD_RIGHT);

    // Raw snapshot lost all earlier presses by frame 3.
    CHECK(ps2PadGetSnapshot(0).pressed == 0);

    // Latched consume preserves L2, Cross, and Right for the tick consumer, then clears.
    const unsigned short consumed = ps2PadConsumePressed(0);
    CHECK((consumed & PS2_PAD_L2) != 0);
    CHECK((consumed & PS2_PAD_CROSS) != 0);
    CHECK((consumed & PS2_PAD_RIGHT) != 0);
    CHECK(ps2PadConsumePressed(0) == 0);

    // Masked consume clears only requested bits (e.g. text/container nav), preserving L2/R2.
    ps2PadUpdateSnapshot(0, true, 0.0f, 0.0f, 0.0f, 0.0f,
                         static_cast<unsigned short>(PS2_PAD_L2 | PS2_PAD_CROSS),
                         static_cast<unsigned short>(PS2_PAD_L2 | PS2_PAD_CROSS), 0);
    const unsigned short textOnly = ps2PadConsumePressedMask(
        0, static_cast<unsigned short>(PS2_PAD_CROSS | PS2_PAD_UP | PS2_PAD_DOWN));
    CHECK(textOnly == PS2_PAD_CROSS);
    const unsigned short triggersOnly = ps2PadConsumePressedMask(
        0, static_cast<unsigned short>(PS2_PAD_L2 | PS2_PAD_R2));
    CHECK(triggersOnly == PS2_PAD_L2);
    CHECK(ps2PadConsumePressed(0) == 0);

    // PadRepeatHelper fires once on tap, respects delay, then repeats smoothly.
    int nextRepeat = 0;
    CHECK(PadRepeatHelper::stepDirectionalRepeat(false, true, false, true, 1000, nextRepeat, 250, 140) == 1);
    CHECK(PadRepeatHelper::stepDirectionalRepeat(false, false, false, true, 1100, nextRepeat, 250, 140) == 0);
    CHECK(PadRepeatHelper::stepDirectionalRepeat(false, false, false, true, 1250, nextRepeat, 250, 140) == 1);
    CHECK(PadRepeatHelper::stepDirectionalRepeat(false, false, false, true, 1300, nextRepeat, 250, 140) == 0);
    CHECK(PadRepeatHelper::stepDirectionalRepeat(false, false, false, true, 1390, nextRepeat, 250, 140) == 1);
    // Chord holding both directions never steals a single-side repeat.
    CHECK(PadRepeatHelper::stepDirectionalRepeat(false, false, true, true, 1500, nextRepeat, 250, 140) == 0);

    // Analog menu latch merges cleanly with button edges (e.g. R2 + left stick).
    ps2PadUpdateSnapshot(0, true, 0.8f, 0.0f, 0.0f, 0.0f, PS2_PAD_R2, PS2_PAD_R2, 0);
    ps2PadLatchPressed(0, PS2_PAD_UP);
    const unsigned short merged = ps2PadConsumePressed(0);
    CHECK(merged == static_cast<unsigned short>(PS2_PAD_R2 | PS2_PAD_UP));
    CHECK(ps2PadConsumePressed(0) == 0);

    if (g_failures == 0)
        std::printf("Ps2PadLatchTests: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
