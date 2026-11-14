#pragma once
// Audio output. Plays the procedural soundtrack (music.h) on SDL's audio thread.
#include <cstdint>

bool audio_init(uint32_t seed);  // false if there is no audio device; the game then runs silent
void audio_shutdown();
bool audio_available();

void audio_set_volume(float v);  // 0..1
float audio_volume();
void audio_set_muted(bool muted);
bool audio_muted();

// Which music plays: the title theme or the in-game music (crossfaded).
enum { AUDIO_TRACK_TITLE = 0, AUDIO_TRACK_GAME = 1 };
void audio_set_track(int track);
