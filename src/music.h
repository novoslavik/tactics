#pragma once
// Procedural soundtrack: an endless piece of music composed and synthesized on the fly.
// No audio files. Platform-independent; the audio backend calls music_render() from
// its own thread.
#include <cstdint>

struct Music;

enum MusicTrack { TRACK_TITLE = 0, TRACK_GAME = 1 };

Music* music_create(uint32_t seed, int sampleRate);  // starts on TRACK_TITLE
void music_destroy(Music* m);

// Switches tracks with a ~3 second crossfade. Call from the thread that renders.
// The title theme is a composed orchestral piece that loops; the game music is generative.
void music_set_track(Music* m, int track);

// Renders `frames` interleaved stereo samples (L, R, L, R, ...) in [-1, 1].
// `volume` is 0..1; changes are smoothed, so muting fades out instead of clicking.
void music_render(Music* m, float* out, int frames, float volume);
