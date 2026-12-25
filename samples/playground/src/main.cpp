// A small level to walk about in: walls, a ramp, steps, a low roof, a moving
// platform and gems. Space (or the button on a phone) jumps, Q and E turn the
// camera. Until the first input the hero walks round by itself.
#include <mist/mist.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

using namespace mist;

namespace {

constexpr vec3 kStart{0, 0, 6};
constexpr uint32_t kHeroLayer = 2;

const vec4 kFloor{0.45f, 0.62f, 0.40f, 1}, kStone{0.62f, 0.58f, 0.55f, 1}, kWood{0.72f, 0.48f, 0.28f, 1};
const vec4 kMetal{0.45f, 0.55f, 0.75f, 1};

struct Waypoint {
    float x, z;
    bool jump = false;
};
constexpr std::array kTour{
    Waypoint{0, 3, true},                                            // under the roof
    Waypoint{-1.5f, 0},  Waypoint{-1.5f, -4}, Waypoint{-7, -4},      // up the ramp
    Waypoint{-1.5f, -4}, Waypoint{1.5f, -4},  Waypoint{7, -4, true}, // down it and up the steps
    Waypoint{7, 0},      Waypoint{0, 6},                             // off the edge and back
};

// One side of a box, moving along with it.
struct Face {
    Entity box;
    vec3 offset;
    quat rotation;
};

struct Lift {
    vec3 from, to;
};

struct Gem {};
struct Sparkle {};

} // namespace

class Playground : public Game {
    Texture stone_;
    // By view: front, side, back.
    std::array<Clip, 3> idle_, walk_, jump_;
    Clip gem_, sparkle_;
    Sound step_sound_, jump_sound_, land_sound_, gem_sound_;
    Entity hero_;
    int view_ = 0;
    float time_ = 0;
    int gems_ = 0;
    bool touring_ = true;
    int walk_frame_ = 0, steps_ = 0;
    float falling_ = 0; // how fast, while in the air
    size_t waypoint_ = 0;

    // A solid box with a sprite on each side that can be seen, so what is seen is what is solid.
    Entity add_box(World& world, const Transform& at, vec3 size, vec4 color) {
        const Entity box = world.create(at, Collider{.size = size});
        const vec3 x(1, 0, 0), y(0, 1, 0), z(0, 0, 1);
        struct Side {
            vec3 right, up;
        };
        for (const Side& side : {Side{x, -z}, {x, y}, {-x, y}, {z, y}, {-z, y}}) {
            const vec3 out = glm::cross(side.right, side.up);
            const vec2 area(std::abs(glm::dot(size, side.right)), std::abs(glm::dot(size, side.up)));
            const Face face{box, out * std::abs(glm::dot(size, out)) * 0.5f,
                            glm::quat_cast(glm::mat3(side.right, side.up, out))};
            world.create(place(at, face), face,
                         Sprite{.texture = stone_,
                                .size = area,
                                .color = color,
                                .uv = {0, 0, area.x, area.y},
                                .pivot = {0.5f, 0.5f},
                                .facing = Facing::Fixed});
        }
        return box;
    }

    // By two opposite corners.
    Entity add_box(World& world, vec3 min, vec3 max, vec4 color) {
        return add_box(world, Transform{.position = (min + max) * 0.5f}, max - min, color);
    }

    static Transform place(const Transform& box, const Face& face) {
        return {.position = box.position + box.rotation * face.offset, .rotation = box.rotation * face.rotation};
    }

    void add_gem(World& world, vec3 at) {
        world.create(Transform{.position = at}, Gem{}, Sprite{.size = {0.6f, 0.6f}}, Animation{.clip = &gem_},
                     Collider{.size = vec3(0.6f), .offset = {0, 0.3f, 0}, .mask = kHeroLayer, .trigger = true});
    }

public:
    void configure(Config& config) override { config.title = "Playground"; }

    void init(Engine& engine) override {
        engine.load_font("DejaVuSans.ttf");
        engine.controls.action_label = "Jump";
        stone_ = engine.load_texture("block.png");
        const Texture hero = engine.load_texture("hero.png"), items = engine.load_texture("items.png");
        for (int view = 0; view < 3; ++view) { // a row each: 2 frames of idling, 4 of walking, 1 of jumping
            const int row = view * 7;
            idle_[size_t(view)] = {hero, grid_frames(7, 3, row, 2), 2};
            walk_[size_t(view)] = {hero, grid_frames(7, 3, row + 2, 4), 9};
            jump_[size_t(view)] = {hero, grid_frames(7, 3, row + 6, 1)};
        }
        gem_ = {items, grid_frames(6, 2, 0, 6), 10};
        sparkle_ = {items, grid_frames(6, 2, 6, 6), 15, false};

        step_sound_ = engine.audio.load_sound("step.wav");
        jump_sound_ = engine.audio.load_sound("jump.wav");
        land_sound_ = engine.audio.load_sound("land.wav");
        gem_sound_ = engine.audio.load_sound("gem.wav");

        World& world = engine.world;
        world.create(Transform{}, Collider{.size = {24, 1, 16}, .offset = {0, -0.5f, 0}},
                     Sprite{.texture = stone_, .size = {24, 16}, .color = kFloor, .uv = {0, 0, 24, 16},
                            .pivot = {0.5f, 0.5f}, .facing = Facing::Ground});
        add_box(world, {-12, 0, -8}, {12, 3, -7.5f}, kStone);
        add_box(world, {-12, 0, -7.5f}, {-11.5f, 1, 8}, kStone);
        add_box(world, {11.5f, 0, -7.5f}, {12, 1, 8}, kStone);

        // A ramp up to a platform on the left.
        add_box(world, {-9, 0, -7.5f}, {-5, 1.5f, -3}, kStone);
        const vec3 top(-5, 1.5f, -4), bottom(-2, 0, -4);
        const quat slope = glm::angleAxis(-std::atan2(top.y, bottom.x - top.x), vec3(0, 0, 1));
        add_box(world, Transform{.position = (top + bottom) * 0.5f - slope * vec3(0, 0.15f, 0), .rotation = slope},
                {glm::distance(top, bottom), 0.3f, 2}, kWood);

        // Steps up to one on the right.
        add_box(world, {5, 0, -7.5f}, {9, 1.5f, -3}, kStone);
        for (int i = 0; i < 4; ++i) {
            const float x = 2.6f + 0.6f * float(i);
            add_box(world, {x, 0, -5}, {x + 0.6f, 0.3f * float(i + 1), -3}, kWood);
        }

        // A roof too low to jump under.
        add_box(world, {-2, 1.8f, 2.4f}, {2, 2.1f, 3.4f}, kWood);
        for (const float x : {-2.0f, 1.7f}) add_box(world, {x, 0, 2.4f}, {x + 0.3f, 1.8f, 2.7f}, kWood);

        const Entity lift = add_box(world, {-5, 1.2f, -7}, {-3, 1.5f, -5.2f}, kMetal);
        world.add(lift, Lift{{-3.95f, 1.35f, -6.1f}, {3.95f, 1.35f, -6.1f}});

        for (const vec3 at : {vec3(0, 0, 3), vec3(-7, 1.5f, -4), vec3(7, 1.5f, -4), vec3(0, 1.7f, -6.1f), vec3(7, 0, 0),
                              vec3(-7, 0, 2)})
            add_gem(world, at);

        hero_ = world.create(Transform{.position = kStart}, Sprite{.size = {1.2f, 1.6f}}, Animation{}, Character{},
                             Collider::capsule(0.6f, 1.5f));
        world.get<Collider>(hero_).layer = kHeroLayer;
        engine.camera.distance = 16;
    }

    // Where to go, as if it came from the stick.
    void tour(World& world, vec2& move, bool& jump) {
        const vec3 at = world.get<Transform>(hero_).position;
        const Waypoint& next = kTour[waypoint_];
        const vec2 way(next.x - at.x, at.z - next.z);
        move = glm::length(way) > 0.01f ? glm::normalize(way) : vec2(0);
        if (glm::length(way) > 0.1f) return;
        jump = next.jump;
        waypoint_ = (waypoint_ + 1) % kTour.size();
    }

    // The feet touch the ground in the first and third frame of walking.
    void hero_sounds(Audio& audio, const Character& hero, const Animation& animation, bool walking) {
        const int frame = walking && hero.grounded ? animation.frame() : -1;
        if (frame != walk_frame_ && frame >= 0 && frame % 2 == 0) {
            constexpr std::array pitches{1.0f, 1.08f, 0.94f, 1.04f}; // no two steps are quite the same
            audio.play(step_sound_, {.volume = 0.5f, .pitch = pitches[size_t(++steps_) % pitches.size()]});
        }
        walk_frame_ = frame;
        if (hero.grounded && falling_ > 2) audio.play(land_sound_, {.volume = std::min(falling_ / 12, 1.0f)});
        falling_ = hero.grounded ? 0 : -hero.velocity.y;
    }

    void update(Engine& engine) override {
        World& world = engine.world;
        const Input& input = engine.input;
        time_ += dt;

        // Results of the last update first: the engine has just found what is inside the triggers.
        for (const Touch& touch : engine.collision.touches()) {
            if (!world.has<Gem>(touch.trigger)) continue;
            const Transform at = world.get<Transform>(touch.trigger);
            world.destroy(touch.trigger);
            engine.audio.play_at(gem_sound_, at.position, {.volume = 0.8f});
            ++gems_;
            world.create(at, Sparkle{}, Sprite{.size = {1, 1}, .lit = false}, Animation{.clip = &sparkle_});
        }
        world.each<Sparkle, const Animation>([&](Entity e, Sparkle&, const Animation& animation) {
            if (animation.finished()) world.destroy(e);
        });

        world.each<Transform, const Lift>([&](Transform& t, const Lift& lift) {
            t.position = glm::mix(lift.from, lift.to, 0.5f - 0.5f * std::cos(time_ * 0.8f));
        });
        world.each<Transform, const Face>([&](Transform& t, const Face& face) {
            if (world.has<Lift>(face.box)) t = place(world.get<Transform>(face.box), face);
        });

        vec2 move = input.move;
        bool jump = input.action;
        engine.camera.yaw += float(input.down(SDL_SCANCODE_E) - input.down(SDL_SCANCODE_Q)) * 1.5f * dt;
        if (move != vec2(0) || jump || engine.camera.yaw != 0) touring_ = false;
        if (touring_) tour(world, move, jump);

        const float yaw = engine.camera.yaw;
        const vec3 right(std::cos(yaw), 0, -std::sin(yaw)), away(-std::sin(yaw), 0, -std::cos(yaw));
        const vec3 direction = right * move.x + away * move.y;
        Character& hero = world.get<Character>(hero_);
        hero.velocity.x = direction.x * 4;
        hero.velocity.z = direction.z * 4;
        Animation& animation = world.get<Animation>(hero_);
        hero_sounds(engine.audio, hero, animation, move != vec2(0));
        if (jump && hero.grounded) {
            hero.velocity.y = 7;
            engine.audio.play(jump_sound_, {.volume = 0.6f});
        }

        if (move != vec2(0)) view_ = facing_view(direction, yaw, 4);
        const size_t row = view_ == 3 ? 1 : size_t(view_); // the left view is the right one mirrored
        animation.mirror = view_ == 3;
        animation.play(!hero.grounded ? jump_[row] : move != vec2(0) ? walk_[row] : idle_[row]);

        if (Transform& t = world.get<Transform>(hero_); t.position.y < -10) {
            t.position = kStart;
            hero.velocity.y = 0;
            world.remove<Previous>(hero_); // it did not fly there
        }
        if (input.pressed(SDL_SCANCODE_ESCAPE)) engine.quit();
    }

    void draw(Engine& engine, float alpha) override {
        const vec3 hero = interpolated(engine.world, hero_, alpha).position;
        engine.camera.target = hero + vec3(0, 0.8f, 0);
        engine.ui.image(gem_.texture, {Anchor::TopLeft, {20, 16}}, {52, 52}, {.uv = gem_.frames[0]});
        engine.ui.text(std::to_string(gems_), {Anchor::TopLeft, {80, 22}}, {.size = 34, .outline = 2.5f});
    }
};

MIST_GAME(Playground)
