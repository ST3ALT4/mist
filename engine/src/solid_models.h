// The solid triangles of all loaded models, shared by the Collision of every scene.
#pragma once

#include "triangles.h"

#include <mist/model.h>

#include <memory>
#include <unordered_map>
#include <vector>

namespace mist {

class SolidModels {
public:
    // Three corners for each solid triangle.
    void add(Model model, std::vector<vec3> corners) { models_[model.id] = {std::move(corners), nullptr}; }
    void remove(Model model) { models_.erase(model.id); }

    // Null if there is no such model. The tree is only built here: models that never become
    // solid cost no more than their corners.
    const TriangleTree* tree(Model model) {
        const auto found = models_.find(model.id);
        if (found == models_.end()) return nullptr;
        Entry& m = found->second;
        if (!m.tree) {
            m.tree = std::make_unique<TriangleTree>(m.corners);
            m.corners = {};
        }
        return m.tree.get();
    }

private:
    struct Entry {
        std::vector<vec3> corners;
        std::unique_ptr<const TriangleTree> tree;
    };
    std::unordered_map<uint32_t, Entry> models_;
};

} // namespace mist
