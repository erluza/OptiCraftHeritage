#pragma once

#ifdef PS2_PLATFORM

// Independent user music stream (PS2 Music Player mod, OCH-EX parity).
// Supports MP3 (libmad) and 8/16-bit PCM WAV, resampled to 44.1 kHz stereo
// and streamed through audsrv alongside the game's ADPCM sound effects.
namespace Ps2UserMusic
{
bool play(const char *path);
void stop();
void pause(bool paused);
bool active();
bool paused();
bool finished();
bool playing();
unsigned int positionMs();
unsigned int durationMs();
void seekMs(unsigned int ms);
void setVolume(float volume);
float getVolume();
void setBusVolume(float volume);
float getBusVolume();
}

#endif // PS2_PLATFORM
