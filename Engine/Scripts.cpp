#include "Engine/Game.hpp"
#include "Engine/Scene/Project.hpp"
#include <lua.hpp>
#include <cstdlib>

namespace Nova {
void Audio::Start(const fs::path& root,std::string& status) {
    Stop();
    auto folder=root/"Audio";
    try {
        if(!fs::is_directory(folder) || fs::is_symlink(folder)) return;
        size_t total=0;
        for(auto& entry:fs::directory_iterator(folder)) {
            auto path=entry.path();
            if(!HasExtension(path,".wav") || !fs::is_regular_file(entry.symlink_status())) continue;
            auto size=entry.file_size();
            if(size<44 || size>4*1024*1024 || total+size>32*1024*1024 || clips.size()>=64) {
                status="Skipped oversized or invalid audio: "+path.filename().u8string();
                continue;
            }
            total+=static_cast<size_t>(size);
            if(!opened) {
                InitAudioDevice();
                opened=IsAudioDeviceReady();
                if(!opened) {status="Audio device unavailable.";return;}
            }
            std::ifstream in(path,std::ios::binary);
            std::vector<unsigned char> bytes(static_cast<size_t>(size));
            if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size))) continue;
            auto name=path.filename().u8string();
            auto& clip=clips[name];
            Wave wave=LoadWaveFromMemory(".wav",bytes.data(),static_cast<int>(size));
            if(wave.data) {
                if(wave.channels<=2 && wave.sampleRate>=8000 && wave.sampleRate<=96000 &&
                   wave.frameCount<=wave.sampleRate*10) clip.sound=LoadSoundFromWave(wave);
                UnloadWave(wave);
            }
            if(!IsSoundValid(clip.sound)) {
                clips.erase(name);
                status="Cannot load short WAV effect: "+name;
            }
        }
    } catch(const std::exception& ex) {status=ex.what();}
}
namespace {
struct Instance {
    size_t bytes=0;
    lua_State* vm=nullptr;
    Entity id=0;
    Registry* scene=nullptr;
    GameInput input{};
    char effect[256]{};
    float volume=1;
    bool started=false;
    int remaining=0;
    std::string file;
    ~Instance() { if(vm) lua_close(vm); }
    static void* Allocate(void* user,void* ptr,size_t old,size_t size) {
        auto& used=static_cast<Instance*>(user)->bytes;
        if (!ptr) old=0;
        if (!size) { std::free(ptr); used-=old; return nullptr; }
        if (size>4*1024*1024-(used-old)) return nullptr;
        void* result=std::realloc(ptr,size);
        if(result) used=used-old+size;
        return result;
    }
    static Instance& Self(lua_State* L) {
        return **static_cast<Instance**>(lua_getextraspace(L));
    }
    static void Limit(lua_State* L,lua_Debug*) {
        if(--Self(L).remaining<=0) luaL_error(L,"instruction limit exceeded");
    }
    static int PlaySoundEffect(lua_State* L) {
        size_t length=0;
        auto name=luaL_checklstring(L,1,&length);
        auto& self=Self(L);
        float gain=static_cast<float>(luaL_optnumber(L,2,1));
        if(length>=sizeof(self.effect) || !std::isfinite(gain)) return luaL_error(L,"invalid sound");
        std::memcpy(self.effect,name,length);
        self.effect[length]=0;
        self.volume=std::clamp(gain,0.f,1.f);
        return 0;
    }
    bool drawing=false;
    int calls=0;
    enum Shape { Line, Disc, Rect, Text, Gradient };
    static int ShapeCall(lua_State* L) {
        auto& inst=Self(L);
        if(!inst.drawing || ++inst.calls>2048) return luaL_error(L,"invalid drawing call or budget exceeded");
        auto num=[&](int i) {
            float v=static_cast<float>(luaL_checknumber(L,i));
            if(!std::isfinite(v) || std::abs(v)>16384) luaL_error(L,"invalid coordinate");
            return v;
        };
        auto color=[&](int i) {
            auto rgb=static_cast<unsigned>(luaL_checkinteger(L,i));
            return GetColor((rgb<<8)|255u);
        };
        auto x=num(1), y=num(2);
        auto ix=static_cast<int>(x), iy=static_cast<int>(y);
        switch(lua_tointeger(L,lua_upvalueindex(1))) {
        case Line: DrawLineEx({x,y},{num(3),num(4)},std::clamp(num(5),1.f,256.f),color(6)); break;
        case Disc: DrawCircleV({x,y},std::clamp(num(3),0.f,1024.f),color(4)); break;
        case Rect: DrawRectangleRec({x,y,num(3),num(4)},color(5)); break;
        case Gradient: DrawRectangleGradientV(ix,iy,static_cast<int>(num(3)),static_cast<int>(num(4)),color(5),color(6)); break;
        case Text: {
            size_t len=0;
            auto value=luaL_checklstring(L,3,&len);
            if(len>256) return luaL_error(L,"label too long");
            int size=std::clamp(static_cast<int>(num(4)),10,120);
            if(lua_toboolean(L,6)) ix-=MeasureText(value,size)/2;
            DrawText(value,ix,iy,size,color(5));
            break;
        }
        }
        return 0;
    }
    static int Step(lua_State* L) {
        auto& instance=Self(L);
        auto& world=*instance.scene;
        auto id=instance.id;
        auto& pos=world.transforms.at(id).position;
        auto body=world.bodies.find(id);
        auto set=[&](const char* key,float v){lua_pushnumber(L,v);lua_setglobal(L,key);};
        auto get=[&](const char* key,float limit) {
            lua_getglobal(L,key);
            float v=static_cast<float>(luaL_checknumber(L,-1));
            lua_pop(L,1);
            if(!std::isfinite(v)||std::abs(v)>limit) luaL_error(L,"invalid %s",key);
            return v;
        };
        set("x",pos.x);set("y",pos.y);
        set("direction",instance.input.direction);
        auto button=[&](const char* key,bool held){lua_pushboolean(L,held);lua_setglobal(L,key);};
        button("punch",instance.input.punch);
        button("kick",instance.input.kick);
        button("block",instance.input.block);
        button("restart",instance.input.restart);
        lua_pushboolean(L,instance.input.jump);lua_setglobal(L,"jump");
        if (body!=world.bodies.end()) {
            set("vx",body->second.velocity.x);set("vy",body->second.velocity.y);
            lua_pushboolean(L,body->second.grounded);lua_setglobal(L,"grounded");
        }
        auto call=[&](const char* key,int other=0){
            lua_getglobal(L,key);
            if(lua_isnil(L,-1)) { lua_pop(L,1); return; }
            if(other) lua_pushinteger(L,other);
            else lua_pushnumber(L,FixedStep);
            lua_call(L,1,0);
        };
        if(!instance.started) { call("on_start"); instance.started=true; }
        for(auto pair:world.contacts) if(pair.first==id) call("on_trigger",pair.second);
        call("on_update");
        Vector2 next{get("x",1e7f),get("y",1e7f)};
        if(body!=world.bodies.end()) body->second.velocity={get("vx",1e5f),get("vy",1e5f)};
        pos=next;
        return 0;
    }
};
}
struct Scripts::State {
    std::map<Entity,Instance> instances;
};
void Scripts::Start(Registry& scene,const fs::path& root) {
    error.clear();
    if(IsWindowReady()) audio.Start(root,error);
    state=std::make_shared<State>();
    for(const auto& [id,s]:scene.scripts) {
        if(!s.enabled || s.file.empty() || !scene.Exists(id)) continue;
        try {
            auto path=root/"Scripts"/fs::u8path(s.file);
            if(!ValidScript(s.file) || fs::is_symlink(root/"Scripts") ||
                !fs::is_regular_file(fs::symlink_status(path)) || fs::file_size(path)>256*1024)
                throw std::runtime_error("missing, linked or oversized script");
            if(state->instances.size()>=64) throw std::runtime_error("script instance limit reached");
            std::ifstream stream(path,std::ios::binary);
            std::string code(static_cast<size_t>(fs::file_size(path)),0);
            if(!stream.read(code.data(),code.size())) throw std::runtime_error("read failed");
            auto& inst=state->instances[id];
            inst.file=s.file;
            inst.id=id;
            auto L=inst.vm=lua_newstate(Instance::Allocate,&inst);
            if(!L) throw std::runtime_error("cannot allocate Lua state");
            *static_cast<Instance**>(lua_getextraspace(L))=&inst;
            // Only expose math and selected base functions. No module loader or I/O.
            luaL_requiref(L,"math",luaopen_math,1);
            for(auto key:{"random","randomseed"}) {lua_pushnil(L);lua_setfield(L,-2,key);}
            lua_pop(L,1);
            luaL_requiref(L,"_G",luaopen_base,1);lua_pop(L,1);
            for(auto key:{"dofile","load","loadfile","print","warn","collectgarbage","pcall","xpcall","setmetatable","getmetatable"}) {
                lua_pushnil(L);lua_setglobal(L,key);
            }
            int shape=0;
            for(auto key:{"line","disc","rect","label","gradient"}) {
                lua_pushinteger(L,shape++);
                lua_pushcclosure(L,Instance::ShapeCall,1);
                lua_setglobal(L,key);
            }
            lua_pushcfunction(L,Instance::PlaySoundEffect);
            lua_setglobal(L,"play_sound");
            lua_pushcfunction(L,Instance::Step);
            lua_setfield(L,LUA_REGISTRYINDEX,"step");
            inst.remaining=100;
            lua_sethook(L,Instance::Limit,LUA_MASKCOUNT,1000);
            if(luaL_loadbufferx(L,code.data(),code.size(),s.file.c_str(),"t") || lua_pcall(L,0,0,0))
                throw std::runtime_error(lua_type(L,-1)==LUA_TSTRING?lua_tostring(L,-1):"script load failed");
        } catch(const std::exception& ex) {
            error=s.file+": "+ex.what();
            state->instances.erase(id);
        }
    }
}
void Scripts::Draw() {
    if(!state) return;
    for(auto it=state->instances.begin();it!=state->instances.end();) {
        auto& inst=it->second;
        auto L=inst.vm;
        if(!inst.started) { ++it; continue; }
        lua_getglobal(L,"on_draw");
        if(lua_isnil(L,-1)) { lua_pop(L,1); ++it; continue; }
        inst.remaining=100;
        inst.calls=0;
        inst.drawing=true;
        int result=lua_pcall(L,0,0,0);
        inst.drawing=false;
        if(result) {
            error=inst.file+": "+(lua_type(L,-1)==LUA_TSTRING?lua_tostring(L,-1):"drawing failed");
            it=state->instances.erase(it);
        } else ++it;
    }
}
void Scripts::Update(Registry& scene,GameInput input) {
    if(!state) return;
    for(auto it=state->instances.begin();it!=state->instances.end();) {
        auto& inst=it->second;
        if(!scene.Exists(inst.id)) { it=state->instances.erase(it); continue; }
        inst.input=input;
        inst.scene=&scene;
        inst.remaining=100;
        auto L=inst.vm;
        lua_getfield(L,LUA_REGISTRYINDEX,"step");
        if(lua_pcall(L,0,0,0)) {
            error=inst.file+": "+(lua_type(L,-1)==LUA_TSTRING?lua_tostring(L,-1):"script failed");
            it=state->instances.erase(it);
        } else {
            if(inst.effect[0]) {
                audio.Play(inst.effect,inst.volume);
                inst.effect[0]=0;
            }
            ++it;
        }
    }
}
}
