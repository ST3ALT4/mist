// Sprite sheet animation: a Clip lists frames, an Animation plays it on an entity's Sprite.
#pragma once

#include <mist/components.h>

#include <vector>

namespace mist {

struct Clip {
    Texture texture{};
    std::vector<vec4> frames{}; // uv rectangles, as in Sprite::uv
    float fps = 10;
    bool loop = true;
};

// `count` frames of a sheet divided into equal cells, starting at cell `first`.
// Cells are numbered from 0, left to right and then top to bottom.
std::vector<vec4> grid_frames(int columns, int rows, int first, int count);

// Writes the texture and uv of the entity's Sprite after every update. To mirror
// the sprite, set `mirror` here: a uv set on the Sprite itself is overwritten.
struct Animation {
    const Clip* clip = nullptr; // not copied: must stay where it is while it is in use
    float speed = 1;            // 0 pauses, negative counts as 0
    bool mirror = false;        // swaps left and right
    float time = 0;             // seconds into the clip

    // Does nothing if this clip is already the current one, so it can be called
    // on every update. To start the same clip over, set `time` to 0.
    void play(const Clip& next) {
        if (clip == &next) return;
        clip = &next;
        time = 0;
    }

    int frame() const; // index of the frame that is due
    // True once a clip that does not loop has shown its last frame for its full
    // time. The last frame stays until another clip is played.
    bool finished() const;
};

// Which of `count` views (4 or 8, say) of a character to show when it faces
// `direction` in the world: 0 is towards the camera, the rest follow
// anticlockwise seen from above. With 4: front, right, back, left, as seen on
// the screen. The y of `direction` is ignored; with no direction it returns 0,
// so games keep the last answer while a character stands still.
int facing_view(vec3 direction, float camera_yaw, int count);

// The engine calls this after each Game::update and collision step.
void animate(World& world, float dt);

} // namespace mist
