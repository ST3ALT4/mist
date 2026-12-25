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

## Layout

| Path | Contents |
| --- | --- |
| `engine/include/eng/eng.h` | the whole public API |
| `engine/src/app.cpp` | loop, input, lifecycle |
| `engine/src/renderer.cpp` | all Vulkan code |
| `engine/shaders/` | Slang shaders, compiled into the library |
| `cmake/eng.cmake` | `eng_add_game()`, used by games |
| `tools/cli/` | the `eng` command |
| `templates/game/` | what `eng new` copies |
| `samples/meadow/` | example game |

## Status

Works on Linux. The Windows code paths are untested. Android has some groundwork
(touch input, surface loss, shared-library target) but no packaging, and has never
been built. No audio, text, animation, physics or custom game shaders yet.
