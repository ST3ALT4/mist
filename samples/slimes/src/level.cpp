#include "level.h"

#include "menu.h"
#include "objects.h"

#include <array>
#include <string>
#include <vector>

using namespace mist;

namespace {

constexpr vec3 kStart{0, 0, 5};

struct Plan {
    std::vector<vec3> gems;
    std::vector<Patrol> slimes;
};

const std::array<Plan, 2> kPlans{{
    {.gems = {{6, 0, 4.5f}, {-4, 0, 5}, {-6, 1.5f, -5}, {0, 1.5f, -6}},
     .slimes = {{{2, 0, 2}, {8, 0, 2}}, {{-5, 1.5f, -4}, {1.5f, 1.5f, -4}}}},
    {.gems = {{8, 0, 1}, {-7, 0.6f, 2.5f}, {-8, 1.5f, -7}, {2, 1.5f, -4}, {8, 0, 6.5f}},
     .slimes = {{{-4, 0, 3.5f}, {7, 0, 3.5f}, 3.5f},
                {{2.5f, 0, 0}, {2.5f, 0, 7}, 2.5f},
                {{-8, 1.5f, -4}, {1.5f, 1.5f, -4}, 3}}},
}};

} // namespace

void Level::init(Engine& engine) {
    const Model ground = load_model("diorama.glb"); // the menu has it too, so it is not read again
    world.create(Transform{}, Mesh{ground}, Collider::mesh(ground));

    // Every scene can look like a game of its own.
    if (number_ == 2) {
        const vec3 ink(0.02f, 0.02f, 0.05f), paper(0.86f, 0.80f, 0.68f);
        style = {.surface = load_surface("ink"),
                 .settings = {{"ink", ink}, {"paper", paper}, {"color", 0.6f}, {"spacing", 6}},
                 .effects = {{load_effect("outline"), {{"ink", ink}, {"width", 2.5f}, {"wobble", 1.5f}}}},
                 .background = paper};
        sun = {.direction = {1.0f, -0.7f, -0.35f}, .color = {0.55f, 0.30f, 0.16f}, .ambient = {0.13f, 0.15f, 0.26f}};
        engine.audio.play_music(load_music("night.wav"));
    }

    const Plan& plan = kPlans.at(size_t(number_ - 1));
    hero_ = spawn_hero(world, session_, kStart);
    for (const Patrol& p : plan.slimes) spawn_slime(world, session_, p);
    for (const vec3 at : plan.gems) spawn_gem(world, session_, at);
    left_ = int(plan.gems.size());
    camera.distance = 13;
}

void Level::update(Engine& engine) {
    const Input& input = engine.input;
    if (input.pressed("pause")) paused_ = !paused_;
    if (paused_) return freeze(); // the engine moves nothing in this update either
    time_ += dt;

    Character& hero = world.get<Character>(hero_);
    const vec2 stick = input.stick("move");
    hero.walk(camera.on_ground(stick) * 4.0f);
    if (stick.x != 0) world.get<Sprite>(hero_).uv = stick.x < 0 ? vec4(1, 0, 0, 1) : vec4(0, 0, 1, 1);
    if (input.pressed("jump") && hero.grounded) {
        hero.velocity.y = 7;
        engine.audio.play(session_.jump, {.volume = 0.5f});
    }

    patrol(world, time_);
    handle_touches(engine);

    if (left_ > 0) return;
    if (number_ < int(kPlans.size())) engine.go_to<Level>(session_, number_ + 1); // after this update
    else engine.go_to<Menu>(session_);
}

void Level::handle_touches(Engine& engine) {
    Health& health = world.get<Health>(hero_);
    health.safe_for -= dt;
    for (const Touch& t : collision.touches()) {
        if (t.other != hero_) continue;
        if (world.has<Gem>(t.trigger)) {
            world.destroy(t.trigger);
            engine.audio.play(session_.pick);
            ++session_.gems, --left_;
        } else if (world.has<Slime>(t.trigger) && health.safe_for <= 0) {
            health = {health.points - 1, 1.5f};
            engine.audio.play(session_.hurt);
            if (health.points == 0) return engine.go_to<Menu>(session_);
        }
    }
    world.get<Sprite>(hero_).color = health.safe_for > 0 ? vec4(1, 0.4f, 0.4f, 1) : vec4(1);
}

void Level::draw(Engine& engine, float alpha) {
    camera.target = world.drawn_at(hero_, alpha) + vec3(0, 0.8f, 0);

    // The UI reads the game and keeps nothing of it.
    Ui& ui = engine.ui;
    ui.row({Anchor::TopLeft, {20, 20}}, {.gap = 12}, [&] {
        ui.image(session_.items, {44, 44}, {.uv = session_.gem.frames[0]});
        ui.text(std::to_string(session_.gems), {.size = 34, .outline = 2.5f});
        ui.progress(float(world.get<Health>(hero_).points) / Health::kMost, {160, 24});
    });
    engine.input.enable("walking", !paused_); // hides the touch controls
    if (!paused_) {
        // Only for touch and the mouse: keys belong to the game now.
        if (ui.button("II", {Anchor::TopRight, {-20, 20}}, {.size = {64, 64}})) paused_ = true;
        return;
    }
    ui.column(Anchor::Center, {.gap = 16, .panel = true}, [&] { // keys, gamepads and touch all work
        ui.text("Paused", {.size = 44});
        if (ui.button("Continue")) paused_ = false;
        ui.slider("Music", engine.audio.music_volume);
        ui.slider("Sounds", engine.audio.effects_volume);
        if (ui.button("Menu")) engine.go_to<Menu>(session_);
    });
}
