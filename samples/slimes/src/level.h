#pragma once

#include "session.h"

class Level : public mist::Scene {
public:
    // Whatever Engine::go_to was given arrives here.
    Level(Session& session, int number) : session_(session), number_(number) {}

    void init(mist::Engine& engine) override;
    void update(mist::Engine& engine) override;
    void draw(mist::Engine& engine, float alpha) override;

private:
    void handle_touches(mist::Engine& engine);

    Session& session_;
    int number_; // from 1
    mist::Entity hero_;
    float time_ = 0;
    int left_ = 0; // gems
    bool paused_ = false;
};
