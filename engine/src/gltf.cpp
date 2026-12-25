#include "gltf.h"

#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <string_view>

#include <SDL3/SDL_log.h>
#include <glm/gtc/type_ptr.hpp>

#define CGLTF_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#include <cgltf.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace mist {
namespace {

const char* describe(cgltf_result result) {
    switch (result) {
    case cgltf_result_data_too_short: return "the file is cut short, or refers to data outside itself";
    case cgltf_result_unknown_format: return "not a glTF file, or its data is stored in an unknown way";
    case cgltf_result_invalid_json: return "broken JSON";
    case cgltf_result_legacy_gltf: return "glTF 1.0 is not supported";
    case cgltf_result_out_of_memory: return "out of memory";
    default: return "not valid glTF";
    }
}

class Loader {
public:
    using Read = std::function<std::vector<uint8_t>(const std::string&)>;
    Loader(const std::string& path, const Read& read) : path_(path), read_(read) {}

    ModelData load() {
        const std::vector<uint8_t> file = read_(path_);
        cgltf_data* parsed = nullptr;
        check(cgltf_parse(&options_, file.data(), file.size(), &parsed));
        const std::unique_ptr<cgltf_data, decltype(&cgltf_free)> owner(parsed, cgltf_free);
        const cgltf_data& gltf = *parsed;

        check_extensions(gltf);
        load_buffers(*parsed);
        check(cgltf_validate(parsed));
        if (gltf.skins_count) fail("skinned meshes are not supported");
        if (gltf.animations_count) SDL_Log("'%s' is animated; showing it in its resting pose", path_.c_str());

        const cgltf_scene* scene = gltf.scene ? gltf.scene : gltf.scenes_count ? gltf.scenes : nullptr;
        if (!scene) fail("it has no scene");
        for (size_t i = 0; i < scene->nodes_count; ++i) add_node(*scene->nodes[i], Use::Both);
        if (out_.parts.empty()) fail("its scene has no meshes that can be seen");
        return std::move(out_);
    }

private:
    enum class Use { Both, Seen, Solid };

    // What the end of an object's name says it is for. Blender adds .001 and so on to the names of copies.
    static Use use_of(const cgltf_node& node, Use parent) {
        std::string_view name = node.name ? node.name : "";
        const size_t dot = name.find_last_of('.');
        if (dot != name.npos && dot + 1 < name.size() && name.find_first_not_of("0123456789", dot + 1) == name.npos)
            name = name.substr(0, dot);
        return name.ends_with("-nocol") ? Use::Seen : name.ends_with("-colonly") ? Use::Solid : parent;
    }

    [[noreturn]] void fail(const std::string& why) const {
        throw std::runtime_error("cannot load model '" + path_ + "': " + why);
    }
    void check(cgltf_result result) const {
        if (result != cgltf_result_success) fail(describe(result));
    }

    void check_extensions(const cgltf_data& gltf) const {
        for (size_t i = 0; i < gltf.extensions_required_count; ++i) {
            const std::string_view name = gltf.extensions_required[i];
            // Quantized vertices are read like any others.
            if (name != "KHR_mesh_quantization") fail("it needs " + std::string(name) + ", which is not supported");
        }
    }

    // URIs in the file are relative to the file.
    std::string resolve(const char* uri) const {
        std::string decoded = uri;
        decoded.resize(cgltf_decode_uri(decoded.data()));
        return path_.substr(0, path_.find_last_of('/') + 1) + decoded;
    }

    std::vector<uint8_t> read_uri(const char* uri) const {
        try {
            return read_(resolve(uri));
        } catch (const std::exception& e) {
            fail(e.what());
        }
    }

    void load_buffers(cgltf_data& gltf) {
        external_.reserve(gltf.buffers_count); // cgltf keeps pointers into these
        for (size_t i = 0; i < gltf.buffers_count; ++i) {
            cgltf_buffer& b = gltf.buffers[i];
            if (!b.uri || std::strncmp(b.uri, "data:", 5) == 0) continue;
            external_.push_back(read_uri(b.uri));
            if (external_.back().size() < b.size) fail("'" + std::string(b.uri) + "' is cut short");
            b.data = external_.back().data();
            b.data_free_method = cgltf_data_free_method_none;
        }
        check(cgltf_load_buffers(&options_, &gltf, nullptr)); // the ones inside the file
        for (size_t i = 0; i < gltf.buffers_count; ++i)
            if (!gltf.buffers[i].data) fail("a buffer has no data");
    }

    void add_node(const cgltf_node& node, Use parent) {
        const Use use = use_of(node, parent);
        if (node.has_mesh_gpu_instancing) fail("EXT_mesh_gpu_instancing is not supported");
        if (node.mesh) {
            mat4 world;
            cgltf_node_transform_world(&node, glm::value_ptr(world));
            for (size_t i = 0; i < node.mesh->primitives_count; ++i) {
                if (use != Use::Seen) add_solid(node.mesh->primitives[i], world);
                if (use != Use::Solid) add_primitive(node.mesh->primitives[i], world);
            }
        }
        for (size_t i = 0; i < node.children_count; ++i) add_node(*node.children[i], use);
    }

    void check_supported(const cgltf_primitive& p) const {
        if (p.type != cgltf_primitive_type_triangles) fail("only triangle lists are supported");
        if (p.has_draco_mesh_compression) fail("Draco compression is not supported");
        if (p.targets_count) fail("morph targets are not supported");
        if (!cgltf_find_accessor(&p, cgltf_attribute_type_position, 0)) fail("a mesh has no positions");
    }

    void add_solid(const cgltf_primitive& p, const mat4& world) {
        check_supported(p);
        const cgltf_accessor* positions = cgltf_find_accessor(&p, cgltf_attribute_type_position, 0);
        const size_t count = p.indices ? p.indices->count : positions->count;
        if (count % 3) fail("a mesh has an incomplete triangle");
        for (size_t i = 0; i < count; ++i) {
            vec3 corner;
            read(positions, p.indices ? cgltf_accessor_read_index(p.indices, i) : i, corner);
            out_.solid.push_back(vec3(world * vec4(corner, 1)));
        }
    }

    void add_primitive(const cgltf_primitive& p, const mat4& world) {
        check_supported(p);
        const int uv_set = p.material ? p.material->pbr_metallic_roughness.base_color_texture.texcoord : 0;
        const cgltf_accessor* positions = cgltf_find_accessor(&p, cgltf_attribute_type_position, 0);
        const cgltf_accessor* normals = cgltf_find_accessor(&p, cgltf_attribute_type_normal, 0);
        const cgltf_accessor* uvs = cgltf_find_accessor(&p, cgltf_attribute_type_texcoord, uv_set);
        if (!normals) fail("a mesh has no normals; export it with normals");
        ModelData::Part& part = part_for(p.material);
        if (part.image >= 0 && !uvs) fail("a textured mesh has no texture coordinates");

        const glm::mat3 linear(world);
        const glm::mat3 normal_matrix = glm::transpose(glm::inverse(linear));
        const uint32_t first = uint32_t(out_.vertices.size());
        for (size_t i = 0; i < positions->count; ++i) {
            ModelData::Vertex v{};
            read(positions, i, v.position);
            read(normals, i, v.normal);
            if (uvs) read(uvs, i, v.uv);
            v.position = vec3(world * vec4(v.position, 1));
            const vec3 normal = normal_matrix * v.normal;
            const float length = glm::length(normal);
            v.normal = length > 0 ? normal / length : vec3(0, 1, 0); // a flattened mesh may leave none
            out_.vertices.push_back(v);
        }

        const size_t count = p.indices ? p.indices->count : positions->count;
        if (count % 3) fail("a mesh has an incomplete triangle");
        // A mirroring transform turns triangles inside out; turn them back.
        const bool mirrored = glm::determinant(linear) < 0;
        for (size_t i = 0; i < count; ++i) {
            const size_t corner = mirrored ? i - i % 3 + (2 - i % 3) : i;
            part.indices.push_back(first + uint32_t(p.indices ? cgltf_accessor_read_index(p.indices, corner) : corner));
        }
    }

    template <class V>
    void read(const cgltf_accessor* accessor, size_t i, V& out) const {
        if (cgltf_num_components(accessor->type) != size_t(V::length()) ||
            !cgltf_accessor_read_float(accessor, i, glm::value_ptr(out), V::length()))
            fail("a vertex attribute has the wrong type");
    }

    ModelData::Part& part_for(const cgltf_material* material) {
        const auto [found, is_new] = part_of_.try_emplace(material, out_.parts.size());
        if (!is_new) return out_.parts[found->second];

        ModelData::Part part;
        if (material) {
            const std::string name = material->name ? material->name : "unnamed";
            if (material->alpha_mode == cgltf_alpha_mode_blend)
                fail("material '" + name + "' is see-through; only opaque and masked materials are supported");
            if (material->alpha_mode == cgltf_alpha_mode_mask) part.alpha_cutoff = material->alpha_cutoff;
            part.double_sided = material->double_sided;
            const cgltf_pbr_metallic_roughness& pbr = material->pbr_metallic_roughness;
            part.color = glm::make_vec4(pbr.base_color_factor);
            if (const cgltf_texture* texture = pbr.base_color_texture.texture) {
                if (!texture->image) fail("the texture of material '" + name + "' has no PNG image");
                part.image = image_for(*texture->image);
                if (texture->sampler && texture->sampler->mag_filter == cgltf_filter_type_linear)
                    part.filter = Filter::Linear;
            }
        }
        return out_.parts.emplace_back(std::move(part));
    }

    int image_for(const cgltf_image& image) {
        const auto [found, is_new] = image_of_.try_emplace(&image, int(out_.images.size()));
        if (!is_new) return found->second;

        const bool inside = image.uri && std::strncmp(image.uri, "data:", 5) == 0;
        const std::string name = image.name ? image.name : image.uri && !inside ? image.uri : "unnamed";
        std::vector<uint8_t> bytes;
        if (const cgltf_buffer_view* view = image.buffer_view) {
            const uint8_t* start = cgltf_buffer_view_data(view);
            bytes.assign(start, start + view->size);
        } else if (inside) {
            bytes = decode_data_uri(image.uri);
        } else if (image.uri) {
            bytes = read_uri(image.uri);
        }
        static constexpr uint8_t kSignature[] = {0x89, 'P', 'N', 'G'};
        if (bytes.size() < 4 || std::memcmp(bytes.data(), kSignature, 4) != 0)
            fail("image '" + name + "' is not a PNG, the only supported format");
        out_.images.push_back(decode_png(bytes.data(), bytes.size(), path_ + ": " + name));
        return found->second;
    }

    std::vector<uint8_t> decode_data_uri(std::string_view uri) const {
        const size_t comma = uri.find(";base64,");
        if (comma == uri.npos) fail("an image is stored in an unknown way");
        uri.remove_prefix(comma + 8);
        while (uri.ends_with('=')) uri.remove_suffix(1);
        const size_t size = uri.size() * 3 / 4;
        void* data = nullptr;
        check(cgltf_load_buffer_base64(&options_, size, uri.data(), &data));
        const auto* bytes = static_cast<const uint8_t*>(data);
        std::vector<uint8_t> result(bytes, bytes + size);
        std::free(data);
        return result;
    }

    const std::string& path_;
    const Read& read_;
    const cgltf_options options_{};
    std::vector<std::vector<uint8_t>> external_;
    std::map<const cgltf_material*, size_t> part_of_;
    std::map<const cgltf_image*, int> image_of_;
    ModelData out_;
};

} // namespace

ModelData load_gltf(const std::string& path, const std::function<std::vector<uint8_t>(const std::string&)>& read) {
    return Loader(path, read).load();
}

} // namespace mist
