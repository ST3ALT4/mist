#pragma once

#include <mist/mist.h>

class Level : public mist::Scene {
public:
    void init(mist::Engine& engine) override;
    void update(mist::Engine& engine) override;
    void draw(mist::Engine& engine, float alpha) override;

private:
    mist::Entity hero_;
};
