#pragma once
#include "platform.h"

// Called once after the OpenGL context exists. `dataDir` ends with a path separator.
// Returns false on fatal error; `error` then says what went wrong.
bool game_init(const Input& in, const char* dataDir, const char** error);

// Called every frame: handles input, updates, renders.
void game_frame(const Input& in, PlatformRequests& req);

// Called once before exit, while the OpenGL context still exists.
void game_shutdown();
