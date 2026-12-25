#pragma once

#include "session.h"

class Menu : public mist::Scene {
public:
    explicit Menu(Session& session) : session_(session) {}

    void init(mist::Engine& engine) override;
    void update(mist::Engine& engine) override;
    void draw(mist::Engine& engine, float alpha) override;

private:
    Session& session_;
    float time_ = 0;
};
