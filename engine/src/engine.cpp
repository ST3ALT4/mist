#include "assets.h"
#include "internal.h"
#include "renderer.h"

#include <stdexcept>
#include <utility>

namespace mist {

Engine::Engine(Renderer& renderer) : impl_(std::make_unique<Impl>(renderer, audio)) {}
Engine::~Engine() = default;

Texture Engine::load_texture(const std::string& path, Filter filter) {
    return impl_->library.load_texture(impl_->files, path, filter);
}
Texture Engine::create_texture(int width, int height, const uint8_t* rgba, Filter filter) {
    return impl_->library.create_texture(impl_->files, width, height, rgba, filter);
}
Model Engine::load_model(const std::string& path) { return impl_->library.load_model(impl_->files, path); }
Sound Engine::load_sound(const std::string& path) { return impl_->library.load_sound(impl_->files, path); }
Music Engine::load_music(const std::string& path) { return impl_->library.load_music(impl_->files, path); }
Font Engine::load_font(const std::string& path) { return Internal::of(ui).fonts.load(read_asset(path), path); }
SurfaceShader Engine::load_surface(const std::string& name) { return impl_->library.renderer().load_surface(name); }
EffectShader Engine::load_effect(const std::string& name) { return impl_->library.renderer().load_effect(name); }

void Engine::draw(const Transform& t, const Sprite& sprite) { impl_->library.renderer().submit(t, sprite); }
void Engine::draw(const Transform& t, const Mesh& mesh) { impl_->library.renderer().submit(t, mesh); }
void Engine::draw(const Transform& t, const PointLight& light) { impl_->library.renderer().submit(t, light); }

std::optional<vec2> Engine::to_ui(vec3 point) const {
    if (!impl_->scene) return {};
    return impl_->scene->camera.to_screen(point, ui.size());
}

void Engine::go_to(std::unique_ptr<Scene> scene) {
    if (!scene) throw std::logic_error("go_to() needs a scene");
    impl_->next = std::move(scene);
}

void Engine::quit() { impl_->quit = true; }

} // namespace mist
