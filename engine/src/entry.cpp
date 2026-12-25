#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL_main.h>

#include "app.h"

SDL_AppResult SDL_AppInit(void** state, int argc, char** argv) { return mist::app::init(state, argc, argv); }
SDL_AppResult SDL_AppIterate(void* state) { return mist::app::iterate(state); }
SDL_AppResult SDL_AppEvent(void* state, SDL_Event* event) { return mist::app::event(state, event); }
void SDL_AppQuit(void* state, SDL_AppResult) { mist::app::quit(state); }
