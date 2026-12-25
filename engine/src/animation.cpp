#include <mist/animation.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <glm/gtc/constants.hpp>

namespace mist {

std::vector<vec4> grid_frames(int columns, int rows, int first, int count) {
    if (columns < 1 || rows < 1 || first < 0 || count < 0 || first + count > columns * rows)
        throw std::logic_error("grid_frames: frames outside the sheet");
    std::vector<vec4> frames;
    for (int i = first; i < first + count; ++i) {
        const float x = float(i % columns), y = float(i / columns);
        frames.emplace_back(x / float(columns), y / float(rows), (x + 1) / float(columns), (y + 1) / float(rows));
    }
    return frames;
}

static float duration(const Clip& clip) { return clip.fps > 0 ? float(clip.frames.size()) / clip.fps : 0; }

int Animation::frame() const {
    if (!clip || clip->frames.empty() || clip->fps <= 0) return 0;
    // The small term keeps rounding in `time` from holding a frame one update too long.
    const int due = std::max(int(time * clip->fps + 1e-3f), 0), count = int(clip->frames.size());
    return clip->loop ? due % count : std::min(due, count - 1);
}

bool Animation::finished() const { return clip && !clip->loop && time >= duration(*clip) - 1e-4f; }

int facing_view(vec3 direction, float camera_yaw, int count) {
    if (count < 1 || (direction.x == 0 && direction.z == 0)) return 0;
    const float right = direction.x * std::cos(camera_yaw) - direction.z * std::sin(camera_yaw);
    const float towards = direction.x * std::sin(camera_yaw) + direction.z * std::cos(camera_yaw);
    float angle = std::atan2(right, towards);
    // Exact diagonals are common (two keys held) and fall between two of four
    // views. Lean to the side views, or rounding would make the choice flicker.
    angle += 1e-3f * std::sin(2 * angle);
    const int view = int(std::lround(angle / glm::two_pi<float>() * float(count)));
    return (view % count + count) % count;
}

void animate(World& world, float dt) {
    world.each<Animation, Sprite>([dt](Animation& a, Sprite& sprite) {
        if (!a.clip || a.clip->frames.empty()) return;
        // Shown first, advanced second: a clip played in this update starts at its first frame.
        const vec4 uv = a.clip->frames[size_t(a.frame())];
        sprite.texture = a.clip->texture;
        sprite.uv = a.mirror ? vec4(uv.z, uv.y, uv.x, uv.w) : uv;

        const float length = duration(*a.clip);
        a.time += dt * std::max(a.speed, 0.0f);
        if (!a.clip->loop) a.time = std::min(a.time, length);
        else if (a.time >= length) a.time = length > 0 ? std::fmod(a.time, length) : 0;
    });
}

} // namespace mist
