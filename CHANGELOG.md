# Changes

Each 0.x may break games made with the one before; what to change is listed here. Releases
such as 0.1.1 only fix things. See "Versions" in the README.

## 0.2.0 (in progress)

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
- What only the engine should call, such as `Audio::step` and `Collision::step`, is private.

## 0.1.0

The first numbered version. Games name the engine version they are built with in
`.mist-version`.
