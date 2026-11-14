#include "settings.h"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <cstring>
#include <string>

namespace {

std::string settings_path() {
    char* dir = SDL_GetPrefPath("", "Tactics");  // creates the folder if needed
    if (!dir) return "";
    std::string path = std::string(dir) + "settings.ini";
    SDL_free(dir);
    return path;
}

}  // namespace

bool settings_load(Settings& s) {
    std::string path = settings_path();
    if (path.empty()) return false;
    size_t size = 0;
    char* text = (char*)SDL_LoadFile(path.c_str(), &size);  // NUL-terminated
    if (!text) return false;
    for (char* line = text; line && *line;) {
        char* next = std::strchr(line, '\n');
        if (next) *next++ = 0;
        if (char* eq = std::strchr(line, '=')) {
            *eq = 0;
            const char *key = line, *val = eq + 1;
            if (!std::strcmp(key, "music_volume"))
                s.musicVolume = (float)std::atof(val);
            else if (!std::strcmp(key, "music_muted"))
                s.musicMuted = std::atoi(val) != 0;
            else if (!std::strcmp(key, "fullscreen"))
                s.fullscreen = std::atoi(val) != 0;
        }
        line = next;
    }
    SDL_free(text);
    if (!(s.musicVolume >= 0.0f && s.musicVolume <= 1.0f)) s.musicVolume = 0.7f;
    return true;
}

void settings_save(const Settings& s) {
    std::string path = settings_path();
    if (path.empty()) return;
    char buf[256];
    int n = SDL_snprintf(buf, sizeof buf, "music_volume=%.2f\nmusic_muted=%d\nfullscreen=%d\n", s.musicVolume,
                         s.musicMuted ? 1 : 0, s.fullscreen ? 1 : 0);
    SDL_SaveFile(path.c_str(), buf, (size_t)n);
}
