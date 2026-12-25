#include "gltf.h"

#include "test.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <stdexcept>

using namespace mist;

namespace {

using Files = std::map<std::string, std::vector<uint8_t>>;

std::vector<uint8_t> bytes(const std::string& s) { return {s.begin(), s.end()}; }

ModelData load(const Files& files, const std::string& path) {
    return load_gltf(path, [&](const std::string& p) {
        const auto found = files.find(p);
        if (found == files.end()) throw std::runtime_error("cannot read '" + p + "'");
        return found->second;
    });
}

// The message of the error that loading ends in, or "" if it succeeds.
std::string error(const Files& files, const std::string& path = "a.gltf") {
    try {
        load(files, path);
    } catch (const std::exception& e) {
        return e.what();
    }
    return "";
}
bool mentions(const std::string& text, const std::string& part) { return text.find(part) != text.npos; }

std::string replaced(std::string text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from);
    if (at == text.npos) throw std::logic_error("nothing to replace: " + from);
    return text.replace(at, from.size(), to);
}

// One triangle: 3 positions, 3 normals (+Z), 3 uvs, 3 16-bit indices.
std::vector<uint8_t> triangle() {
    const float vertices[] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 1, 0, 0};
    const uint16_t indices[] = {0, 1, 2};
    std::vector<uint8_t> out(sizeof vertices + sizeof indices);
    std::memcpy(out.data(), vertices, sizeof vertices);
    std::memcpy(out.data() + sizeof vertices, indices, sizeof indices);
    return out;
}

const std::string kTriangle = R"({"asset":{"version":"2.0"},
"scene":0, "scenes":[{"nodes":[0]}],
"nodes":[{"children":[1],"translation":[10,0,0]}, {"mesh":0,"scale":[2,1,1]}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],
"materials":[{"name":"paint","pbrMetallicRoughness":{"baseColorFactor":[0.5,0.25,1,1]}}],
"accessors":[
 {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
 {"bufferView":0,"byteOffset":36,"componentType":5126,"count":3,"type":"VEC3"},
 {"bufferView":0,"byteOffset":72,"componentType":5126,"count":3,"type":"VEC2"},
 {"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],
"bufferViews":[{"buffer":0,"byteLength":96},{"buffer":0,"byteOffset":96,"byteLength":6}],
"buffers":[{"byteLength":102,"uri":"my%20mesh.bin"}]})";

Files files(const std::string& json) { return {{"a.gltf", bytes(json)}, {"my mesh.bin", triangle()}}; }

} // namespace

TEST(gltf_bakes_node_transforms) {
    // In a directory, so the .bin must be found beside the .gltf.
    const ModelData m = load({{"dir/a.gltf", bytes(kTriangle)}, {"dir/my mesh.bin", triangle()}}, "dir/a.gltf");
    CHECK(m.vertices.size() == 3);
    CHECK(m.vertices[0].position == vec3(10, 0, 0));
    CHECK(m.vertices[1].position == vec3(12, 0, 0));
    CHECK(m.vertices[0].normal == vec3(0, 0, 1));
    CHECK(m.vertices[1].uv == vec2(1, 1));
    CHECK(m.parts.size() == 1);
    CHECK(m.parts[0].indices == std::vector<uint32_t>({0, 1, 2}));
    CHECK(m.parts[0].color == vec4(0.5f, 0.25f, 1, 1));
    CHECK(m.parts[0].image == -1);
    CHECK(m.parts[0].alpha_cutoff == 0);
}

TEST(gltf_mirrored_node_keeps_triangles_facing_out) {
    const ModelData m = load(files(replaced(kTriangle, "[2,1,1]", "[-2,1,1]")), "a.gltf");
    const auto& i = m.parts[0].indices;
    const vec3 a = m.vertices[i[0]].position, b = m.vertices[i[1]].position, c = m.vertices[i[2]].position;
    CHECK(glm::dot(glm::cross(b - a, c - a), m.vertices[0].normal) > 0);
}

TEST(gltf_joins_primitives_by_material) {
    const std::string primitive =
        R"({"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0})";
    const ModelData same = load(files(replaced(kTriangle, primitive, primitive + "," + primitive)), "a.gltf");
    CHECK(same.parts.size() == 1);
    CHECK(same.parts[0].indices == std::vector<uint32_t>({0, 1, 2, 3, 4, 5}));

    std::string other = replaced(primitive, R"("material":0)", R"("material":1)");
    other = replaced(kTriangle, primitive, primitive + "," + other);
    other = replaced(other, R"("materials":[)", R"("materials":[{"alphaMode":"MASK","doubleSided":true},)");
    const ModelData two = load(files(other), "a.gltf");
    CHECK(two.parts.size() == 2);
    CHECK(two.parts[0].alpha_cutoff == 0.5f && two.parts[0].double_sided);
    CHECK(two.parts[1].alpha_cutoff == 0 && !two.parts[1].double_sided);
}

TEST(gltf_reads_embedded_and_external_images) {
    // A single red pixel.
    const std::string png = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR4nGP4z8Dw"
                            "HwAFAAH/iZk9HQAAAABJRU5ErkJggg==";
    std::string json = replaced(kTriangle, R"("baseColorFactor":[0.5,0.25,1,1])", R"("baseColorTexture":{"index":0})");
    json = replaced(json, R"("materials")",
                    R"("textures":[{"source":0,"sampler":0}],"samplers":[{"magFilter":9729}],)"
                    R"("images":[{"uri":"URI"}],"materials")");
    const ModelData m = load(files(replaced(json, "URI", "data:image/png;base64," + png)), "a.gltf");
    CHECK(m.images.size() == 1 && m.images[0].width == 1 && m.images[0].height == 1);
    CHECK(m.images[0].rgba == std::vector<uint8_t>({255, 0, 0, 255}));
    CHECK(m.parts[0].image == 0 && m.parts[0].filter == Filter::Linear);

    Files external = files(replaced(json, "URI", "red.png"));
    CHECK(mentions(error(external), "cannot read 'red.png'"));
    external["red.png"] = bytes("\xFF\xD8\xFF\xE0 a JPEG");
    CHECK(mentions(error(external), "not a PNG"));
    external["red.png"] = bytes("\x89PNG but broken");
    CHECK(mentions(error(external), "cannot load texture"));
}

TEST(gltf_explains_what_is_wrong) {
    CHECK(error(files(kTriangle)).empty());
    CHECK(mentions(error({}), "cannot read 'a.gltf'"));
    CHECK(mentions(error({{"a.gltf", bytes(kTriangle)}}), "cannot read 'my mesh.bin'"));
    CHECK(mentions(error({{"a.gltf", {}}}), "cannot load model 'a.gltf'"));
    CHECK(mentions(error({{"a.gltf", bytes("not a model")}}), "cannot load model 'a.gltf'"));
    CHECK(mentions(error({{"a.gltf", bytes(kTriangle.substr(0, 300))}}), "cannot load model 'a.gltf'"));

    Files cut = files(kTriangle);
    cut["my mesh.bin"].pop_back();
    CHECK(mentions(error(cut), "cut short"));
    CHECK(mentions(error(files(replaced(kTriangle, R"(,"uri":"my%20mesh.bin")", ""))), "no data"));
    // Reaches past the end of its buffer view.
    CHECK(mentions(error(files(replaced(kTriangle, R"("byteOffset":72)", R"("byteOffset":80)"))), "outside itself"));

    Files bad_index = files(kTriangle);
    bad_index["my mesh.bin"][100] = 3; // the last index: one past the last vertex
    CHECK(mentions(error(bad_index), "outside itself"));

    auto with = [&](const std::string& extra) { return error(files(replaced(kTriangle, "{", "{" + extra + ","))); };
    CHECK(mentions(with(R"("extensionsRequired":["KHR_draco_mesh_compression"])"), "KHR_draco_mesh_compression"));
    CHECK(mentions(with(R"("skins":[{"joints":[0]}])"), "skinned"));
    CHECK(with(R"("animations":[{"channels":[],"samplers":[]}])") == ""); // shown at rest
    CHECK(mentions(error(files(replaced(kTriangle, R"("NORMAL":1,)", ""))), "no normals"));
    CHECK(mentions(error(files(replaced(kTriangle, R"("material":0})", R"("mode":1})"))), "triangle lists"));
    CHECK(mentions(error(files(replaced(kTriangle, R"("name":"paint")", R"("name":"paint","alphaMode":"BLEND")"))),
                   "'paint' is see-through"));
}

TEST(gltf_names_say_what_is_solid) {
    // The first node is the parent of the one with the mesh.
    auto named = [](const std::string& parent, const std::string& child) {
        std::string json = replaced(kTriangle, R"({"children")", R"({"name":")" + parent + R"(","children")");
        return load(files(replaced(json, R"({"mesh":0,"scale")", R"({"name":")" + child + R"(","mesh":0,"scale")")),
                    "a.gltf");
    };
    const ModelData both = named("house", "wall");
    CHECK(both.solid == std::vector<vec3>({{10, 0, 0}, {12, 0, 0}, {10, 1, 0}}));
    CHECK(both.parts.size() == 1);
    for (const char* name : {"grass-nocol", "grass-nocol.001", "-nocol.12"}) {
        CHECK(named("house", name).solid.empty());
        CHECK(named(name, "blade").solid.empty()); // so is everything under it
    }
    for (const char* name : {"nocol", "grass-nocol-old", "grass-nocol.", "grass-nocol.a1", "grass.001"})
        CHECK(named("house", name).solid.size() == 3);

    // Nothing but a shape to collide with cannot be shown; beside something else it is left out.
    const std::string hidden =
        replaced(kTriangle, R"({"mesh":0,"scale")", R"({"name":"wall-colonly","mesh":0,"scale")");
    CHECK(mentions(error(files(hidden)), "no meshes that can be seen"));
    std::string beside = replaced(hidden, R"("nodes":[0])", R"("nodes":[0,2])");
    beside = replaced(beside, R"("scale":[2,1,1]})", R"("scale":[2,1,1]}, {"name":"flag-nocol","mesh":0})");
    const ModelData m = load(files(beside), "a.gltf");
    CHECK(m.vertices.size() == 3 && m.vertices[0].position == vec3(0));
    CHECK(m.solid.size() == 3 && m.solid[0] == vec3(10, 0, 0));
}
