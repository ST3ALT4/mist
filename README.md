# eng

A small C++20 / Vulkan 1.3 engine for 2.5D games, driven from the command line.
Shaders are written in Slang. Any editor works: builds emit `compile_commands.json`
for clangd.

`eng` is a placeholder name.

## Setup

Needs CMake 3.25+, Ninja, Git, `slangc` and a C++20 compiler. On Arch, also install
`vulkan-validation-layers`; debug builds turn them on when present.

    cmake -S . -B build -G Ninja && cmake --build build
    ln -s "$PWD/build/eng" ~/.local/bin/eng
    eng doctor

The first game build clones pinned dependencies into `third_party/`.

## Use

    eng new mygame && cd mygame
    eng run                 # debug build, then run
    eng run --release
    eng run -- --gpu intel  # options after -- go to the game

In Neovim, `:set makeprg=eng\ build` makes `:make` fill the quickfix list.

Every game accepts these development options:

| Option | Effect |
| --- | --- |
| `--frames N` | exit after N frames, one update per frame |
| `--screenshot F.png` | save the last frame (default: frame 60) |
| `--suspend-every N` | destroy and rebuild the window surface, as phones do in the background |
| `--gpu NAME` | use the GPU whose name contains NAME |

Set `SDL_VIDEODRIVER=offscreen` to run without a window (works on Mesa drivers).

## Entities

A game creates entities in `engine.world` from components, which are plain structs.
The engine draws everything that has a `Transform` and a `Sprite` or `Mesh`, smoothly
between updates. Loops may create, destroy and change entities freely:

    Entity hero = world.create(Transform{}, Sprite{.texture = hero_png}, Health{3});
    world.each<Health, const Transform>([&](Entity e, Health& h, const Transform& t) {
        if (h.points == 0) world.destroy(e);
    });

## Animation

A `Clip` lists frames of a sprite sheet; an `Animation` component plays one on the
entity's `Sprite`. `play()` can be called on every update, since it does not restart
the clip that is already playing. `finished()` tells when a clip that does not loop
is over, and `facing_view()` picks the view for the direction a character faces:

    Clip walk{.texture = sheet, .frames = grid_frames(8, 4, 0, 6), .fps = 10};
    world.get<Animation>(hero).play(walk);

Clips are not copied, so keep them where they are, for example in the game class.

## Collision

A `Collider` (box or upright capsule) makes an entity solid; a tilted box is a ramp.
A `Character` walks, jumps, climbs steps, slides along walls and rides moving boxes:

    world.create(Transform{}, Collider{.size = {24, 1, 16}, .offset = {0, -0.5f, 0}});
    Entity hero = world.create(Transform{}, Sprite{}, Character{}, Collider::capsule(0.6f, 1.5f));

    Character& c = world.get<Character>(hero); // in Game::update
    c.velocity.x = input.move.x * 4;
    c.velocity.z = -input.move.y * 4;
    if (input.action && c.grounded) c.velocity.y = 7;

`engine.collision` has `raycast()`, `overlap()` and `touches()`, the list of what is
inside colliders marked `trigger`. Each update runs in this order, so what the game
sets takes effect at once and what it reads is the outcome of the update before:

1. `Game::update`
2. characters move, one after the other
3. touches are found
4. animations set their sprites

It is not a physics simulation: nothing but characters moves by itself, and characters
do not push things. Triggers look at where things are after each update, so something
fast can pass through a small one unnoticed. A moving box pushes characters out of its
way, but one that moves further in an update than it is thick can pass them by.

## Models

    Model house = engine.load_model("house.glb");
    world.create(Transform{.position = {4, 0, -2}}, Mesh{.model = house});

`.glb` and `.gltf` files work, with embedded or separate PNG textures. The engine uses
positions, normals, one set of texture coordinates, the base colour and its texture, and
opaque or masked materials. Textures always repeat; those whose sampler does not ask for
linear filtering get hard pixels. Files with skinning, animations, morph targets,
compression or see-through materials are refused with a message saying why.

## Light

`engine.sun` has a direction, a colour and an ambient colour, and casts shadows. Its
defaults show textures in full sunlight in their own colours. A `PointLight` shines from
its entity's `Transform`, without shadows; the 8 that matter most around the camera's
target are used. Colours are linear and may exceed 1.

    engine.sun.color = {0.5f, 0.3f, 0.2f};
    world.create(Transform{.position = {0, 2, 0}}, PointLight{.color = {1, 0.7f, 0.3f}, .radius = 6});

Sprites that turn to the camera are lit like the ground they stand on, whichever way they
face, and their shadow is that of a card turned to the sun. `Ground` and `Fixed` sprites
are lit as the flat surfaces they are. `Sprite{.lit = false}` keeps a sprite's own colours
and casts no shadow. Neither do `blend` and `Ground` sprites.

## Tests

    cmake -S tests -B build/tests -G Ninja && cmake --build build/tests
    ctest --test-dir build/tests -j2 --output-on-failure

## Layout

| Path | Contents |
| --- | --- |
| `engine/include/eng/eng.h` | the public API: start reading here |
| `engine/include/eng/ecs.h` | entities and components (`World`) |
| `engine/include/eng/components.h` | components the engine understands |
| `engine/include/eng/animation.h` | sprite sheet animation |
| `engine/include/eng/collision.h` | colliders, characters, triggers and queries |
| `engine/include/eng/model.h`, `light.h` | models, the sun and point lights |
| `engine/src/app.cpp` | loop, input, lifecycle |
| `engine/src/collision.cpp`, `shapes.cpp` | moving characters; the geometry of each shape |
| `engine/src/renderer.cpp` | puts a frame together from the passes |
| `engine/src/sprite_pass.cpp`, `mesh_pass.cpp` | draw sprites and models |
| `engine/src/lighting.cpp`, `light_math.cpp` | light data and the shadow map; fitting it and picking lights |
| `engine/src/gltf.cpp`, `assets.cpp` | reading glTF, files and PNGs |
| `engine/src/gpu.cpp`, `swapchain.cpp`, `textures.cpp` | Vulkan device, window images, textures |
| `engine/shaders/` | Slang shaders, compiled into the library; `lighting.slang` is shared |
| `cmake/eng.cmake` | `eng_add_game()`, used by games |
| `tools/cli/` | the `eng` command |
| `templates/game/` | what `eng new` copies |
| `samples/meadow/` | example game made of sprites |
| `samples/playground/` | example of animation and collision; `make_assets.py` draws its textures |
| `samples/diorama/` | example 3D scene; `make_scene.py` writes its model |
| `tests/` | unit tests, a benchmark of collision, and runs of the samples checked by the Vulkan validation layers |

## Status

Works on Linux. The Windows code paths are untested. Android has some groundwork
(touch input, surface loss, shared-library target) but no packaging, and has never
been built. No audio, text, collision with 3D models or custom game shaders yet.
