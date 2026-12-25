#include "level.h"
#include "test.h"

#include <stdexcept>

using namespace mist;

namespace {

template <class F>
bool refused(F&& f) {
    try {
        f();
    } catch (const std::logic_error&) {
        return true;
    }
    return false;
}

} // namespace

TEST(parts_follow_whatever_the_order) {
    World w;
    const Entity tip = w.create(), arm = w.create();
    const Entity body = w.create(Transform{.position = {10, 0, 0}, .rotation = turn(90), .scale = vec3(2)});
    w.add(tip, Attached{arm, {.position = {0, 1, 0}, .scale = vec3(0.5f)}});
    w.add(arm, Attached{body, {.position = {1, 0, 0}, .rotation = turn(90)}});
    follow(w);
    CHECK(near(w.get<Transform>(arm).position, {10, 0, -2}));
    CHECK(near(w.get<Transform>(tip).position, {10, 2, -2}));
    CHECK(near(w.get<Transform>(tip).scale, vec3(1)));
    CHECK(near(w.get<Transform>(tip).rotation * vec3(1, 0, 0), {-1, 0, 0}));
    CHECK(!follow(w)); // nothing solid

    w.remove<Attached>(arm); // stays where it was let go, with its own part
    w.get<Transform>(body).position = {};
    follow(w);
    CHECK(near(w.get<Transform>(tip).position, {10, 2, -2}));
}

TEST(parts_go_with_their_parent) {
    World w;
    const Entity body = w.create(Transform{}), arm = w.create(Attached{body}), tip = w.create(Attached{arm});
    const Entity other = w.create(Transform{.position = {1, 2, 3}}, Attached{}); // to nothing
    w.destroy(body);
    const Entity next = w.create(Transform{}); // takes the place of the body
    follow(w);
    CHECK(!w.alive(arm) && !w.alive(tip) && w.alive(next));
    CHECK(w.get<Transform>(other).position == vec3(1, 2, 3));
}

TEST(circles_are_refused) {
    World w;
    const Entity a = w.create(), b = w.create(Attached{a});
    w.add(a, Attached{b});
    CHECK(refused([&] { follow(w); }));
}

TEST(teleport_moves_at_once_with_all_parts) {
    Level l;
    l.floor();
    const Entity lift = l.box({-2, 0, -2}, {2, 1, 2});
    const Entity hero = l.hero({0, 1, 0});
    const Entity lamp = l.w.create(Attached{hero, {.position = {0, 1, 0}}});
    l.step(10);
    CHECK(l.character(hero).ground == lift);
    l.step(1, [&] {
        l.w.teleport(hero, {20, 0, 0});
        l.w.get<Transform>(lift).position.x += 1; // must not carry the hero from afar
    });
    CHECK(near(l.at(hero), {20, 0, 0}) && near(l.at(lamp), {20, 1, 0}));
    CHECK(near(l.w.drawn_at(hero, 0), {20, 0, 0}) && near(l.w.drawn_at(lamp, 0), {20, 1, 0}));
    l.step(1, [&] { l.character(hero).walk({3, 7, 0}); });
    CHECK(l.character(hero).grounded); // walk() does not jump
    CHECK(l.w.drawn_at(hero, 0).x < l.w.drawn_at(hero, 1).x);
    CHECK(refused([&] { l.w.teleport(lamp, {}); }));
}

TEST(attached_triggers_are_where_the_character_went) {
    Level l;
    l.floor();
    const Entity hero = l.hero({0, 0, 0}, {30, 0, 0}); // half a metre per update
    const Entity reach = l.w.create(Attached{hero, {.position = {1, 1, 0}}},
                                    Collider{.size = vec3(0.4f), .mask = 2, .trigger = true});
    const Entity gem = l.w.create(Transform{.position = {1.5f, 1, 0}},
                                  Collider{.size = vec3(0.1f), .layer = 2, .mask = 1});
    l.w.get<Collider>(hero).mask = 1;
    l.w.get<Collider>(gem).mask = 1;
    l.step();
    CHECK(near(l.at(reach), l.at(hero) + vec3(1, 1, 0)));
    CHECK(l.c.touches().size() == 1 && l.c.touches()[0].trigger == reach && l.c.touches()[0].other == gem);
}

TEST(parts_of_one_object_ignore_each_other) {
    Level l;
    l.floor();
    const Entity hero = l.hero({0, 0, 0}, {2, 0, 0});
    // A solid shield in front, and a trigger all round.
    const Entity shield = l.w.create(Attached{hero, {.position = {0.4f, 1, 0}}}, Collider{.size = {0.1f, 1, 1}});
    l.w.create(Attached{shield}, Collider{.size = vec3(4), .mask = 2, .trigger = true});
    l.w.get<Collider>(hero).layer = 2;
    l.step(60);
    CHECK(near(l.at(hero), {2, 0, 0}, 0.01f));
    CHECK(l.c.touches().empty());
    CHECK(l.c.raycast({5, 1, 0}, {-1, 0, 0}, 10)->entity == shield);
    CHECK(!l.c.raycast({5, 1, 0}, {-1, 0, 0}, 10, ~0u, hero));

    // But it stops others.
    const Entity other = l.hero({5, 0, 0}, {-2, 0, 0});
    l.step(1, [&] { l.character(hero).velocity = {}; });
    l.step(200);
    CHECK(near(l.at(other).x, l.at(hero).x + 0.4f + 0.05f + 0.3f, 0.01f));
}

TEST(attached_characters_are_carried) {
    Level l;
    const Entity horse = l.w.create(Transform{.position = {0, 5, 0}});
    const Entity rider = l.hero({}, {3, 0, 0});
    l.w.add(rider, Attached{horse, {.position = {0, 1, 0}}});
    l.step(30);
    CHECK(near(l.at(rider), {0, 6, 0}));
    l.w.remove<Attached>(rider);
    l.step(30);
    CHECK(l.at(rider).y < 5 && l.at(rider).x > 1);
}

TEST(attached_platforms_carry_characters) {
    Level l;
    const Entity ship = l.w.create(Transform{});
    l.w.create(Attached{ship, {.position = {0, -0.5f, 0}}}, Collider{.size = {6, 1, 6}});
    const Entity hero = l.hero({1, 0, 0});
    l.step(5);
    l.step(60, [&] { l.w.get<Transform>(ship).position += vec3(2, 0.5f, 0) * dt; });
    CHECK(near(l.at(hero), {3, 0.5f, 0}, 0.02f));
}
