#pragma once
#include "raylib.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace Nova {
using Entity = std::uint32_t;
struct Transform {
    Vector2 position{0, 0};
    Vector2 size{40, 40};
    float rotation=0; // degrees, around the centre of the transform
};
enum class AnimationMode { Always, Moving, Airborne };
enum class TextureMode { Legacy=0, Stretch=1, Fit=2, Fill=3, Tile=4 };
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
    TextureMode textureMode = TextureMode::Legacy;
    bool repeatX=false, repeatY=false;
    float parallax=1; // 1 = world speed; 0 = camera locked
};
enum class BodyType { Static, Dynamic };
struct Rigidbody {
    BodyType type = BodyType::Static;
    Vector2 velocity{0, 0};
    float gravity = 980.0f;
    bool grounded = false;
};
enum class ControlMode { Platformer, Flappy };
struct BoxCollider { bool trigger=false; bool rotateWithEntity=false; };
enum class PlatformGeneration { Ground, Floating, Both };
struct EndlessGenerator {
    bool enabled=true;
    Entity player=0;
    PlatformGeneration mode=PlatformGeneration::Both;
    int platformAsset=0, coinAsset=0;
    float minWidth=140, maxWidth=240, minGap=45, maxGap=110;
    float maxRise=100, coinChance=.85f;
    float ahead=1200, behind=1200;
    int seed=42;
};
struct CameraComponent { bool enabled=true; float zoom=1, rotation=0; Vector2 offset{}; Entity follow=0; bool followY=true; };
struct ScriptComponent { std::string file; bool enabled = true; };
struct Controller {
    ControlMode mode = ControlMode::Platformer;
    float speed = 250.0f, jump = 540.0f;
    float autoSpeed = 0.0f;
};
class Registry {
    Entity nextId = 1;
public:
    std::map<Entity, std::string> names;
    std::map<Entity, Transform> transforms;
    std::map<Entity, SpriteRenderer> sprites;
    std::map<Entity, Rigidbody> bodies;
    std::map<Entity, Controller> controllers;
    std::map<Entity, BoxCollider> colliders;
    std::map<Entity, ScriptComponent> scripts;
    std::map<Entity, CameraComponent> cameras;
    std::map<Entity, EndlessGenerator> generators;
    Entity Create(const std::string& name, Vector2 position, Vector2 size, Color color) {
        return Restore(nextId, name, position, size, color);
    }
    Entity Restore(Entity id, const std::string& name, Vector2 position, Vector2 size, Color color) {
        nextId = std::max(nextId, id + 1);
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
        Entity copy=Create(names.at(id)+" Copy",{t.position.x+20,t.position.y+20},t.size,WHITE);
        transforms[copy].rotation=t.rotation;
        if(generators.count(id)) generators[copy]=generators.at(id);
        if(sprites.count(id)) sprites[copy]=sprites.at(id); else sprites.erase(copy);
        if(bodies.count(id)) bodies[copy]=bodies.at(id);
        if(controllers.count(id)) controllers[copy]=controllers.at(id);
        if(colliders.count(id)) colliders[copy]=colliders.at(id);
        if(scripts.count(id)) scripts[copy]=scripts.at(id);
        if(cameras.count(id)) cameras[copy]=cameras.at(id);
        return copy;
    }
    bool Exists(Entity id) const { return names.count(id) != 0; }
    void Destroy(Entity id) {
        names.erase(id); transforms.erase(id); sprites.erase(id);
        bodies.erase(id); controllers.erase(id); colliders.erase(id); scripts.erase(id); cameras.erase(id);
        generators.erase(id);
        for(auto& [other,g]:generators) if(g.player==id) g.player=0;
        for(auto& [other,camera]:cameras) if(camera.follow==id) camera.follow=0;
    }
    Rectangle Bounds(Entity id) const {
        const auto& t = transforms.at(id);
        return {t.position.x, t.position.y, t.size.x, t.size.y};
    }
    std::vector<Entity> DrawOrder() const {
        std::vector<Entity> ids;
        for (const auto& entry : sprites) ids.push_back(entry.first);
        std::sort(ids.begin(), ids.end(), [&](Entity a, Entity b) {
            const int la = sprites.at(a).layer, lb = sprites.at(b).layer;
            return la == lb ? a < b : la < lb;
        });
        return ids;
    }
};
}
