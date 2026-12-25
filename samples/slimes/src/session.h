// What all scenes share. Lives in the Game, as long as it runs.
#pragma once

#include <mist/mist.h>

struct Session {
    int gems = 0;
    // Loaded from the engine, not from a scene, so they stay loaded.
    mist::Texture hero, slime, items;
    mist::Clip gem;
    mist::Sound pick, hurt, jump;
};
