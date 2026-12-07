#pragma once
#include "Engine/ECS/Registry.hpp"
#include <algorithm>
#include <cmath>

namespace Nova {
struct GameInput { float direction = 0; bool jump = false; };
inline void UpdatePhysics(Registry& scene, float dt, GameInput input) {
    for (auto& [id, body] : scene.bodies) {
        if (body.type != BodyType::Dynamic) continue;
        auto& t = scene.transforms.at(id);
        auto controller = scene.controllers.find(id);
        if (controller != scene.controllers.end()) {
            const auto& c = controller->second;
            body.velocity.x = input.direction * c.speed;
            if (c.mode == ControlMode::Flappy) body.velocity.x += c.autoSpeed;
            if (input.jump && (body.grounded || c.mode == ControlMode::Flappy)) {
                body.velocity.y = -c.jump;
                body.grounded = false;
            }
        }
        if (body.velocity.x != 0 && scene.sprites.count(id)) scene.sprites.at(id).facingLeft = body.velocity.x < 0;
        body.velocity.y = std::clamp(body.velocity.y + body.gravity * dt, -1600.0f, 1600.0f);
        // Resolve AABB collisions per axis; select closest surface on this axis.
        float dx = body.velocity.x * dt;
        Rectangle old = scene.Bounds(id);
        float targetX = old.x + dx;
        for (const auto& [other, collider] : scene.colliders) {
            if (!scene.colliders.count(id) || scene.colliders.at(id).trigger || collider.trigger || other == id || (scene.bodies.count(other) && scene.bodies.at(other).type != BodyType::Static)) continue;
            Rectangle b = scene.Bounds(other);
            if (old.y >= b.y + b.height || old.y + old.height <= b.y) continue;
            if (dx > 0 && old.x + old.width <= b.x && targetX + old.width >= b.x)
                targetX = std::min(targetX, b.x - old.width);
            else if (dx < 0 && old.x >= b.x + b.width && targetX <= b.x + b.width)
                targetX = std::max(targetX, b.x + b.width);
        }
        if (targetX != old.x + dx) body.velocity.x = 0;
        t.position.x = targetX;
        old = scene.Bounds(id);
        float dy = body.velocity.y * dt;
        float targetY = old.y + dy;
        body.grounded = false;
        for (const auto& [other, collider] : scene.colliders) {
            if (!scene.colliders.count(id) || scene.colliders.at(id).trigger || collider.trigger || other == id || (scene.bodies.count(other) && scene.bodies.at(other).type != BodyType::Static)) continue;
            Rectangle b = scene.Bounds(other);
            if (old.x >= b.x + b.width || old.x + old.width <= b.x) continue;
            if (dy >= 0 && old.y + old.height <= b.y && targetY + old.height >= b.y) {
                targetY = std::min(targetY, b.y - old.height);
                body.grounded = true;
            } else if (dy < 0 && old.y >= b.y + b.height && targetY <= b.y + b.height) {
                targetY = std::max(targetY, b.y + b.height);
            }
        }
        if (body.grounded || targetY != old.y + dy) body.velocity.y = 0;
        t.position.y = targetY;
    }
}
}
