// What is in a level: plain data, functions that put it together, and functions that move it.
#pragma once

#include "session.h"

struct Health {
    static constexpr int kMost = 3;
    int points = kMost;
    float safe_for = 0; // seconds until it can be hurt again
};
struct Patrol {
    mist::vec3 from, to;
    float speed = 2;
};
struct Gem {};
struct Slime {};

mist::Entity spawn_hero(mist::World& world, const Session& session, mist::vec3 at);
mist::Entity spawn_slime(mist::World& world, const Session& session, const Patrol& patrol);
mist::Entity spawn_gem(mist::World& world, const Session& session, mist::vec3 at);

// Everything that patrols walks to and fro.
void patrol(mist::World& world, float time);
