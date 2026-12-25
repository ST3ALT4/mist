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
The engine draws everything that has a `Transform` and a `Sprite`, smoothly between
updates. Loops may create, destroy and change entities freely:

    Entity hero = world.create(Transform{}, Sprite{.texture = hero_png}, Health{3});
    world.each<Health, const Transform>([&](Entity e, Health& h, const Transform& t) {
        if (h.points == 0) world.destroy(e);
    });

## Tests

    cmake -S tests -B build/tests -G Ninja && cmake --build build/tests
    ctest --test-dir build/tests -j2 --output-on-failure

## Layout

| Path | Contents |
| --- | --- |
| `engine/include/eng/eng.h` | the public API: start reading here |
| `engine/include/eng/ecs.h` | entities and components (`World`) |
| `engine/include/eng/components.h` | components the engine understands |
| `engine/src/app.cpp` | loop, input, lifecycle |
| `engine/src/renderer.cpp` | puts a frame together from the passes |
| `engine/src/sprite_pass.cpp` | draws sprites |
| `engine/src/gpu.cpp`, `swapchain.cpp`, `textures.cpp` | Vulkan device, window images, textures |
| `engine/shaders/` | Slang shaders, compiled into the library |
| `cmake/eng.cmake` | `eng_add_game()`, used by games |
| `tools/cli/` | the `eng` command |
| `templates/game/` | what `eng new` copies |
| `samples/meadow/` | example game |
| `tests/` | unit tests, and a run of the sample checked by the Vulkan validation layers |

## Status

Works on Linux. The Windows code paths are untested. Android has some groundwork
(touch input, surface loss, shared-library target) but no packaging, and has never
been built. No audio, text, animation, physics or custom game shaders yet.
