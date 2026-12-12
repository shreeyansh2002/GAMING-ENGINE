#pragma once
#include "Engine/ECS/Registry.hpp"
#include <algorithm>
#include <cmath>

namespace Nova {
struct GameInput { float direction = 0; bool jump = false; bool punch=false, kick=false, block=false, restart=false; };
inline void UpdatePhysics(Registry& scene, float dt, GameInput input) {
    scene.contacts.clear();
    for (auto& [id, body] : scene.bodies) {
        if (body.type != BodyType::Dynamic || !scene.Exists(id)) continue;
        auto& t = scene.transforms.at(id);
        body.drive = 0;
        auto controller = scene.controllers.find(id);
        if (controller != scene.controllers.end()) {
            const auto& c = controller->second;
            body.drive = input.direction * c.speed;
            if (c.mode == ControlMode::Flappy) body.drive += c.autoSpeed;
            body.grace = body.grounded ? 0.09f : std::max(0.f,body.grace-dt);
            body.jumpBuffer = input.jump ? 0.12f : std::max(0.f,body.jumpBuffer-dt);
            if (body.jumpBuffer > 0 && (body.grace > 0 || c.mode == ControlMode::Flappy)) {
                body.grace = body.jumpBuffer = 0;
                body.velocity.y = -c.jump;
                body.grounded = false;
            }
        }
        const float speed = body.velocity.x + body.drive;
        if (speed != 0 && scene.sprites.count(id)) scene.sprites.at(id).facingLeft = speed < 0;
        body.velocity.y = std::clamp(body.velocity.y + body.gravity * dt, -1600.0f, 1600.0f);
        // Resolve AABB collisions per axis; select closest surface on this axis.
        const auto solid = [&](Entity other) {
            return id != other && scene.Exists(other) && !scene.colliders.at(other).trigger;
        };
        body.grounded = false;
        if (!scene.colliders.count(id) || scene.colliders.at(id).trigger) {
            t.position.x += speed * dt;
            t.position.y += body.velocity.y * dt;
            continue;
        }
        // Resolve existing penetration before sweeping. Bound iterations for wedged bodies.
        for (int pass=0; pass<4; ++pass) {
            bool moved=false;
            for (const auto& entry : scene.colliders) {
                if (!solid(entry.first)) continue;
                auto a=scene.Bounds(id), b=scene.Bounds(entry.first);
                if (!CheckCollisionRecs(a,b)) continue;
                float left=b.x-a.width-a.x, right=b.x+b.width-a.x;
                float up=b.y-a.height-a.y, down=b.y+b.height-a.y;
                float x=-left<right ? left : right, y=-up<=down ? up : down;
                if (std::abs(x)<std::abs(y)) {
                    t.position.x = x<0 ? b.x-a.width : b.x+b.width;
                    if (x*body.velocity.x<0) body.velocity.x=0;
                } else {
                    t.position.y = y<=0 ? b.y-a.height : b.y+b.height;
                    if (y*body.velocity.y<0) body.velocity.y=0;
                }
                moved=true;
            }
            if (!moved) break;
        }
        float dx = (body.velocity.x+body.drive) * dt;
        Rectangle old = scene.Bounds(id);
        float targetX = old.x + dx;
        for (const auto& [other, collider] : scene.colliders) {
            if (!solid(other)) continue;
            Rectangle b = scene.Bounds(other);
            if (old.y >= b.y + b.height || old.y + old.height <= b.y + 0.0001f) continue;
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
            if (!solid(other)) continue;
            Rectangle b = scene.Bounds(other);
            if (old.x >= b.x + b.width || old.x + old.width <= b.x) continue;
            if (dy >= 0 && old.y + old.height <= b.y + 0.0001f && targetY + old.height >= b.y) {
                targetY = std::min(targetY, b.y - old.height);
                body.grounded = true;
            } else if (dy < 0 && old.y >= b.y + b.height && targetY <= b.y + b.height) {
                targetY = std::max(targetY, b.y + b.height);
            }
        }
        if (body.grounded || targetY != old.y + dy) body.velocity.y = 0;
        t.position.y = targetY;
    }
    for (const auto& [id,collider] : scene.colliders) {
        if (!collider.trigger || !scene.Exists(id)) continue;
        for (const auto& entry : scene.colliders) {
            Entity other = entry.first;
            if (other != id && scene.Exists(other) && CheckCollisionRecs(scene.Bounds(id),scene.Bounds(other)))
                scene.contacts.emplace(id,other);
        }
    }
}
}
