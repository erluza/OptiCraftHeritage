#pragma once

// Shared state between TourmalineSmpMod and the PS2 input mapper. The mapper
// only reserves L1+R2 while the mod is enabled and a multiplayer session is
// actually active, so singleplayer controls never change.
namespace TourmalineSmpMode
{
void setChordEnabled(bool enabled);
bool chordEnabled();
}
