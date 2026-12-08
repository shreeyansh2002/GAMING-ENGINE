#pragma once
#include "Engine/Physics/Physics.hpp"
#include <algorithm>
#include <set>
#include <utility>
#include <vector>
namespace Nova {
struct ContactEvent { Entity a,b; enum Phase{Enter,Stay,Exit} phase; };
class CollisionEvents {
    using Pair=std::pair<Entity,Entity>;
    std::set<Pair> previous;
public:
    void Reset(){previous.clear();}
    std::vector<ContactEvent> Step(const Registry& scene) {
        struct Item{Entity id;Rectangle r;}; std::vector<Item> items;
        for(const auto& [id,c]:scene.colliders) if(scene.Exists(id)) items.push_back({id,ColliderBounds(scene,id)});
        std::sort(items.begin(),items.end(),[](auto& a,auto& b){return a.r.x==b.r.x?a.id<b.id:a.r.x<b.r.x;});
        std::set<Pair> now; constexpr float eps=.001f;
        for(size_t i=0;i<items.size();++i) for(size_t j=i+1;j<items.size();++j){
            auto a=items[i],b=items[j];
            if(b.r.x>a.r.x+a.r.width+eps) break; // sweep-and-prune broad phase
            if(a.r.y>b.r.y+b.r.height+eps||b.r.y>a.r.y+a.r.height+eps)continue;
            if(!CollidersOverlap(scene,a.id,b.id,eps))continue;
            if(!scene.scripts.count(a.id)&&!scene.scripts.count(b.id))continue;
            now.emplace(std::min(a.id,b.id),std::max(a.id,b.id));
        }
        std::vector<ContactEvent> result;
        for(auto [a,b]:now)result.push_back({a,b,previous.count({a,b})?ContactEvent::Stay:ContactEvent::Enter});
        for(auto [a,b]:previous)if(!now.count({a,b}))result.push_back({a,b,ContactEvent::Exit});
        previous.swap(now);return result;
    }
};
}
