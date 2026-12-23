#include <cstdio>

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
