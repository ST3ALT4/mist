#include <mist/animation.h>

#include "internal.h"
#include "test.h"

#include <glm/gtc/constants.hpp>

using namespace mist;

namespace {
constexpr float dt = 1.0f / 60.0f;

Clip clip(int frames, bool loop, float fps = 10) {
    return {.texture = {7}, .frames = grid_frames(frames, 1, 0, frames), .fps = fps, .loop = loop};
}
} // namespace

TEST(grid_frames_cuts_cells) {
    const auto frames = grid_frames(4, 2, 3, 2); // the end of one row and the start of the next
    CHECK(frames.size() == 2);
    CHECK(frames[0] == vec4(0.75f, 0, 1, 0.5f));
    CHECK(frames[1] == vec4(0, 0.5f, 0.25f, 1));
    CHECK(grid_frames(1, 1, 0, 0).empty());
    int threw = 0;
    for (auto [columns, first, count] : {std::tuple(0, 0, 0), {2, -1, 1}, {2, 1, 2}, {2, 0, -1}}) {
        try { grid_frames(columns, 1, first, count); } catch (const std::logic_error&) { ++threw; }
    }
    CHECK(threw == 4);
}

TEST(animation_holds_each_frame_equally) {
    World w;
    const Clip walk = clip(4, true);
    const Entity e = w.create(Sprite{}, Animation{});
    w.get<Animation>(e).play(walk);
    bool right = true;
    for (int i = 0; i < 6000; ++i) { // 10 frames a second is 6 updates each
        animate(w, dt);
        right = right && w.get<Sprite>(e).uv == walk.frames[size_t(i / 6 % 4)];
        w.get<Animation>(e).play(walk); // on every update, as games do
    }
    CHECK(right);
    CHECK(w.get<Sprite>(e).texture.id == 7);
}

TEST(one_shot_finishes_after_its_last_frame) {
    World w;
    const Clip jump = clip(3, false), idle = clip(1, true);
    const Entity e = w.create(Sprite{}, Animation{});
    Animation& a = w.get<Animation>(e);
    CHECK(!a.finished()); // no clip
    a.play(jump);
    int updates = 0;
    while (!a.finished() && updates < 100) {
        animate(w, dt);
        ++updates;
    }
    CHECK(updates == 18);
    for (int i = 0; i < 100; ++i) animate(w, dt);
    CHECK(a.finished());
    CHECK(w.get<Sprite>(e).uv == jump.frames[2]);
    a.play(jump);
    CHECK(a.finished()); // the same clip does not start over by itself
    a.time = 0;
    CHECK(!a.finished());
    a.play(idle);
    animate(w, dt);
    CHECK(!a.finished());
    CHECK(w.get<Sprite>(e).uv == idle.frames[0]);
}

TEST(animation_mirrors) {
    World w;
    const Clip walk = clip(4, true);
    const Entity e = w.create(Sprite{}, Animation{.clip = &walk, .mirror = true});
    for (int i = 0; i < 8; ++i) animate(w, dt);
    CHECK(w.get<Sprite>(e).uv == vec4(0.5f, 0, 0.25f, 1));
    w.get<Animation>(e).mirror = false;
    animate(w, dt);
    CHECK(w.get<Sprite>(e).uv == vec4(0.25f, 0, 0.5f, 1));
}

TEST(animation_speed) {
    World w;
    const Clip walk = clip(4, true);
    const Entity e = w.create(Sprite{}, Animation{.clip = &walk, .speed = 2});
    for (int i = 0; i < 4; ++i) animate(w, dt);
    CHECK(w.get<Sprite>(e).uv == walk.frames[1]);
    for (const float speed : {0.0f, -1.0f}) {
        w.get<Animation>(e).speed = speed;
        for (int i = 0; i < 100; ++i) animate(w, dt);
        CHECK(w.get<Sprite>(e).uv == walk.frames[1]);
    }
}

TEST(degenerate_clips) {
    World w;
    const Clip empty{.loop = false}, still = clip(3, true, 0), fast = clip(3, true, 1e6f), over = clip(3, false, 0);
    const Sprite before{.uv = {1, 2, 3, 4}};
    const Entity none = w.create(before, Animation{}), hollow = w.create(before, Animation{.clip = &empty});
    const Entity stopped = w.create(before, Animation{.clip = &still});
    w.create(before, Animation{.clip = &fast});
    const Entity ended = w.create(before, Animation{.clip = &over});
    for (int i = 0; i < 10; ++i) animate(w, dt);
    CHECK(w.get<Sprite>(none).uv == before.uv);
    CHECK(w.get<Sprite>(hollow).uv == before.uv);
    CHECK(w.get<Animation>(hollow).finished()); // or a game waiting for it would wait for ever
    CHECK(w.get<Animation>(ended).finished());
    CHECK(w.get<Sprite>(stopped).uv == still.frames[0]);
}

TEST(facing_views) {
    const vec3 front(0, 0, 1), right(1, 0, 0), back(0, 0, -1), left(-1, 0, 0);
    CHECK(facing_view(front, 0, 4) == 0);
    CHECK(facing_view(right, 0, 4) == 1);
    CHECK(facing_view(back, 0, 4) == 2);
    CHECK(facing_view(left, 0, 4) == 3);
    CHECK(facing_view(front + right, 0, 8) == 1);
    CHECK(facing_view(back + right, 0, 8) == 3);
    CHECK(facing_view(back + left, 0, 8) == 5);
    CHECK(facing_view(front + left, 0, 8) == 7);
    // A camera that has moved round to the right sees a character facing right from the front.
    CHECK(facing_view(right, glm::half_pi<float>(), 4) == 0);
    CHECK(facing_view(vec3(0), 0, 4) == 0);
    CHECK(facing_view({0, 5, -1}, 0, 4) == 2);
    CHECK(facing_view(right, 0, 0) == 0);

    // Diagonals give the side view from every camera angle, whatever the rounding.
    bool side = true, turns = true;
    for (int degrees = -720; degrees <= 720; ++degrees) {
        const float yaw = glm::radians(float(degrees));
        const vec3 screen_right(std::cos(yaw), 0, -std::sin(yaw)), towards(std::sin(yaw), 0, std::cos(yaw));
        for (const float s : {-1.0f, 1.0f}) {
            side = side && facing_view(screen_right + towards * s, yaw, 4) == 1;
            side = side && facing_view(-screen_right + towards * s, yaw, 4) == 3;
        }
        for (int i = 0; i < 8; ++i) {
            const float angle = glm::radians(45.0f * float(i));
            turns = turns && facing_view(towards * std::cos(angle) + screen_right * std::sin(angle), yaw, 8) == i;
        }
    }
    CHECK(side);
    CHECK(turns);
}
