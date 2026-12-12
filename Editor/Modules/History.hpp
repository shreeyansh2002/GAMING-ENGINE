#pragma once
#include "Engine/Scene/Project.hpp"
#include <deque>
namespace Nova::Editor {
// Snapshots include transient inspector values that might not pass save validation yet.
class History {
    struct Snapshot {
        Registry scene;
        Color bg;
        size_t revision;
    };
    std::deque<Snapshot> entries;
    size_t cursor=0, counter=0, saved=0;
    bool merging=false;
    size_t limit=64;
    template<class T,class Equal>
    static bool Same(const std::map<Entity,T>& a,const std::map<Entity,T>& b,Equal equal) {
        return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),[&](auto& x,auto& y) {
            return x.first==y.first && equal(x.second,y.second);
        });
    }
    static bool Equal(const Registry& a,const Registry& b,Color bg,Color old) {
        auto rgba=[](Color c){return std::make_tuple(c.r,c.g,c.b,c.a);};
        auto sprite=[&](const SpriteRenderer& s) {
            return std::tuple_cat(std::make_tuple(rgba(s.tint)),
                std::tie(s.asset,s.layer,s.columns,s.rows,s.frames,s.firstFrame,s.fps,s.animation,
                    s.flipWithDirection,s.preserveAspect,s.visualScale,s.visualOffset.x,s.visualOffset.y,
                    s.rotation,s.tiltWithFlight,s.sequence,s.useSequence,s.loop));
        };
        return rgba(bg)==rgba(old) && a.cameraTarget==b.cameraTarget && a.names==b.names &&
            Same(a.transforms,b.transforms,[](auto& x,auto& y){
                return std::tie(x.position.x,x.position.y,x.size.x,x.size.y)==std::tie(y.position.x,y.position.y,y.size.x,y.size.y);
            }) && Same(a.sprites,b.sprites,[&](auto& x,auto& y){return sprite(x)==sprite(y);}) &&
            Same(a.bodies,b.bodies,[](auto& x,auto& y){
                return std::tie(x.type,x.gravity,x.velocity.x,x.velocity.y)==std::tie(y.type,y.gravity,y.velocity.x,y.velocity.y);
            }) && Same(a.controllers,b.controllers,[](auto& x,auto& y){
                return std::tie(x.mode,x.speed,x.jump,x.autoSpeed)==std::tie(y.mode,y.speed,y.jump,y.autoSpeed);
            }) && Same(a.colliders,b.colliders,[](auto& x,auto& y){return x.trigger==y.trigger;}) &&
            Same(a.scripts,b.scripts,[](auto& x,auto& y){return x.file==y.file && x.enabled==y.enabled;});
    }
public:
    void Reset(const Registry& scene,Color bg) {
        entries.clear();
        entries.push_back({scene,bg,++counter});
        saved=counter;
        cursor=0;
        merging=false;
    }
    void MarkSaved() { saved=entries[cursor].revision; merging=false; }
    bool Dirty() const { return !entries.empty() && entries[cursor].revision!=saved; }
    bool CanUndo() const { return cursor>0; }
    bool CanRedo() const { return cursor+1<entries.size(); }
    void Move(int direction,Registry& scene,Color& bg) {
        if(direction<0 ? !CanUndo() : !CanRedo()) return;
        if(direction<0) --cursor; else ++cursor;
        scene=entries[cursor].scene;
        bg=entries[cursor].bg;
        merging=false;
    }
    void Capture(const Registry& scene,Color bg,bool continuous) {
        auto& current=entries[cursor];
        if(!Equal(scene,current.scene,bg,current.bg)) {
            while(entries.size()>cursor+1) entries.pop_back();
            if(merging && cursor>0) entries.pop_back();
            entries.push_back({scene,bg,++counter});
            limit=std::min<size_t>(64,std::max<size_t>(2,100000/(scene.names.size()+1)));
            while(entries.size()>limit) entries.pop_front();
            cursor=entries.size()-1;
            merging=continuous;
        }
        if(!continuous) merging=false;
    }
};
}
