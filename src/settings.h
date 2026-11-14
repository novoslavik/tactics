#pragma once
// Settings kept between launches, in SDL's per-user folder (on Windows %APPDATA%\Tactics\,
// on Linux ~/.local/share/Tactics/) as plain key=value text.

struct Settings {
    float musicVolume = 0.7f;
    bool musicMuted = false;
    bool fullscreen = false;
};

bool settings_load(Settings& s);  // false if there is no file yet; missing keys keep their defaults
void settings_save(const Settings& s);
