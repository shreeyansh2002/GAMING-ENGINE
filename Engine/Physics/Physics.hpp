#pragma once
#include "Engine/ECS/Registry.hpp"
#include <algorithm>
#include <cmath>
#include <array>
#include <limits>
#include <random>
#include <set>

namespace Nova {
struct GameInput { float direction = 0; bool jump = false; };
struct OrientedBox { Vector2 center, half, u, v; };
inline float Dot2(Vector2 a,Vector2 b){return a.x*b.x+a.y*b.y;}
inline float ColliderAngle(const Registry& s,Entity id){
    auto c=s.colliders.find(id);
    return c!=s.colliders.end() && c->second.rotateWithEntity?s.transforms.at(id).rotation:0;
}
inline OrientedBox MakeBox(const Registry& s,Entity id){
    auto r=s.Bounds(id); float a=ColliderAngle(s,id)*0.01745329252f;
    float c=std::cos(a),n=std::sin(a);
    return {{r.x+r.width/2,r.y+r.height/2},{r.width/2,r.height/2},{c,n},{-n,c}};
}
inline float ProjectionRadius(const OrientedBox& b,Vector2 axis){
    return b.half.x*std::abs(Dot2(b.u,axis))+b.half.y*std::abs(Dot2(b.v,axis));
}
inline Rectangle ColliderBounds(const Registry& s,Entity id){
    auto b=MakeBox(s,id); float x=ProjectionRadius(b,{1,0}), y=ProjectionRadius(b,{0,1});
    return {b.center.x-x,b.center.y-y,2*x,2*y};
}
inline bool CollidersOverlap(const Registry& s,Entity a,Entity b,float eps=.001f){
    auto p=MakeBox(s,a),q=MakeBox(s,b); Vector2 delta{p.center.x-q.center.x,p.center.y-q.center.y};
    for(Vector2 axis:std::array<Vector2,4>{p.u,p.v,q.u,q.v})
        if(std::abs(Dot2(delta,axis))>ProjectionRadius(p,axis)+ProjectionRadius(q,axis)+eps) return false;
    return true;
}
// Swept separating-axis test for a translation along one world axis.
// No angular rigid-body dynamics: rotation is an authored transform.
inline float SweepBox(const Registry& s,Entity a,Entity b,Vector2 motion){
    auto p=MakeBox(s,a),q=MakeBox(s,b); Vector2 delta{p.center.x-q.center.x,p.center.y-q.center.y};
    float enter=-std::numeric_limits<float>::infinity(),exit=std::numeric_limits<float>::infinity();
    for(Vector2 axis:std::array<Vector2,4>{p.u,p.v,q.u,q.v}){
        float d=Dot2(delta,axis),v=Dot2(motion,axis),r=ProjectionRadius(p,axis)+ProjectionRadius(q,axis);
        if(std::abs(v)<1e-6f){if(std::abs(d)>=r-1e-5f)return 1;continue;}
        float lo=(-r-d)/v,hi=(r-d)/v;if(lo>hi)std::swap(lo,hi);
        enter=std::max(enter,lo);exit=std::min(exit,hi);
        if(enter>exit)return 1;
    }
    if(exit<=0 || enter>1 || enter < -0.0001f)return 1;
    return std::clamp(enter,0.f,1.f);
}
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
            if(ColliderAngle(scene,id)!=0 || ColliderAngle(scene,other)!=0){
                float candidate=old.x+dx*SweepBox(scene,id,other,{dx,0});
                targetX=dx>0?std::min(targetX,candidate):std::max(targetX,candidate);
                continue;
            }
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
            if(ColliderAngle(scene,id)!=0 || ColliderAngle(scene,other)!=0){
                float fraction=SweepBox(scene,id,other,{0,dy});
                if(fraction<1){float candidate=old.y+dy*fraction;
                    targetY=dy>=0?std::min(targetY,candidate):std::max(targetY,candidate);
                    if(dy>0)body.grounded=true;}
                continue;
            }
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
// Runtime-only state. The editor restores its original Registry on Stop/Restart.
class EndlessRuntime {
    std::mt19937 rng;
    EndlessGenerator config;
    std::set<Entity> platforms, coins;
    float cursor=0, baseY=0, lastY=0, furthest=0;
    float gapLimit=0,riseLimit=0,bonusRise=0;
    bool first=true;
    float Random(float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);}
    Entity Platform(Registry& s,float x,float y,float w,float h){
        Entity id=s.Create("Generated platform",{x,y},{w,h},config.platformAsset?WHITE:Color{85,145,100,255});
        s.colliders[id]={}; s.bodies[id]={BodyType::Static};
        auto& sprite=s.sprites[id];sprite.asset=config.platformAsset;sprite.preserveAspect=false;
        platforms.insert(id);return id;
    }
    void Coin(Registry& s,float x,float y){
        if(Random(0,1)>=config.coinChance)return;
        Entity id=s.Create("Generated coin",{x-12,y-32},{24,24},config.coinAsset?WHITE:GOLD);
        s.sprites[id].asset=config.coinAsset;s.sprites[id].layer=5;s.colliders[id]={true};coins.insert(id);
    }
public:
    Entity player=0; bool active=false,dead=false; std::uint64_t score=0;
    void Reset(){*this=EndlessRuntime{};}
    bool Start(Registry& s,float viewportWidth,float /*viewportHeight*/,std::string& status){
        Reset();
        for(const auto& [id,g]:s.generators){
            if(!g.enabled)continue;
            if(!s.Exists(g.player)||g.player==id){status="Endless Generator: select a valid player.";return false;}
            if(!s.bodies.count(g.player)||s.bodies.at(g.player).type!=BodyType::Dynamic||!s.colliders.count(g.player)||s.colliders.at(g.player).trigger){status="Endless Generator: player needs a dynamic Rigidbody and solid Box Collider.";return false;}
            config=g;player=g.player;auto& b=s.bodies.at(player);
            if(b.gravity<=0){status="Endless Generator: player needs positive gravity.";Reset();return false;}
            auto c=s.controllers.count(player)?s.controllers.at(player):Controller{};
            c.mode=ControlMode::Platformer;c.autoSpeed=0;
            if(c.speed<=0||c.jump<=0){status="Endless Generator: positive speed and jump required.";Reset();return false;}
            // Conservative gap/rise limits based on discrete physics and its velocity cap.
            float jump=std::min(c.jump,1500.f), height=jump*jump/(2*b.gravity);
            riseLimit=std::min(config.maxRise,height*.30f);
            bonusRise=std::min(config.maxRise,height*.65f);
            float flight=(jump+std::sqrt(std::max(0.f,jump*jump-2*b.gravity*riseLimit)))/b.gravity;
            gapLimit=std::max(0.f,c.speed*std::max(0.f,flight-2.f/60)*.45f);
            if(config.minGap>gapLimit){status="Endless Generator: minimum gap exceeds safe jump range; clamped at runtime.";}
            else status="Endless Generator active (native controls).";
            s.controllers[player]=c;s.scripts.erase(player); // runtime copy only: no competing movement or fixed-level rules
            b.velocity={};
            auto anchor=s.transforms.at(id).position;cursor=anchor.x;baseY=lastY=anchor.y;furthest=s.transforms.at(player).position.x;
            // First camera wins in the existing renderer. Use that camera at runtime.
            Entity camera=0;for(auto& [cid,cam]:s.cameras)if(cam.enabled){camera=cid;break;}
            if(!camera){camera=s.CreateEmpty("Endless runtime camera",{0,0});s.cameras[camera]={};}
            auto& cam=s.cameras[camera];cam.follow=player;cam.followY=false;cam.offset={viewportWidth*.20f,0};cam.rotation=0;cam.zoom=1;
            rng.seed(static_cast<unsigned>(config.seed));active=true;
            config.ahead=std::max(config.ahead,viewportWidth);config.behind=std::max(config.behind,viewportWidth);
            // Anchor denotes the first generated surface; place it against the starting level.
            Generate(s);return true;
        }
        return false;
    }
    void Generate(Registry& s){
        if(!active||dead||!s.Exists(player))return;
        float px=s.transforms.at(player).position.x;furthest=std::max(furthest,px);
        // Limit per-step work; normal generation remains bounded by the streaming window.
        for(int n=0;n<128 && cursor<furthest+config.ahead;++n){
            float width=Random(config.minWidth,config.maxWidth);
            float y=baseY;
            if(config.mode==PlatformGeneration::Floating && !first)
                y=std::clamp(lastY+Random(-riseLimit,riseLimit),baseY-2*riseLimit,baseY+riseLimit);
            first=false;
            Platform(s,cursor,y,width,config.mode==PlatformGeneration::Floating?24.f:64.f);
            Coin(s,cursor+width*.5f,y);
            float clearance=s.transforms.at(player).size.y+25;
            if(config.mode==PlatformGeneration::Both && bonusRise>=clearance && Random(0,1)<.6f){
                float elevated=y-Random(clearance,bonusRise),w=width*.55f;
                Platform(s,cursor+(width-w)*.5f,elevated,w,18);Coin(s,cursor+width*.5f,elevated);
            }
            lastY=y;float low=std::min(config.minGap,gapLimit),high=std::min(config.maxGap,gapLimit);
            cursor+=width+Random(low,high);
        }
        auto prune=[&](std::set<Entity>& ids){for(auto it=ids.begin();it!=ids.end();){
            if(!s.Exists(*it)||s.Bounds(*it).x+s.Bounds(*it).width<furthest-config.behind){s.Destroy(*it);it=ids.erase(it);}else ++it;}};
        prune(platforms);prune(coins);
    }
    void AfterPhysics(Registry& s){
        if(!active||dead)return;
        if(!s.Exists(player)){dead=true;return;}
        auto p=s.Bounds(player);
        if(p.y>baseY+300 || p.x+p.width<furthest-config.behind){dead=true;s.bodies.at(player).velocity={};return;}
        for(auto it=coins.begin();it!=coins.end();){
            if(!s.Exists(*it)){it=coins.erase(it);continue;}
            if(CollidersOverlap(s,player,*it)){s.Destroy(*it);it=coins.erase(it);++score;}else ++it;
        }
    }
};
}
