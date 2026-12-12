#pragma once
#include "Engine/ECS/Registry.hpp"
#include "Engine/Resources/AssetLibrary.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <stdexcept>
#include <cmath>
#include <limits>
#include <chrono>

namespace Nova {
using Json=nlohmann::json;
inline bool ValidName(const std::string& name) {
    if(name.empty() || name.size()>80 || name.front()==' ' || name.back()==' ') return false;
    std::string upper;
    for(unsigned char c:name) {
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==' '||c=='_'||c=='-')) return false;
        upper.push_back(static_cast<char>(std::toupper(c)));
    }
    if(upper=="CON"||upper=="PRN"||upper=="AUX"||upper=="NUL") return false;
    if(upper.size()==4 && (upper.substr(0,3)=="COM"||upper.substr(0,3)=="LPT") && upper[3]>='0'&&upper[3]<='9') return false;
    return true;
}
inline fs::path ScenePath(const fs::path& root,const std::string& name) {
    if(!ValidName(name)) throw std::runtime_error("Use a scene name with letters, numbers, spaces, hyphens or underscores.");
    auto folder=root/"Scenes";
    if(fs::is_symlink(folder)) throw std::runtime_error("Linked scenes directory.");
    auto path=folder/fs::u8path(name+".json");
    if (!fs::exists(path) && fs::exists(folder))
        for (auto& entry:fs::directory_iterator(folder))
            if (entry.path().stem()==fs::u8path(name) && HasExtension(entry.path(),".json")) return entry.path();
    return path;
}
inline void WriteJson(const fs::path& path,const Json& data) {
    const auto text=data.dump(2);
    if (text.size()>=32*1024*1024) throw std::runtime_error("Scene exceeds 32 MB.");
    if (fs::is_symlink(path.parent_path()) || fs::is_symlink(path))
        throw std::runtime_error("Cannot save through a symbolic link.");
    fs::create_directories(path.parent_path());
    auto staging=path;
    staging+=".writing-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    if (!fs::create_directory(staging)) throw std::runtime_error("Cannot stage save.");
    struct Cleanup {
        fs::path dir;
        ~Cleanup() {
            std::error_code ec;
            fs::remove(dir/"new",ec);
            fs::remove(dir/"old",ec);
            fs::remove(dir,ec);
        }
    } cleanup{staging};
    std::ofstream stream(staging/"new",std::ios::binary);
    stream<<text<<'\n';
    stream.close();
    if (!stream) throw std::runtime_error("Write failed: "+path.u8string());
    if (fs::exists(path)) {
        auto backup=path;
        backup+=".bak";
        fs::copy_file(path,staging/"old");
        fs::rename(staging/"old",backup);
    }
    // Same-volume replacement. Never unlink the live scene before committing.
    fs::rename(staging/"new",path);
}
inline Json ReadJson(const fs::path& path) {
    if (!fs::is_regular_file(fs::symlink_status(path)) || fs::is_symlink(path.parent_path()))
        throw std::runtime_error("Expected a local JSON file: "+path.u8string());
    if(fs::file_size(path)>32*1024*1024) throw std::runtime_error("JSON file exceeds 32 MB.");
    std::ifstream in(path,std::ios::binary); if(!in) throw std::runtime_error("Cannot read "+path.u8string());
    return Json::parse(in,[](int depth,Json::parse_event_t,Json&){
        if(depth>64) throw std::runtime_error("JSON nesting exceeds 64 levels.");
        return true;
    });
}
inline Json Vec(Vector2 v) {return Json::array({v.x,v.y});}
inline Json RGBA(Color c) {return Json::array({c.r,c.g,c.b,c.a});}
inline float Number(const Json& j,float low=-1000000,float high=1000000) {
    if(!j.is_number()) throw std::runtime_error("Expected a number.");
    float v=j.get<float>(); if(!std::isfinite(v)||v<low||v>high) throw std::runtime_error("Invalid numeric property."); return v;
}
inline int Int(const Json& j,int low,int high) {
    if(!j.is_number_integer()) throw std::runtime_error("Expected an integer.");
    if(j.is_number_unsigned()) {auto n=j.get<std::uint64_t>();if(n>static_cast<std::uint64_t>(high)|| (low>0 && n<static_cast<std::uint64_t>(low))) throw std::runtime_error("Invalid integer property.");return static_cast<int>(n);}
    auto n=j.get<std::int64_t>();if(n<low||n>high) throw std::runtime_error("Invalid integer property.");return static_cast<int>(n);
}
inline Vector2 ReadVec(const Json& j,float low=-1000000,float high=1000000) {
    if(!j.is_array()||j.size()!=2) throw std::runtime_error("Invalid vector.");
    return {Number(j.at(0),low,high),Number(j.at(1),low,high)};
}
inline Color ReadColor(const Json& j) {
    if(!j.is_array()||j.size()!=4) throw std::runtime_error("Invalid color.");
    auto byte=[&](int i){return static_cast<unsigned char>(Int(j.at(i),0,255));}; return {byte(0),byte(1),byte(2),byte(3)};
}
inline std::string AssetName(const AssetLibrary& lib,int id) {
    if(!id) return "";
    auto a=lib.All().find(id); if(a==lib.All().end()) throw std::runtime_error("Cannot save: missing asset ID.");
    return a->second.name;
}
inline bool ValidScript(const std::string& file) {
    if(file.empty()) return true;
    fs::path p=fs::u8path(file);
    return !p.has_parent_path() && HasExtension(p,".lua") && ValidName(p.stem().u8string());
}
inline Json Serialize(const Registry& scene,const AssetLibrary& lib,Color background) {
    Json entities=Json::array();
    for(const auto& [id,name]:scene.names) {
        auto t=scene.transforms.at(id);
        Json e={{"id",id},{"name",name},{"position",Vec(t.position)},{"size",Vec(t.size)}};
        if(scene.sprites.count(id)) {
            const auto& s=scene.sprites.at(id); Json seq=Json::array();
            for(int frame:s.sequence) seq.push_back(AssetName(lib,frame));
            e["sprite"]={{"texture",AssetName(lib,s.asset)},{"tint",RGBA(s.tint)},{"layer",s.layer},
              {"columns",s.columns},{"rows",s.rows},{"frames",s.frames},{"firstFrame",s.firstFrame},{"fps",s.fps},
              {"animation",static_cast<int>(s.animation)},{"flipWithDirection",s.flipWithDirection},{"preserveAspect",s.preserveAspect},
              {"visualScale",s.visualScale},{"visualOffset",Vec(s.visualOffset)},{"rotation",s.rotation},{"tiltWithFlight",s.tiltWithFlight},
              {"sequence",seq},{"useSequence",s.useSequence},{"loop",s.loop}};
        }
        if(scene.bodies.count(id)) {auto b=scene.bodies.at(id); e["rigidbody"]={{"type",static_cast<int>(b.type)},{"gravity",b.gravity},{"velocity",Vec(b.velocity)}};}
        if(scene.colliders.count(id)) {
            e["boxCollider"]=true;
            if(scene.colliders.at(id).trigger) e["trigger"]=true;
        }
        if(scene.controllers.count(id)) {auto c=scene.controllers.at(id); e["controller"]={{"mode",static_cast<int>(c.mode)},{"speed",c.speed},{"jump",c.jump},{"autoSpeed",c.autoSpeed}};}
        if(scene.scripts.count(id)) {auto s=scene.scripts.at(id); e["script"]={{"file",s.file},{"enabled",s.enabled}};}
        entities.push_back(std::move(e));
    }
    Json result={{"format","nova2d-scene"},{"version",1},{"background",RGBA(background)},{"entities",std::move(entities)}};
    if(scene.cameraTarget) result["cameraTarget"]=scene.cameraTarget;
    return result;
}
inline void Deserialize(const Json& doc,AssetLibrary& lib,Registry& output,Color& background) {
    if(doc.at("format")!="nova2d-scene"||doc.at("version")!=1) throw std::runtime_error("Unsupported Nova2D scene format.");
    Color bg=ReadColor(doc.at("background"));
    const auto& entities=doc.at("entities"); if(!entities.is_array()||entities.size()>20000) throw std::runtime_error("Invalid entity list.");
    Registry next;
    for(const auto& e:entities) {
        Entity id=static_cast<Entity>(Int(e.at("id"),1,100000000));
        if(next.Exists(id)) throw std::runtime_error("Duplicate entity ID.");
        auto name=e.at("name").get<std::string>(); if(name.size()>4096) throw std::runtime_error("Entity name too long.");
        next.Restore(id,name,ReadVec(e.at("position")),ReadVec(e.at("size"),1,10000),WHITE);
        if(!e.contains("sprite")) next.sprites.erase(id);
        else {
            const auto& j=e.at("sprite"); auto& s=next.sprites.at(id);
            s.asset=lib.Reference(j.at("texture").get<std::string>()); s.tint=ReadColor(j.at("tint")); s.layer=Int(j.at("layer"),-100000,100000);
            s.columns=Int(j.at("columns"),1,128); s.rows=Int(j.at("rows"),1,128); s.frames=Int(j.at("frames"),1,16384); s.firstFrame=Int(j.at("firstFrame"),0,16383);
            if(s.firstFrame+s.frames>s.columns*s.rows) throw std::runtime_error("Invalid sprite sheet frame range.");
            s.fps=Number(j.at("fps"),1,60); s.animation=static_cast<AnimationMode>(Int(j.at("animation"),0,2));
            s.flipWithDirection=j.at("flipWithDirection").get<bool>(); s.preserveAspect=j.at("preserveAspect").get<bool>();
            s.visualScale=Number(j.at("visualScale"),0.05f,20); s.visualOffset=ReadVec(j.at("visualOffset")); s.rotation=Number(j.at("rotation"));
            s.tiltWithFlight=j.at("tiltWithFlight").get<bool>(); s.useSequence=j.at("useSequence").get<bool>(); s.loop=j.at("loop").get<bool>();
            const auto& seq=j.at("sequence"); if(!seq.is_array()||seq.size()>16384) throw std::runtime_error("Invalid animation sequence.");
            for(const auto& frame:seq) {int aid=lib.Reference(frame.get<std::string>());if(!aid) throw std::runtime_error("Empty frame asset.");s.sequence.push_back(aid);}
        }
        if(e.contains("rigidbody")) {const auto& j=e.at("rigidbody"); auto& b=next.bodies[id]; b.type=static_cast<BodyType>(Int(j.at("type"),0,1)); b.gravity=Number(j.at("gravity"),-5000,5000); b.velocity=ReadVec(j.at("velocity"),-5000,5000);}
        if(e.value("boxCollider",false)) next.colliders[id]={e.value("trigger",false)};
        if(e.contains("controller")) {const auto& j=e.at("controller"); auto& c=next.controllers[id]; c.mode=static_cast<ControlMode>(Int(j.at("mode"),0,1)); c.speed=Number(j.at("speed"),0,1000); c.jump=Number(j.at("jump"),0,1500); c.autoSpeed=Number(j.at("autoSpeed"),-500,500);}
        if(e.contains("script")) {const auto& j=e.at("script");auto file=j.at("file").get<std::string>();if(!ValidScript(file))throw std::runtime_error("Invalid script filename.");next.scripts[id]={file,j.at("enabled").get<bool>()};}
    }
    if (doc.contains("cameraTarget")) {
        next.cameraTarget=Int(doc.at("cameraTarget"),1,100000000);
        if(!next.Exists(next.cameraTarget)) throw std::runtime_error("Invalid camera target.");
    }
    output=std::move(next);background=bg;
}
inline void SaveScene(const fs::path& root,const std::string& name,const Registry& scene,AssetLibrary& lib,Color background) {
    auto data=Serialize(scene,lib,background); Registry validated; Color bg{};
    Deserialize(data,lib,validated,bg); // Never write a scene we cannot reload.
    WriteJson(ScenePath(root,name),data);
}
inline void LoadScene(const fs::path& root,const std::string& name,AssetLibrary& lib,Registry& scene,Color& background) {
    Deserialize(ReadJson(ScenePath(root,name)),lib,scene,background);
}
inline void EnsureFolders(const fs::path& root) {
    if(fs::is_symlink(root)) throw std::runtime_error("Linked project directory.");
    for(const char* p:{"Assets","Assets/Imported","Scenes","Scripts","Audio"}) {
        if(fs::is_symlink(root/p)) throw std::runtime_error("Linked project subdirectory.");
        fs::create_directories(root/p);
    }
}
inline void SaveProject(const fs::path& root,const std::string& name,const std::string& scene) {
    if(!ValidName(name)||!ValidName(scene)) throw std::runtime_error("Invalid project or scene name.");
    WriteJson(root/"project.json",{{"format","nova2d-project"},{"version",1},{"name",name},{"lastScene",scene}});
}
inline std::string LastScene(const fs::path& root) {
    auto j=ReadJson(root/"project.json");
    if(j.at("format")!="nova2d-project"||j.at("version")!=1) throw std::runtime_error("Unsupported project format.");
    auto name=j.at("lastScene").get<std::string>(); if(!ValidName(name)) throw std::runtime_error("Invalid last scene."); return name;
}
inline std::vector<std::string> ListNames(const fs::path& folder,bool directories) {
    std::vector<std::string> names;std::error_code ec;
    for(fs::directory_iterator it(folder,ec),end;!ec&&it!=end;it.increment(ec)) {
        std::error_code e;
        if(!it->is_symlink(e) && (directories?it->is_directory(e):it->is_regular_file(e)&&HasExtension(it->path(),".json"))) {
            auto n=(directories?it->path().filename():it->path().stem()).u8string(); if(ValidName(n)) names.push_back(n);
        }
    }
    std::sort(names.begin(),names.end());return names;
}
}
