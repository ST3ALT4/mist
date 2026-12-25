#include "light_math.h"

#include "test.h"

#include <algorithm>
#include <cmath>

using namespace mist;

namespace {
bool near(float a, float b, float tolerance = 1e-3f) { return std::abs(a - b) < tolerance; }

constexpr int kMapSize = 2048;
constexpr float kAspect = 16.0f / 9;

vec3 project(const ShadowFit& fit, vec3 p) { return vec3(fit.view_proj * vec4(p, 1)); }
bool inside(vec3 p) { return std::abs(p.x) <= 1 && std::abs(p.y) <= 1 && p.z >= 0 && p.z <= 1; }
} // namespace

TEST(default_sun_shows_textures_as_they_are) {
    const Sun sun;
    const float up = sun_basis(sun.direction).to_sun.y; // how directly the sun meets level ground
    for (int i = 0; i < 3; ++i) CHECK(near(sun.ambient[i] + sun.color[i] * up, 1.0f, 0.02f));
}

TEST(sun_basis_is_orthogonal_for_any_direction) {
    for (const vec3 d : {vec3(0.5f, -1, -0.4f), vec3(0, -3, 0), vec3(1, 0, 0), vec3(0)}) {
        const SunBasis s = sun_basis(d);
        CHECK(near(glm::length(s.to_sun), 1) && near(glm::length(s.side), 1) && near(glm::length(s.right), 1));
        CHECK(near(glm::dot(s.to_sun, s.right), 0) && near(glm::dot(s.side, s.right), 0));
        CHECK(s.side.y == 0 && s.right.y == 0);
        CHECK(glm::dot(s.to_sun, s.side) >= 0);
    }
}

TEST(shadow_map_covers_the_view_and_what_shades_it) {
    for (const float yaw : {0.0f, 1.0f, 2.5f, -2.0f}) {
        for (const float pitch : {0.2f, 0.6f, 1.4f}) {
            const Camera camera{.target = {5, 1, -3}, .distance = 13, .yaw = yaw, .pitch = pitch};
            const SunBasis sun = sun_basis(Sun{}.direction);
            const ShadowFit fit = fit_shadow(camera, kAspect, sun, kMapSize);
            const mat4 to_world = glm::inverse(camera.view_proj(kAspect));
            const vec4 target_clip = camera.view_proj(kAspect) * vec4(camera.target, 1);
            for (const vec2 corner : {vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(1, 1), vec2(0, 0)}) {
                const vec4 p = to_world * vec4(corner, target_clip.z / target_clip.w, 1);
                const vec3 seen = vec3(p) / p.w;
                CHECK(inside(project(fit, seen)));
                CHECK(inside(project(fit, seen + sun.to_sun * 20.0f))); // a tall thing in the way
            }
            // Nearer to the sun is nearer in the map.
            CHECK(project(fit, camera.target + sun.to_sun).z < project(fit, camera.target).z);
        }
    }
}

TEST(shadow_map_moves_in_whole_texels) {
    const SunBasis sun = sun_basis(Sun{}.direction);
    Camera camera;
    const vec3 fixed(1, 0, 2);
    const ShadowFit first = fit_shadow(camera, kAspect, sun, kMapSize);
    const vec2 start = vec2(project(first, fixed)) * float(kMapSize) / 2.0f;
    for (int i = 1; i < 50; ++i) {
        camera.target = vec3(0.137f, 0, -0.071f) * float(i);
        camera.yaw = 0.05f * float(i);
        const ShadowFit fit = fit_shadow(camera, kAspect, sun, kMapSize);
        const vec2 moved = vec2(project(fit, fixed)) * float(kMapSize) / 2.0f - start;
        CHECK(fit.texel == first.texel);
        CHECK(near(moved.x, std::round(moved.x), 0.02f) && near(moved.y, std::round(moved.y), 0.02f));
    }
}

TEST(standing_sprites_cast_a_shadow_from_any_side) {
    // Where the top of a card of height 1 lands on the ground, measured from its foot.
    auto shadow_length = [](const SunBasis& sun, vec3 up) {
        return glm::length(vec2(up.x, up.z) - vec2(sun.to_sun.x, sun.to_sun.z) * (up.y / sun.to_sun.y));
    };
    for (const vec3 direction : {vec3(0.5f, -1, -0.4f), vec3(0, -1, 0), vec3(0.01f, -1, 0), vec3(1, -0.2f, 0)}) {
        const SunBasis sun = sun_basis(direction);
        for (float yaw = 0; yaw < 6; yaw += 0.5f) {
            const vec3 camera_right(std::cos(yaw), 0, -std::sin(yaw));
            const CasterCard card = caster_card(sun, camera_right);
            CHECK(shadow_length(sun, card.up) >= 0.34f);
            CHECK(near(glm::length(card.right), 1) && near(glm::dot(card.right, sun.to_sun), 0)); // full width
            CHECK(glm::dot(card.right, camera_right) >= 0);                                      // not mirrored
        }
    }
}

TEST(picks_the_lights_that_matter_most) {
    std::vector<PlacedLight> lights;
    for (int i = 0; i < 20; ++i) lights.push_back({vec3(20 - i, 0, 0), {.color = vec3(1), .radius = 3}});
    lights.push_back({vec3(30, 0, 0), {.color = vec3(10), .radius = 30}}); // far, but huge
    lights.push_back({vec3(0), {.color = vec3(0), .radius = 3}});
    lights.push_back({vec3(0), {.color = vec3(1), .radius = 0}});
    pick_lights(lights, vec3(0));
    CHECK(lights.size() == size_t(kMaxPointLights));
    CHECK(lights[0].light.radius == 30);
    CHECK(lights[1].position.x == 1);
    CHECK(lights.back().position.x == 7);
}

TEST(light_choice_does_not_depend_on_order) {
    std::vector<PlacedLight> a; // a ring, all equally far
    for (int i = 0; i < 16; ++i) a.push_back({vec3(i % 2 ? 3 : -3, i / 4, i % 4 < 2 ? 4 : -4), {}});
    std::vector<PlacedLight> b(a.rbegin(), a.rend());
    pick_lights(a, vec3(0));
    pick_lights(b, vec3(0));
    CHECK(std::equal(a.begin(), a.end(), b.begin(), b.end(),
                     [](const PlacedLight& x, const PlacedLight& y) { return x.position == y.position; }));
}
