// Audio output through an SDL3 audio stream: 44.1 kHz stereo float. SDL calls back from its
// own audio thread whenever the device needs more data; we synthesize exactly that much.
#include <SDL3/SDL.h>

#include <atomic>
#include <vector>

#include "audio.h"
#include "music.h"

namespace {

constexpr int RATE = 44100;

SDL_AudioStream* g_stream = nullptr;
Music* g_music = nullptr;
std::vector<float> g_mix;  // only touched on the audio thread
std::atomic<bool> g_muted{false};
std::atomic<float> g_volume{0.7f};
std::atomic<int> g_track{TRACK_TITLE};

void SDLCALL feed(void*, SDL_AudioStream* stream, int additionalBytes, int) {
    int frames = additionalBytes / (int)(2 * sizeof(float));
    if (frames <= 0) return;
    if ((int)g_mix.size() < frames * 2) g_mix.resize((size_t)frames * 2);
    music_set_track(g_music, g_track.load());
    music_render(g_music, g_mix.data(), frames, g_muted ? 0.0f : g_volume.load());
    SDL_PutAudioStreamData(stream, g_mix.data(), frames * 2 * (int)sizeof(float));
}

}  // namespace

bool audio_init(uint32_t seed) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
    g_music = music_create(seed, RATE);
    const SDL_AudioSpec spec = {SDL_AUDIO_F32, 2, RATE};
    g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, nullptr);
    if (!g_stream) {
        music_destroy(g_music);
        g_music = nullptr;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    SDL_ResumeAudioStreamDevice(g_stream);
    return true;
}

void audio_shutdown() {
    if (!g_stream) return;
    SDL_DestroyAudioStream(g_stream);  // also closes the device and stops the callback
    g_stream = nullptr;
    music_destroy(g_music);
    g_music = nullptr;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

bool audio_available() { return g_stream != nullptr; }
void audio_set_volume(float v) { g_volume = v < 0 ? 0 : (v > 1 ? 1 : v); }
float audio_volume() { return g_volume; }
void audio_set_muted(bool muted) { g_muted = muted; }
bool audio_muted() { return g_muted; }
void audio_set_track(int track) { g_track = track == AUDIO_TRACK_GAME ? TRACK_GAME : TRACK_TITLE; }
