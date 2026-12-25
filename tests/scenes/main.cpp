// A game that changes scenes again and again, run with --frames, while the validation
// layers check that nothing is unloaded too early.
#include <mist/mist.h>

#include <stdexcept>
#include <string>
#include <vector>

using namespace mist;

namespace {
void expect(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(std::string("scenes test: ") + what);
}

struct Session {
    Texture kept;
    std::vector<Texture> old; // handles of scenes that are over
    std::vector<Model> old_models;
    int scenes = 0, alive = 0;
};
} // namespace

class Room : public Scene {
    Session& session_;
    int number_, updates_ = 0, frozen_ = 0;
    Entity walker_;
    vec3 stopped_{0};
    Texture own_;
    Model model_;

    uint32_t first_model() const { return session_.old_models.empty() ? 0 : session_.old_models[0].id; }

public:
    Room(Session& session, int number) : session_(session), number_(number) {
        ++session_.alive;
        bool refused = false;
        try {
            load_texture("hero.png");
        } catch (const std::logic_error&) {
            refused = true;
        }
        expect(refused, "constructors cannot load files");
    }
    ~Room() override { --session_.alive; }

    void init(Engine& engine) override {
        expect(session_.alive == 1, "the scene before is gone");
        expect(world.count() == 0, "each scene has a world of its own");
        const Texture hero = load_texture("hero.png");
        expect(hero.id == load_texture("hero.png").id, "loading again gives the same texture");
        expect(hero.id != load_texture("hero.png", Filter::Linear).id, "but not with another filter");
        expect(session_.kept.id == engine.load_texture("hero.png").id && hero.id == session_.kept.id,
               "scenes share what the game has loaded");
        // Every third room does without the model, so that it is unloaded.
        const Model before = session_.old_models.empty() ? Model{} : session_.old_models.back();
        if (number_ % 3 != 2) model_ = load_model("diorama.glb");
        if (number_ % 3 == 1) expect(before.id == model_.id, "the next scene takes over a file");
        if (number_ % 3 == 0) expect(before.id == 0 && model_.id != first_model(), "but not later ones");
        if (number_ % 3 != 2) load_music("night.wav");
        engine.audio.play_music(load_music("night.wav"));
        const uint8_t pixels[4] = {255, uint8_t(number_), 0, 255};
        own_ = create_texture(1, 1, pixels);
        for (const Texture& t : session_.old) expect(t.id != own_.id, "old handles are not used again");

        world.create(Transform{}, Mesh{model_}, Collider::mesh(model_));
        world.create(Transform{.position = {2, 1, 2}}, Mesh{}, Sprite{.texture = own_});
        world.create(Transform{.position = {-2, 1, 2}}, Collider::mesh({}), SoundSource{load_sound("hum.wav")});
        if (!session_.old.empty()) // logged once, and drawn plain
            world.create(Transform{.position = {0, 1, 2}}, Sprite{.texture = session_.old[0]}, Mesh{session_.old_models[0]});
        walker_ = world.create(Transform{.position = {-1.5f, 1, 2.5f}}, Sprite{.texture = hero}, Character{},
                               Collider::capsule(0.6f, 1.4f));
    }

    void update(Engine& engine) override {
        if (updates_ == 0 && model_.id)
            expect(collision.raycast({-1.5f, 3, 2.5f}, {0, -1, 0}, 10, ~0u, walker_).has_value(),
                   "the first update can already ask about the level");
        const vec3 at = world.get<Transform>(walker_).position;
        if (updates_ == 2) stopped_ = at;
        if (updates_ > 2 && updates_ <= 5) expect(at == stopped_, "nothing moves while frozen");
        if (updates_ == 7) expect(at != stopped_, "and goes on afterwards");
        if (updates_ >= 2 && updates_ < 5) freeze();
        if (++updates_ < 9) return;

        session_.old.push_back(own_);
        session_.old_models.push_back(model_);
        ++session_.scenes;
        // The last one asked for is the one that comes.
        engine.go_to<Room>(session_, -1);
        engine.go_to<Room>(session_, number_ + 1);
        expect(number_ >= 0, "a scene that was replaced never starts");
    }

    void draw(Engine& engine, float) override {
        // Loading may move what is loaded already, but not what is about to be drawn.
        const Transform at{.position = {3, 0, 0}};
        engine.draw(at, Mesh{model_});
        engine.draw(at, Mesh{load_model("./diorama.glb")}); // another path, so another model
        engine.draw(at, Sprite{.texture = load_texture("hero.png", Filter::Linear)});
    }
};

class Scenes : public Game {
    Session session_;

public:
    void init(Engine& engine) override {
        session_.kept = engine.load_texture("hero.png");
        engine.go_to<Room>(session_, 0);
    }
};

MIST_GAME(Scenes)
