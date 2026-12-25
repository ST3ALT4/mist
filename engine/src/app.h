#pragma once

#include <SDL3/SDL.h>

// SDL's callback entry points, forwarded from entry.cpp. Callbacks rather than a
// main loop because mobile systems own the loop.
namespace mist::app {
SDL_AppResult init(void** state, int argc, char** argv);
SDL_AppResult iterate(void* state);
SDL_AppResult event(void* state, SDL_Event* event);
void quit(void* state);
} // namespace mist::app
