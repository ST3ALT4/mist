# Changes

Each 0.x may break games made with the one before; what to change is listed here. Releases
such as 0.1.1 only fix things. See "Versions" in the README.

## 0.3.0 (in progress)

- `OnScreen::Stick` is now `OnScreen::LeftStick`, and there is an `OnScreen::RightStick`.
- `Grid` finds what is near a place, for crowds of enemies and bullets.

## 0.2.0

Games are now made of scenes. To upgrade:

- Move `update` and `draw`, and most of `init`, from your `Game` into a class derived from
  `Scene`. `Game` keeps `configure` and `init`, which must call `engine.go_to<YourScene>()`.
- `engine.world`, `collision`, `camera`, `sun` and `style` are members of the scene: drop `engine.`.
- `engine.audio.load_sound` and `load_music` are now `load_sound` and `load_music`, of the scene
  or of `engine`. What a scene loads is unloaded with it; what `engine` loads stays.
- `Game::dt` is `Scene::dt`.
- `Scene::freeze()` replaces pausing by hand.
- `Camera::on_ground(stick)` turns a stick into a direction on the ground.
- Default handles stand for nothing and can be used everywhere. A `Collider::mesh` without a model
  is no longer an error but is not solid, and drawing an empty `Model` draws nothing.
- Input has names. Give them in `Game::init`; to keep what 0.1 did:

      engine.input.stick("move", {Keys::Wasd, Keys::Arrows, Pad::LeftStick, OnScreen::Stick});
      engine.input.action("jump", {Key::Space, Pad::South, OnScreen::Button});

  `input.move` is then `input.stick("move")`, and `input.action` is `input.pressed("jump")`.
- Keys are `Key::Escape` instead of `SDL_SCANCODE_ESCAPE`. SDL is no longer visible to games;
  `log()` replaces `SDL_Log()`.
- `TouchControls::stick` and `action` are gone: the controls show if something uses them. Turn them
  off with a group and `input.enable()`. `action_label`, `action_offset` and `action_size` are now
  `button_label`, `button_offset` and `button_size`.
- Gamepads work.
- `Attached` makes an entity a part of another, which it follows and is destroyed with.
- `world.teleport(e, position)` replaces changing a `Transform` and removing `Previous`.
  `world.drawn_at(e, alpha)` is short for `interpolated(world, e, alpha).position`.
- `Character::walk(velocity)` sets `x` and `z`.
- The size of a button is part of its style: `ui.button("Play", place, {.size = {260, 80}})`.
- `ui.row`, `column` and `scroll` place what is in them, and keys and gamepads work there. New:
  `toggle`, `slider`, `progress` and `space`.
- A menu takes the keys that press something in it: they do not reach the game as well.
- `ui.theme` has the font, colours and sizes used where a style names none. `TextStyle{}` no longer
  holds a size and colour of its own, but stands for the theme's.
- `mist new` makes a game with a file for its first scene.
- What only the engine should call, such as `Audio::step` and `Collision::step`, is private.

## 0.1.0

The first numbered version. Games name the engine version they are built with in
`.mist-version`.
