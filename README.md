# mist

A small C++20 / Vulkan 1.3 engine for 2.5D games, driven from the command line.
Shaders are written in Slang. Any editor works: builds emit `compile_commands.json`
for clangd.

## Setup

Needs CMake 3.25+, Ninja, Git, `slangc` and a C++20 compiler. On Arch, also install
`vulkan-validation-layers`; debug builds turn them on when present.

    cmake -S . -B build -G Ninja && cmake --build build
    ln -s "$PWD/build/mist" ~/.local/bin/mist
    mist doctor

The first game build clones pinned dependencies into `third_party/`.

## Use

    mist new mygame && cd mygame
    mist run                 # debug build, then run
    mist run --release
    mist run -- --gpu intel  # options after -- go to the game
    mist run --android       # on a phone, see below

In Neovim, `:set makeprg=mist\ build` makes `:make` fill the quickfix list.

Every game accepts these development options:

| Option | Effect |
| --- | --- |
| `--frames N` | exit after N frames, one update per frame |
| `--screenshot F.png` | save the last frame (default: frame 60) |
| `--suspend-every N` | destroy and rebuild the window surface, as phones do in the background |
| `--gpu NAME` | use the GPU whose name contains NAME |
| `--stats` | log the frame rate every second |
| `--record F.wav` | write what the game would play to a file, 1/60 s per update, and stay silent |
| `--size WxH` | open a window of this size, such as `2392x1080` to see what a phone shows |
| `--touch` | show the touch controls, and let the mouse act as a finger |

Set `SDL_VIDEODRIVER=offscreen` to run without a window or sound (works on Mesa drivers).

## Versions

Each game is built with the engine version in its file `.mist-version`, which `mist new` sets
to the newest release. Work on the engine therefore never breaks a finished game: it moves to
another version only when you change that file. All versions can be used side by side.

| `.mist-version` | Built with |
| --- | --- |
| `0.1` | the newest 0.1.x, which only ever gets fixes |
| `0.1.0` | exactly that |
| `dev`, or no file | the engine checkout as it is now |

`mist version` shows what there is. Before 1.0, every 0.x may break games; `CHANGELOG.md` says
what to change. A release is a git tag such as `v0.1.0` in the engine's repository, and `mist`
keeps its sources in `versions/`.

## Android

`mist run --android` builds an APK, installs it over USB, starts it and shows its log
until it closes. Debug builds check every Vulkan call, as on Linux, and accept the
options above; `mist run --android --release` is the one to judge speed by.

It needs a JDK (17 or newer) and, from the Android SDK, `platform-tools`, `build-tools`,
a platform and an NDK. The newest installed of each is used. The SDK is looked for in
`ANDROID_HOME`, else `~/Android/Sdk`; `mist doctor` shows what is missing. The phone
needs Android 13, a 64-bit ARM processor, Vulkan 1.3 and USB debugging turned on.

Give the app its permanent name and its title in the game's `CMakeLists.txt`. The
version comes from `project(... VERSION 1.2)`, and the icon from `icon.png` beside it:

    mist_add_game(mygame src/main.cpp APP_ID com.mycompany.mygame TITLE "My Game")

Every build is signed with the debug key in `~/.android`, so none can go to a store yet.

## Scenes

A game is made of scenes, such as a menu and levels. Each is a class with its own `world`,
`collision`, `camera`, `sun` and `style`:

    struct Session { int coins = 0; };             // what the scenes share

    class Level : public Scene {
        Session& session_;
        int number_;

    public:
        Level(Session& session, int number) : session_(session), number_(number) {}
        void init(Engine& engine) override;                // once: load files, fill the world
        void update(Engine& engine) override;              // 60 times a second
        void draw(Engine& engine, float alpha) override;   // every frame: the camera and the UI
    };

    class MyGame : public Game {
        Session session_;                          // lives as long as the game runs

    public:
        void init(Engine& engine) override { engine.go_to<Level>(session_, 1); }
    };

    MIST_GAME(MyGame)

`samples/slimes` is a small game built this way, with a file for each scene.

`engine.go_to<Level>(session_, 2)` works from anywhere, and gives its arguments to the scene's
constructor. The change happens before the next update, so whatever is running is finished first.
The old scene is destroyed before the new one's `init`.

What a scene loads with its own `load_texture()`, `load_model()`, `load_sound()` and
`load_music()` is unloaded when it ends, except for files the next scene loads as well. What is
loaded from `engine` stays. Loading a file twice costs nothing and gives the same handle. An
empty handle, such as `Texture{}`, stands for nothing and may be used anywhere: it is drawn in a
plain colour, not at all, or is silent. A file that is missing or broken ends the game with a
message; a handle whose file has been unloaded is only reported in the log.

For a pause menu, call `freeze()` in each update that is to be skipped. Characters, animations
and sounds then stand still; the music plays on.

## Input

A game names what the player can do, once, in `Game::init`, with all the ways to do it:

    engine.input.stick("move", {Keys::Wasd, Keys::Arrows, Pad::LeftStick, OnScreen::LeftStick});
    engine.input.action("jump", {Key::Space, Pad::South, OnScreen::Button});
    engine.input.action("menu", {Key::Escape, Pad::Start});

    vec3 walk = camera.on_ground(input.stick("move")) * 4.0f;      // in Scene::update
    if (input.pressed("jump")) ...                                 // also down() and released()

Asking for a name that was never given stops the game with a message that lists the names there
are. Giving a name again replaces its keys, for a settings menu. Keys are meant by their place on
a US keyboard, so WASD is in the same spot on every one. Any other four keys make a stick with
`Keys{.up = Key::I, .down = Key::K, .left = Key::J, .right = Key::L}`. Single keys can be asked
for without a name: `input.pressed(Key::F1)`.

Gamepads can be plugged in at any time, and all act as one. `Pad::South` is the lowest of the
four buttons: A on an Xbox pad, cross on a PlayStation one.

What only makes sense at times can go into a group, and be turned off as a whole:

    engine.input.action("jump", {Key::Space, OnScreen::Button}, {.group = "walking"});
    engine.input.enable("walking", !paused);

On a phone the player sees sticks at the lower left and right, which move to where the thumb lands,
and a button at the lower right: each if something that is on uses `OnScreen::LeftStick`,
`OnScreen::RightStick` or `OnScreen::Button`. They hide while keys, a gamepad or the mouse are used. `engine.controls` says
how they look, such as `engine.controls.button_label = "Jump"`.

`input.pointers` lists all other fingers, and the mouse, in UI units and in pixels.

## Entities

A scene creates entities in its `world` from components, which are plain structs.
The engine draws everything that has a `Transform` and a `Sprite` or `Mesh`, smoothly
between updates. Loops may create, destroy and change entities freely:

    Entity hero = world.create(Transform{}, Sprite{.texture = hero_png}, Health{3});
    world.each<Health, const Transform>([&](Entity e, Health& h, const Transform& t) {
        if (h.points == 0) world.destroy(e);
    });

An object is made of components, so a function that puts them together is all it takes to have
many of a kind, and behaviour is a function over everything that has a component:

    Entity spawn_knight(World& world, const Session& s, vec3 at) {
        const Entity knight = world.create(Transform{at}, Sprite{.texture = s.knight}, Health{3});
        world.create(Attached{knight, {.position = {0.4f, 1, 0}}}, PointLight{.radius = 4});
        return knight;
    }

`Attached` makes an entity a part of another: it moves and turns with it, and is destroyed when
the other one is. Its `offset` may change at any time, and `world.remove<Attached>(e)` lets it go.
A `Transform` is always in the world; the engine sets that of attached entities. The parts of one
object do not block or touch each other, so a sword can have a trigger of its own.

`world.teleport(e, position)` moves something at once, with all that is attached to it, where
changing its `Transform` would show it sliding there. `world.drawn_at(e, alpha)` is where it is
drawn, for the camera.

## Animation

A `Clip` lists frames of a sprite sheet; an `Animation` component plays one on the
entity's `Sprite`. `play()` can be called on every update, since it does not restart
the clip that is already playing. `finished()` tells when a clip that does not loop
is over, and `facing_view()` picks the view for the direction a character faces:

    Clip walk{.texture = sheet, .frames = grid_frames(8, 4, 0, 6), .fps = 10};
    world.get<Animation>(hero).play(walk);

Clips are not copied, so keep them where they are, for example in the scene.

## Collision

A `Collider` (box, upright capsule or model) makes an entity solid; a tilted box is a ramp.
A `Character` walks, jumps, climbs steps, slides along walls and rides moving boxes:

    world.create(Transform{}, Collider{.size = {24, 1, 16}, .offset = {0, -0.5f, 0}});
    Entity hero = world.create(Transform{}, Sprite{}, Character{}, Collider::capsule(0.6f, 1.5f));

    Character& c = world.get<Character>(hero); // in Scene::update
    c.walk(camera.on_ground(input.stick("move")) * 4.0f); // up is away from the camera
    if (input.pressed("jump") && c.grounded) c.velocity.y = 7;

`collision` has `raycast()`, `overlap()` and `touches()`, the list of what is
inside colliders marked `trigger`. Each update runs in this order, so what the game
sets takes effect at once and what it reads is the outcome of the update before:

1. `Scene::update`
2. characters move, one after the other, and then what is attached to something
3. touches are found
4. animations set their sprites
5. sounds move with their entities

It is not a physics simulation: nothing but characters moves by itself, and characters
do not push things. Triggers look at where things are after each update, so something
fast can pass through a small one unnoticed. A moving box pushes characters out of its
way, but one that moves further in an update than it is thick can pass them by.

### Crowds

Characters and colliders are made for some dozens of things that push, climb and slide. For swarms,
move the entities yourself and let a `Grid` say what is near what:

    enemies.clear();                               // a Grid<Entity>, filled anew in each update
    world.each<const Transform, const Enemy>([&](Entity e, const Transform& t, const Enemy&) {
        enemies.add(t.position, e);
    });
    enemies.each(bomb, 3, [&](Entity e, vec3 at) { ... });          // all within 3 metres
    if (auto* target = enemies.nearest(hero, 10)) shoot_at(target->position);

## Models

    Model house = load_model("house.glb");
    world.create(Transform{.position = {4, 0, -2}}, Mesh{.model = house});

`.glb` and `.gltf` files work, with embedded or separate PNG textures. The engine uses
positions, normals, one set of texture coordinates, the base colour and its texture, and
opaque or masked materials. Textures always repeat; those whose sampler does not ask for
linear filtering get hard pixels. Animated models are shown at rest. Files with skinning,
morph targets, compression or see-through materials are refused with a message saying why.

To make a model solid, give the entity a collider with its exact shape:

    world.create(Transform{}, Mesh{.model = level}, Collider::mesh(level));

All of it is solid, except as the names of the objects in Blender say:

| Name ends in | Seen | Solid | For |
| --- | --- | --- | --- |
| `-nocol` | yes | no | grass, leaves, small decoration |
| `-colonly` | no | yes | invisible walls, a plain ramp over detailed stairs |

It also goes for the objects parented to that one, and Blender's `.001` after a copy's name
does no harm. Everything else is solid, leaves and other cut-out textures included.

Only the surface is solid, from both sides, so a model may have caves, arches and rooms. But
whoever is put wholly inside a closed one stays there. Characters and triggers need a box or
capsule. Size hardly matters: 100 characters on 12,800 triangles took 0.2 ms per update on a
laptop. A level's own fine detail is better left out with `-nocol` all the same, since every
small ledge is something to bump into.

## Light

`sun` has a direction, a colour and an ambient colour, and casts shadows. Its
defaults show textures in full sunlight in their own colours. A `PointLight` shines from
its entity's `Transform`, without shadows; the 8 that matter most around the camera's
target are used. Colours are linear and may exceed 1.

    sun.color = {0.5f, 0.3f, 0.2f};
    world.create(Transform{.position = {0, 2, 0}}, PointLight{.color = {1, 0.7f, 0.3f}, .radius = 6});

Sprites that turn to the camera are lit like the ground they stand on, whichever way they
face, and their shadow is that of a card turned to the sun. `Ground` and `Fixed` sprites
are lit as the flat surfaces they are. `Sprite{.lit = false}` keeps a sprite's own colours
and casts no shadow. Neither do `blend` and `Ground` sprites.

## Styles

`style` says how a scene is drawn, and may change at any time, so each scene can look like a
game of its own. In the diorama, L switches between three looks.

    Style ink{.surface = load_surface("ink"),                  // in init
              .settings = {{"spacing", 6}},
              .effects = {{load_effect("outline"), {{"width", 2.5f}}}},
              .background = {0.86f, 0.80f, 0.68f}};
    style = ink;
    style.effects[0].settings["width"] = 4;                    // at any time

Shaders are Slang files in the game's `shaders/` directory, compiled by the build. A surface
shader, `ink.surface.slang`, decides how models and sprites look:

    import mist.surface;

    struct Settings { float bands; };
    [[vk::binding(0, 2)]] ConstantBuffer<Settings> settings;

    float3 shade(Surface s) { return s.color * ceil(s.sun() * settings.bands) / settings.bands; }

An effect shader, `outline.effect.slang`, changes the finished picture, and knows how far away
everything in it is. Effects run in the order of the list:

    import mist.effect;

    float3 effect(float2 pixel) { return color_at(pixel) * (distance_at(pixel) < 20 ? 1 : 0.5); }

`engine/shaders/mist/` lists what they can use: `s.light()`, `normal_at()`, `noise()`, `time()`
and so on. Settings are numbers, vectors and bools, found by name; those not set are 0. Colours
are linear and may exceed 1 between effects. Other `.slang` files in the directory can be
imported by these. The UI is drawn after all effects. `style.resolution` draws the scene in
fewer, larger pixels.

In a debug build on a computer, saving a shader changes the running game. If it does not
compile, the error is shown and the old one stays. Without effects the scene is drawn directly
to the screen; every effect costs time, most of all on phones.

For an editor's Slang support, add `engine/shaders` to its search paths.

## Sound

WAV, MP3 and FLAC files work. Sounds are decoded when loaded, for playing many at once;
music is kept compressed and decoded as it plays:

    Sound jump = load_sound("jump.wav");
    Music night = load_music("night.flac");

    engine.audio.play(jump, {.volume = 0.6f});
    engine.audio.play_at(splash, {4, 0, -2});
    engine.audio.play_music(night);            // fades over from what was playing
    engine.audio.music_volume = 0.5f;          // also master_volume, effects_volume

A `SoundSource` component plays from its entity, follows it, and stops when it goes:

    world.create(Transform{.position = {0, 2, 0}}, SoundSource{.sound = hum, .max_distance = 9});

`play()` returns a `Voice` for stopping, pausing or changing that one sound; using it after
the sound has ended does nothing. `Scene::freeze()` holds all sounds but the music, as
`pause_effects()` does. When a scene ends, its sounds in the world and its loops stop, and music
that the next one does not load fades out. Sounds in the world
are heard from the camera's target, facing as the camera does, and by default fall silent at
30 metres; set `audio.listener` to hear from somewhere else.

At most 32 sounds play at once. One more replaces the quietest, or is not played if it is
the quietest itself. The mix is not limited: many loud sounds together will distort, so
leave some room. On Android the sound device is released while the game is in the
background. Without a usable device the game runs on in silence.

## Text and UI

`engine.ui` draws text, images, boxes and buttons over the scene. You keep nothing of it
from frame to frame: call it for all that should be seen in every `Scene::draw`, after setting
the camera.

    engine.load_font("DejaVuSans.ttf");            // in init; the first font is the default

    Ui& ui = engine.ui;                            // in draw
    ui.text("Score " + std::to_string(score), {Anchor::TopLeft, {20, 20}}, {.size = 34, .outline = 2.5f});
    if (ui.button("Play again", {Anchor::Center, {0, 60}})) restart();
    if (auto at = engine.to_ui(head)) ui.text("Bob", {*at, Anchor::Bottom}); // a name tag

Sizes are in UI units: the screen is 720 of them high on every device, and more in windows
narrower than 4:3. `ui.scale` makes everything larger. An `Anchor` pins things to the nine
points of the safe area, which leaves out the camera cutout and the strips where Android
takes swipes; the scene still fills the whole screen. Colours are linear, as everywhere.

Rows and columns find the places by themselves, and can be inside each other:

    ui.column(Anchor::Center, {.gap = 16, .panel = true}, [&] {
        ui.text("Paused", {.size = 44});
        if (ui.button("Continue")) paused = false;
        ui.slider("Music", engine.audio.music_volume);       // from 0 to 1, or {.min, .max, .step}
        ui.toggle("Shadows", shadows);                       // these change the value themselves
        ui.row({.gap = 8}, [&] { ... });
    });

So everything is drawn in one of two ways: with a `Place`, on its own, or without one, in a row or
column. There are also `image`, `progress` (a health bar), `space`, and `scroll`, a column that
shows a part of itself and is moved by dragging or the mouse wheel. The function given to them
runs once, at once.

What is in rows and columns can be reached without touch or mouse: arrow keys, WASD and gamepads
select, Enter, Space and `Pad::South` press, left and right move a slider. A key that presses
something in a menu does not reach the game. Buttons with a `Place` of their own are left out, so a
"Menu" button shown during play does not get in the way of walking; `{.keys = false}` does the same
for a whole row or column.

`engine.ui.theme` holds the font, colours and sizes of everything that does not name its own. Set it
in `Game::init` for the whole game.

Text is UTF-8. Letters are drawn when first needed, at the exact size in pixels they are shown
at, so they stay sharp in any window. Latin, Greek and Cyrillic work with a font that has them;
scripts that join or reorder letters, such as Arabic and Hindi, do not.

A press belongs to what was on the screen when it began. If that is a button, the game and the
touch controls never hear of it. It counts as a click when it is let go on the same button, and
the click waits until `button()` is called, so call it from `draw`, which runs once per frame,
rather than from `update`, which may run several times or not at all.

## Tests

    cmake -S tests -B build/tests -G Ninja && cmake --build build/tests
    ctest --test-dir build/tests -j2 --output-on-failure

## Layout

| Path | Contents |
| --- | --- |
| `engine/include/mist/mist.h` | the public API: start reading here |
| `engine/include/mist/scene.h`, `camera.h` | a level or menu with a world of its own; where it is seen from |
| `engine/include/mist/ecs.h` | entities and components (`World`) |
| `engine/include/mist/components.h` | components the engine understands |
| `engine/include/mist/animation.h` | sprite sheet animation |
| `engine/include/mist/collision.h` | colliders, characters, triggers and queries |
| `engine/include/mist/grid.h` | what is near a place, for crowds |
| `engine/include/mist/audio.h` | sounds and music |
| `engine/include/mist/model.h`, `light.h` | models, the sun and point lights |
| `engine/include/mist/style.h` | how the scene is drawn: shaders, effects and their settings |
| `engine/include/mist/ui.h`, `font.h` | text, buttons, menus and their looks |
| `engine/include/mist/input.h`, `pointer.h` | keys, gamepads and named actions; fingers, the mouse and the touch controls |
| `engine/src/app.cpp`, `scene.cpp` | loop, lifecycle; changing scenes |
| `engine/src/library.cpp`, `slots.h` | loaded files and who needs them; handles |
| `engine/src/internal.h` | what the engine can do with the public classes and games cannot |
| `engine/src/input_state.cpp`, `pointers.cpp` | what is held and what it is called; who a press belongs to, and what keys select |
| `engine/src/input.cpp`, `window.cpp`, `log.cpp` | the system's side of these, through SDL, which games never see |
| `engine/src/attached.cpp` | keeps attached entities with their parents |
| `engine/src/collision.cpp`, `shapes.cpp` | moving characters; the geometry of each shape |
| `engine/src/triangles.cpp` | finds the triangles of a solid model near a place |
| `engine/src/renderer.cpp` | puts a frame together from the passes |
| `engine/src/sprite_pass.cpp`, `mesh_pass.cpp` | draw sprites and models |
| `engine/src/effect_pass.cpp`, `canvas.cpp` | effects, and the images they read |
| `engine/src/style_shaders.cpp`, `settings.cpp` | loading the game's shaders; finding their settings |
| `engine/src/shader_watch.cpp` | compiles shaders again when they change |
| `engine/src/ui.cpp`, `overlay_pass.cpp` | what the UI consists of, rows and columns; drawing it |
| `engine/src/text.cpp`, `glyph_atlas.cpp` | fonts and layout; the image that holds the letters |
| `engine/src/lighting.cpp`, `light_math.cpp` | light data and the shadow map; fitting it and picking lights |
| `engine/src/audio.cpp`, `audio_output.cpp` | what plays and how loud; the device, or a file |
| `engine/src/gltf.cpp`, `assets.cpp` | reading glTF, files and PNGs |
| `engine/src/gpu.cpp`, `swapchain.cpp`, `textures.cpp` | Vulkan device, window images, textures |
| `engine/shaders/` | Slang shaders, compiled into the library; games import those in `mist/` |
| `cmake/shaders.cmake` | compiles the shaders of the engine and of games |
| `cmake/mist.cmake` | `mist_add_game()`, used by games |
| `cmake/android.cmake`, `engine/android/` | packing the APK; the Java and XML parts of an app |
| `tools/cli/` | the `mist` command, which also finds the engine version of a game |
| `templates/game/` | what `mist new` copies |
| `samples/slimes/` | example of a whole game: a menu, two levels in different styles, a file for each part. Start here |
| `samples/meadow/` | example game made of sprites |
| `samples/playground/` | example of animation and collision; `make_assets.py` makes its textures and sounds |
| `samples/diorama/` | example 3D scene in three styles; `make_scene.py` writes its model, `make_sounds.py` its sounds |
| `tests/` | unit tests, a benchmark of collision, and runs of the samples and of three test games, for the UI, styles and scenes, checked by the Vulkan validation layers |

## Status

Works on Linux. The Windows code paths are untested. Android works on the one phone
tried so far (Adreno 810, Android 17), without release signing. Sound is checked by
measuring it, not yet by ear. No text input yet.
Gamepads are tested with made-up events only, not yet with a real one.
Game shaders cannot move vertices, use textures of their own or differ between objects yet.
