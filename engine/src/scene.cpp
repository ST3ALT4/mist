#include "internal.h"
#include "renderer.h"

#include <stdexcept>
#include <utility>

namespace mist {

Scene::Scene() : impl_(std::make_unique<Impl>()) {}
Scene::~Scene() = default;

namespace {
Library& opened(Library* library) {
    if (!library) throw std::logic_error("a scene can load files from Scene::init on, not in its constructor");
    return *library;
}
} // namespace

Texture Scene::load_texture(const std::string& path, Filter filter) {
    return opened(impl_->library).load_texture(impl_->files, path, filter);
}
Texture Scene::create_texture(int width, int height, const uint8_t* rgba, Filter filter) {
    return opened(impl_->library).create_texture(impl_->files, width, height, rgba, filter);
}
Model Scene::load_model(const std::string& path) { return opened(impl_->library).load_model(impl_->files, path); }
Sound Scene::load_sound(const std::string& path) { return opened(impl_->library).load_sound(impl_->files, path); }
Music Scene::load_music(const std::string& path) { return opened(impl_->library).load_music(impl_->files, path); }
SurfaceShader Scene::load_surface(const std::string& name) {
    return opened(impl_->library).renderer().load_surface(name);
}
EffectShader Scene::load_effect(const std::string& name) {
    return opened(impl_->library).renderer().load_effect(name);
}

void Scene::freeze() { impl_->frozen = true; }

void Internal::change_scene(Engine& engine) {
    Engine::Impl& impl = of(engine);
    if (!impl.next) return;
    // The files go last, so that those the new scene uses too stay loaded.
    Library::Owner old_files;
    if (impl.scene) {
        end_scene(engine.audio);
        std::swap(old_files, of(*impl.scene).files);
        impl.scene.reset();
    }
    impl.scene = std::move(impl.next);
    of(*impl.scene).library = &impl.library;
    use(impl.scene->collision, impl.library.solid_models());
    impl.scene->init(engine);
    impl.scene->collision.refresh(); // so that the first update can already ask about the level
    impl.library.release(old_files);
}

} // namespace mist
