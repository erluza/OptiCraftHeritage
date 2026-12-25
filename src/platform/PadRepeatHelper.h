#pragma once

namespace PadRepeatHelper
{
/// Computes a stepped directional delta (-1, 0, or +1) from newly latched press
/// edges and currently held bits using an initial hold delay and steady repeat
/// interval. Both directions held simultaneously return 0 so chords never fight.
inline int stepDirectionalRepeat(bool prevPressed, bool nextPressed,
                                 bool prevHeld, bool nextHeld,
                                 int nowMs, int &nextRepeatMs,
                                 int delayMs = 250, int intervalMs = 140)
{
    int dir = 0;
    if (prevPressed && !nextPressed)
        dir = -1;
    else if (nextPressed && !prevPressed)
        dir = 1;

    const bool heldSingle = (prevHeld != nextHeld);
    if (dir != 0)
    {
        if (heldSingle)
            nextRepeatMs = nowMs + delayMs;
        return dir;
    }

    if (heldSingle && nowMs >= nextRepeatMs)
    {
        nextRepeatMs = nowMs + intervalMs;
        return prevHeld ? -1 : 1;
    }
    return 0;
}
} // namespace PadRepeatHelper
