#pragma once
#include "Engine/ECS/Registry.hpp"
#include <algorithm>
namespace Nova {
inline Camera2D MakeGameCamera(const Registry& scene, float width, float height) {
    Camera2D c{}; c.offset={width/2,height/2}; c.target=c.offset; c.zoom=1;
    for(const auto& [id,config]:scene.cameras) {
        if(!config.enabled || !scene.Exists(id)) continue;
        Entity follow=config.follow && scene.Exists(config.follow)?config.follow:id;
        auto r=scene.Bounds(follow);
        c.target={r.x+r.width/2+config.offset.x,(config.followY?r.y+r.height/2:height/2)+config.offset.y};
        c.zoom=std::clamp(config.zoom,0.1f,8.0f); c.rotation=config.rotation;
        break;
    }
    return c;
}
}
