// Turns SDL's events into Input and tells the UI about the window.
#pragma once

#include <mist/mist.h>

#include <SDL3/SDL.h>

namespace mist {

void handle_input(Engine& engine, SDL_Window* window, const SDL_Event& event);
// Ends every press, touch and key, as if nothing were held.
void release_input(Engine& engine);

// Around each Scene::update.
void begin_update(Engine& engine);
void end_update(Engine& engine);

// Before each frame: takes in the window's size and safe area.
// `seconds` have passed since the last one.
void begin_ui(Engine& engine, SDL_Window* window, float seconds);

} // namespace mist
