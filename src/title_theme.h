#pragma once
// Title theme: a short composed orchestral overture ("the journey begins"), synthesized live.
// Strings, French horns, harp, timpani and cymbals in a concert-hall reverb. Loops seamlessly.
#include <cstdint>

struct TitleTheme;

constexpr float TITLE_THEME_BPM = 66.0f;  // 32 bars of 4/4: about 116 seconds per loop

TitleTheme* title_theme_create(int sampleRate);
void title_theme_destroy(TitleTheme* t);
// Adds nothing else: writes `frames` interleaved stereo samples, before master gain and clipping.
void title_theme_render(TitleTheme* t, float* out, int frames);
