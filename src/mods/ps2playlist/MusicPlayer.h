#pragma once

#ifdef PS2_PLATFORM

class Minecraft;

// PS2 Music Player state and controls, ported 1:1 from OCH-EX's
// src/mods/music_player.cpp (playlist, loop, shuffle, volume, seek, config).
namespace MusicPlayer
{
void init(Minecraft *mc);
void tick();
void refreshLibrary();
int trackCount();
const char *trackLabel(int i);
const char *trackFile(int i);
int selectedIndex();
void setSelectedIndex(int i);
int currentIndex();

bool active();
bool playing();
bool paused();
bool finished();
unsigned int positionMs();
unsigned int durationMs();

int loopMode(); // 0 Off, 1 Playlist, 2 Song
const char *loopName();
void cycleLoop();
bool shuffle();
void toggleShuffle();
int volume(); // 0..10
void changeVolume(int delta);

void playSelected();
void togglePlayPause();
void stopPlayback();
void nextTrack();
void prevTrack();
void seekByMs(int deltaMs);
const char *statusText();

bool openedDirect();
void setOpenedDirect(bool v);

// Stops the backend when the mod is disabled (keeps the OCH-EX state).
void onModDisabled();
}

#endif // PS2_PLATFORM
