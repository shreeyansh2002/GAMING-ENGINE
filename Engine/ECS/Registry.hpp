#pragma once
#include "raylib.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <set>
#include <string>
#include <vector>

namespace Nova {
using Entity = std::uint32_t;
struct Transform {
    Vector2 position{0, 0};
    Vector2 size{40, 40};
};
enum class AnimationMode { Always, Moving, Airborne };
struct SpriteRenderer {
    Color tint = SKYBLUE;
    int asset = 0;
    int layer = 0;
    int columns = 1, rows = 1, frames = 1;
    float fps = 8.0f, elapsed = 0.0f;
    AnimationMode animation = AnimationMode::Always;
    bool flipWithDirection = false, facingLeft = false;
    // Artwork is independent from the entity's physical bounds.
    bool preserveAspect = true;
    float visualScale = 1.0f;
    Vector2 visualOffset{0, 0};
    float rotation = 0.0f;
    bool tiltWithFlight = false;
    int firstFrame = 0;
    std::vector<int> sequence; // ordered asset IDs, one PNG per frame
    bool useSequence = false;
    bool loop = true;
};
enum class BodyType { Static, Dynamic };
struct Rigidbody {
    BodyType type = BodyType::Static;
    Vector2 velocity{0, 0};
    float gravity = 980.0f;
    bool grounded = false;
    float drive = 0, grace = 0, jumpBuffer = 0;
};
enum class ControlMode { Platformer, Flappy };
struct BoxCollider { bool trigger = false; };
struct ScriptComponent { std::string file; bool enabled = true; };
struct Controller {
    ControlMode mode = ControlMode::Platformer;
    float speed = 250.0f, jump = 540.0f;
    float autoSpeed = 0.0f;
};
class Registry {
    Entity nextId = 1;
    mutable std::vector<std::pair<Entity,int>> layers;
    mutable std::vector<Entity> order;
public:
    Entity cameraTarget = 0;
    std::set<std::pair<Entity,Entity>> contacts;
    std::map<Entity, std::string> names;
    std::map<Entity, Transform> transforms;
    std::map<Entity, SpriteRenderer> sprites;
    std::map<Entity, Rigidbody> bodies;
    std::map<Entity, Controller> controllers;
    std::map<Entity, BoxCollider> colliders;
    std::map<Entity, ScriptComponent> scripts;
    Entity Create(const std::string& name, Vector2 position, Vector2 size, Color color) {
        return Restore(nextId, name, position, size, color);
    }
    Entity Restore(Entity id, const std::string& name, Vector2 position, Vector2 size, Color color) {
        if (!id || id > 100000000 || names.count(id)) throw std::invalid_argument("Invalid or duplicate entity ID.");
        if (names.size() >= 20000) throw std::length_error("Scene entity limit reached.");
        if (id >= nextId && id < 100000000) nextId = id + 1;
        while (nextId == id || names.count(nextId)) nextId = nextId == 100000000 ? 1 : nextId + 1;
        names[id] = name;
        transforms[id] = {position, size};
        sprites[id].tint = color;
        return id;
    }
    Entity CreateEmpty(const std::string& name, Vector2 position) {
        Entity id = Create(name, position, {40,40}, WHITE);
        sprites.erase(id);
        return id;
    }
    Entity Duplicate(Entity id) {
        if (!Exists(id)) return 0;
        auto t=transforms.at(id);
        auto name = names.at(id);
        if (name.size() <= 4091 && (name.size()<5 || name.compare(name.size()-5,5," Copy"))) name += " Copy";
        Entity copy=Create(name,{t.position.x+20,t.position.y+20},t.size,WHITE);
        if(sprites.count(id)) sprites[copy]=sprites.at(id); else sprites.erase(copy);
        if(bodies.count(id)) bodies[copy]=bodies.at(id);
        if(controllers.count(id)) controllers[copy]=controllers.at(id);
        if(colliders.count(id)) colliders[copy]=colliders.at(id);
        if(scripts.count(id)) scripts[copy]=scripts.at(id);
        return copy;
    }
    bool Exists(Entity id) const { return id && names.count(id) && transforms.count(id); }
    void Destroy(Entity id) {
        if (cameraTarget == id) cameraTarget = 0;
        names.erase(id); transforms.erase(id); sprites.erase(id);
        bodies.erase(id); controllers.erase(id); colliders.erase(id); scripts.erase(id);
    }
    Rectangle Bounds(Entity id) const {
        const auto& t = transforms.at(id);
        return {t.position.x, t.position.y, t.size.x, t.size.y};
    }
    // Direct component edits are public. Check keys and layers without sorting a clean frame.
    const std::vector<Entity>& DrawOrder() const {
        size_t i = 0;
        bool changed = false;
        for (const auto& [id,s] : sprites) {
            if (!Exists(id)) continue;
            auto key = std::make_pair(id,s.layer);
            if (i == layers.size()) { layers.push_back(key); changed = true; }
            else if (layers[i] != key) { layers[i] = key; changed = true; }
            ++i;
        }
        if (changed || i != layers.size()) {
            layers.resize(i);
            order.clear();
            for (auto key : layers) order.push_back(key.first);
            std::sort(order.begin(), order.end(), [&](Entity a, Entity b) {
                int la = sprites.at(a).layer, lb = sprites.at(b).layer;
                return la == lb ? a < b : la < lb;
            });
        }
        return order;
    }
};
}
