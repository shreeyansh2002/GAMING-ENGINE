#pragma once
#include "Engine/Rendering/TextureLayout.hpp"

namespace Nova::Editor {
inline bool PhysicalEntity(const Registry& scene, Entity id) {
    return scene.colliders.count(id) || scene.bodies.count(id) || scene.controllers.count(id);
}
inline void ChooseInitialTextureMode(const Registry& scene, Entity id, SpriteRenderer& s) {
    if(s.textureMode!=TextureMode::Legacy || s.asset || !s.sequence.empty()) return;
    if(s.layer<0) { s.textureMode=TextureMode::Stretch; s.preserveAspect=false; return; }
    auto b=scene.bodies.find(id);
    // Static wide surfaces are good candidates for seamless horizontal repeat.
    if(b!=scene.bodies.end() && b->second.type==BodyType::Static && scene.colliders.count(id)) {
        const auto r=scene.Bounds(id);
        s.textureMode=r.width>=2*r.height ? TextureMode::Tile : TextureMode::Stretch;
        s.preserveAspect=false;
    }
}
// VisualHit is supplied by the editor because its frame/asset lookup lives there.
// Prefer physical entities over decorative sprites; background is the last fallback.
// Within a priority class, the selected object wins, then normal topmost draw order.
template<class VisualHit> inline Entity ResolveTextureTarget(const Registry& scene, Vector2 p,
                                                               Entity selected, VisualHit visualHit) {
    Entity best=0; int bestPriority=0;
    auto consider=[&](Entity id) {
        if(!scene.Exists(id) || !scene.transforms.count(id)) return;
        const bool physical=PhysicalEntity(scene,id);
        const auto r=scene.Bounds(id);
        auto collider=scene.colliders.find(id);
        float angle=(collider!=scene.colliders.end() && !collider->second.rotateWithEntity)
            ? 0.f : scene.transforms.at(id).rotation;
        float a=-angle*0.01745329252f,cs=std::cos(a),sn=std::sin(a);
        float cx=r.x+r.width/2,cy=r.y+r.height/2,dx=p.x-cx,dy=p.y-cy;
        const bool inside=CheckCollisionPointRec({cx+dx*cs-dy*sn,cy+dx*sn+dy*cs},r);
        if(!inside && (physical || !visualHit(id))) return;
        auto it=scene.sprites.find(id);
        int priority=physical?3:(it!=scene.sprites.end() && it->second.layer<0?1:2);
        if(priority>bestPriority || (priority==bestPriority && id==selected && best!=selected)) {
            best=id; bestPriority=priority;
        }
    };
    auto order=scene.DrawOrder();
    for(auto i=order.rbegin();i!=order.rend();++i) consider(*i);
    for(auto i=scene.transforms.rbegin();i!=scene.transforms.rend();++i)
        if(!scene.sprites.count(i->first)) consider(i->first);
    return best;
}
} // namespace Nova::Editor
