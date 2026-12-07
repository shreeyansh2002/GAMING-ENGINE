#include "Engine/Scripting/ScriptEngine.hpp"
#include "Engine/Physics/CollisionEvents.hpp"
#include "Engine/Audio/AudioSystem.hpp"
extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <cstdlib>

namespace Nova {
namespace fs = std::filesystem;
namespace {
struct KeyName { const char* name; int key; };
constexpr KeyName keys[] = {
    {"A",KEY_A},{"B",KEY_B},{"C",KEY_C},{"D",KEY_D},{"E",KEY_E},{"F",KEY_F},
    {"G",KEY_G},{"H",KEY_H},{"I",KEY_I},{"J",KEY_J},{"K",KEY_K},{"L",KEY_L},
    {"M",KEY_M},{"N",KEY_N},{"O",KEY_O},{"P",KEY_P},{"Q",KEY_Q},{"R",KEY_R},
    {"S",KEY_S},{"T",KEY_T},{"U",KEY_U},{"V",KEY_V},{"W",KEY_W},{"X",KEY_X},
    {"Y",KEY_Y},{"Z",KEY_Z},{"0",KEY_ZERO},{"1",KEY_ONE},{"2",KEY_TWO},
    {"3",KEY_THREE},{"4",KEY_FOUR},{"5",KEY_FIVE},{"6",KEY_SIX},
    {"7",KEY_SEVEN},{"8",KEY_EIGHT},{"9",KEY_NINE},
    {"LEFT",KEY_LEFT},{"RIGHT",KEY_RIGHT},{"UP",KEY_UP},{"DOWN",KEY_DOWN},
    {"SPACE",KEY_SPACE},{"ENTER",KEY_ENTER},{"ESCAPE",KEY_ESCAPE},
    {"TAB",KEY_TAB},{"LEFT_SHIFT",KEY_LEFT_SHIFT},{"RIGHT_SHIFT",KEY_RIGHT_SHIFT}
};
int Key(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    for (const auto& k:keys) if (std::strcmp(k.name,name)==0) return k.key;
    return luaL_error(L,"unknown input key: %s",name);
}
int MouseButton(lua_State* L) {
    const char* n=luaL_checkstring(L,1);
    if (!std::strcmp(n,"LEFT")) return 0;
    if (!std::strcmp(n,"RIGHT")) return 1;
    if (!std::strcmp(n,"MIDDLE")) return 2;
    return luaL_error(L,"unknown mouse button: %s",n);
}
void Append(std::vector<std::string>& log, std::string line) {
    if (line.size()>2000) line.resize(2000);
    if (log.size()>=200) log.erase(log.begin());
    log.push_back(std::move(line));
}
struct State {
    lua_State* L = nullptr;
    Registry* scene = nullptr;
    Entity id = 0;
    ScriptInput input{};
    std::vector<std::string>* logs = nullptr;
    std::map<std::string,int> actions;
    AudioSystem* audio=nullptr;
    std::array<std::string,4>* hud=nullptr;
    std::string label;
    std::size_t allocated = 0;
    bool running = false;
    ~State() { if(L) lua_close(L); }
};
constexpr std::size_t MemoryLimit = 16*1024*1024;
void* Allocate(void* ud, void* p, std::size_t oldSize, std::size_t newSize) {
    auto& s=*static_cast<State*>(ud);
    if (!p) oldSize=0;
    if (!newSize) { std::free(p); s.allocated-=oldSize; return nullptr; }
    if (newSize>oldSize && newSize-oldSize>MemoryLimit-s.allocated) return nullptr;
    void* next=std::realloc(p,newSize);
    if(next) s.allocated=s.allocated-oldSize+newSize;
    return next;
}
State& Context(lua_State* L) {
    return *static_cast<State*>(lua_touserdata(L,lua_upvalueindex(1)));
}
Transform& Tr(lua_State* L) {
    auto& c=Context(L);
    if (!c.scene || !c.scene->transforms.count(c.id)) luaL_error(L,"entity no longer exists");
    return c.scene->transforms.at(c.id);
}
Rigidbody& DynamicBody(lua_State* L) {
    auto& c=Context(L);
    auto it=c.scene->bodies.find(c.id);
    if(it==c.scene->bodies.end() || it->second.type!=BodyType::Dynamic)
        luaL_error(L,"a Dynamic Rigidbody 2D is required");
    if(c.scene->controllers.count(c.id)) luaL_error(L,"set Motion preset to No controller before using scripted physics");
    return it->second;
}
float Num(lua_State* L, int i, float limit=1000000) {
    auto n=luaL_checknumber(L,i);
    if(!std::isfinite(n)||n < -limit||n > limit) luaL_error(L,"number is outside supported range");
    return static_cast<float>(n);
}
int Move(lua_State* L) {
    float x=Num(L,2), y=Num(L,3); auto& t=Tr(L);
    t.position.x=std::clamp(t.position.x+x,-1000000.0f,1000000.0f);
    t.position.y=std::clamp(t.position.y+y,-1000000.0f,1000000.0f); return 0;
}
int SetPosition(lua_State* L) { float x=Num(L,2),y=Num(L,3); Tr(L).position={x,y}; return 0; }
int GetPosition(lua_State* L) { auto p=Tr(L).position; lua_pushnumber(L,p.x); lua_pushnumber(L,p.y); return 2; }
int SetVelocity(lua_State* L) { float x=Num(L,2,1600),y=Num(L,3,1600); DynamicBody(L).velocity={x,y}; return 0; }
int GetVelocity(lua_State* L) { auto& c=Context(L); auto it=c.scene->bodies.find(c.id); Vector2 v=it==c.scene->bodies.end()?Vector2{}:it->second.velocity; lua_pushnumber(L,v.x);lua_pushnumber(L,v.y);return 2; }
int Grounded(lua_State* L) {auto& c=Context(L); auto it=c.scene->bodies.find(c.id); lua_pushboolean(L,it!=c.scene->bodies.end()&&it->second.grounded);return 1;}
int Jump(lua_State* L) {float speed=Num(L,2,1500);if(speed<0)return luaL_error(L,"jump speed must be positive");auto& b=DynamicBody(L);bool ok=b.grounded;if(ok){b.velocity.y=-speed;b.grounded=false;}lua_pushboolean(L,ok);return 1;}
int GetId(lua_State* L) { lua_pushinteger(L,Context(L).id);return 1; }
int GetName(lua_State* L) {auto& c=Context(L);lua_pushstring(L,c.scene->names.at(c.id).c_str());return 1;}
int MouseOver(lua_State* L) {auto& c=Context(L);auto r=c.scene->Bounds(c.id);auto m=c.input.mouse;lua_pushboolean(L,c.input.mouseInView&&m.x>=r.x&&m.x<r.x+r.width&&m.y>=r.y&&m.y<r.y+r.height);return 1;}
int SetRotation(lua_State* L) {float r=Num(L,2);auto& c=Context(L);auto it=c.scene->sprites.find(c.id);if(it==c.scene->sprites.end())return luaL_error(L,"Sprite Renderer required");it->second.rotation=r;return 0;}
int IsDown(lua_State* L) {int k=Key(L);lua_pushboolean(L,Context(L).input.down[k]);return 1;}
int IsPressed(lua_State* L) {int k=Key(L);lua_pushboolean(L,Context(L).input.pressed[k]);return 1;}
int MouseDown(lua_State* L) {int k=MouseButton(L);auto& i=Context(L).input;lua_pushboolean(L,i.mouseInView&&i.mouseDown[k]);return 1;}
int MousePressed(lua_State* L) {int k=MouseButton(L);auto& i=Context(L).input;lua_pushboolean(L,i.mouseInView&&i.mousePressed[k]);return 1;}
int MousePosition(lua_State* L) {auto& i=Context(L).input;lua_pushnumber(L,i.mouse.x);lua_pushnumber(L,i.mouse.y);lua_pushboolean(L,i.mouseInView);return 3;}
int Print(lua_State* L) {
    auto& c=Context(L);
    // luaL_tolstring can raise; do not hold C++ string objects across this call.
    const int n=lua_gettop(L);
    if(n>64)return luaL_error(L,"print supports at most 64 arguments");
    luaL_checkstack(L,n+8,"print arguments");
    for(int i=1;i<=n;++i) {luaL_tolstring(L,i,nullptr);}
    try {std::string line=c.label+": ";for(int i=1;i<=n;++i){if(i>1)line+=' ';line+=lua_tostring(L,n+i);}Append(*c.logs,std::move(line));} catch (...) {}
    lua_settop(L,n); return 0;
}
void Bind(lua_State* L, State& s, const char* name, lua_CFunction f) {lua_pushlightuserdata(L,&s);lua_pushcclosure(L,f,1);lua_setfield(L,-2,name);}
bool Protected(State& s,int args);
#include "Engine/Scripting/ReviewBindings.hpp"
void RemoveGlobal(lua_State* L,const char* n){lua_pushnil(L);lua_setglobal(L,n);}
void OpenLib(lua_State* L,const char* n,lua_CFunction f){luaL_requiref(L,n,f,1);lua_pop(L,1);}
// Keep this small API intended for locally authored scripts, not a security sandbox.
int Setup(lua_State* L) {
    auto& s=Context(L);
    OpenLib(L,"_G",luaopen_base); OpenLib(L,LUA_MATHLIBNAME,luaopen_math);
    OpenLib(L,LUA_TABLIBNAME,luaopen_table); OpenLib(L,LUA_STRLIBNAME,luaopen_string);
    OpenLib(L,LUA_UTF8LIBNAME,luaopen_utf8);
    for(const char* n:{"dofile","loadfile","load","collectgarbage","pcall","xpcall"}) RemoveGlobal(L,n);
    lua_pushlightuserdata(L,&s);lua_pushcclosure(L,Print,1);lua_setglobal(L,"print");
    lua_newtable(L);
    Bind(L,s,"move",Move);Bind(L,s,"set_position",SetPosition);Bind(L,s,"get_position",GetPosition);
    Bind(L,s,"set_velocity",SetVelocity);Bind(L,s,"get_velocity",GetVelocity);Bind(L,s,"jump",Jump);
    Bind(L,s,"is_grounded",Grounded);Bind(L,s,"get_id",GetId);Bind(L,s,"get_name",GetName);
    Bind(L,s,"is_mouse_over",MouseOver);Bind(L,s,"set_rotation",SetRotation);
    lua_setglobal(L,"entity");lua_newtable(L);
    Bind(L,s,"is_down",IsDown);Bind(L,s,"is_pressed",IsPressed);Bind(L,s,"mouse_down",MouseDown);
    Bind(L,s,"mouse_pressed",MousePressed);Bind(L,s,"mouse_position",MousePosition);lua_setglobal(L,"input");BindReview(L,s);return 0;
}
void InstructionLimit(lua_State* L, lua_Debug*) {luaL_error(L,"script instruction limit exceeded (possible infinite loop)");}
void Error(State& s) {const char* e=lua_tostring(s.L,-1);Append(*s.logs,s.label+": "+(e?e:"Lua error"));lua_settop(s.L,0);s.running=false;}
bool Protected(State& s,int args) {
    lua_sethook(s.L,InstructionLimit,LUA_MASKCOUNT,100000);
    int rc=lua_pcall(s.L,args,0,0);lua_sethook(s.L,nullptr,0,0);
    if(rc!=LUA_OK){Error(s);return false;}return true;
}
int InvokeCallback(lua_State* L) {
    const char* name=static_cast<const char*>(lua_touserdata(L,1));
    bool withDt=lua_toboolean(L,2)!=0;
    lua_getglobal(L,name);
    if(lua_isnil(L,-1))return 0;
    if(!lua_isfunction(L,-1))return luaL_error(L,"%s must be a function",name);
    if(withDt)lua_pushvalue(L,3);
    lua_call(L,withDt?1:0,0);return 0;
}
void Callback(State& s,const char* name,float dt,bool withDt) {
    if(!s.running)return;
    lua_pushcfunction(s.L,InvokeCallback);
    lua_pushlightuserdata(s.L,const_cast<char*>(name));
    lua_pushboolean(s.L,withDt);lua_pushnumber(s.L,dt);
    Protected(s,3);
}
std::string ReadScript(const fs::path& project,const std::string& file) {
    auto p=fs::u8path(file);
    if(p.empty()||p.has_parent_path()||p.has_root_path()||p.extension()!=".lua")throw std::runtime_error("use a local .lua filename");
    auto root=fs::canonical(project/"Scripts");auto full=fs::canonical(root/p);
    if(full.parent_path()!=root||!fs::is_regular_file(full)||fs::file_size(full)>1024*1024)throw std::runtime_error("script must be a local regular file of at most 1 MiB");
    std::ifstream in(full,std::ios::binary);if(!in)throw std::runtime_error("cannot open script");
    std::string text((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
    if(in.bad()||text.size()>1024*1024)throw std::runtime_error("cannot read script");
    if(text.compare(0,3,"\xEF\xBB\xBF")==0)text.erase(0,3);
    return text;
}
}
struct ScriptEngine::Impl {std::vector<std::string> logs; AudioSystem audio; CollisionEvents contacts; std::array<std::string,4> hud{};std::vector<std::unique_ptr<State>> states;};
ScriptEngine::ScriptEngine():impl(std::make_unique<Impl>()){}
ScriptEngine::~ScriptEngine()=default;
void ScriptEngine::Stop(){impl->states.clear();impl->audio.Clear();impl->contacts.Reset();impl->hud={};}
void ScriptEngine::Start(Registry& scene,const fs::path& project,const ScriptInput& input){
    Stop();impl->audio.SetProject(project);
    for(const auto& [id,component]:scene.scripts){
        if(!component.enabled||component.file.empty()||!scene.Exists(id))continue;
        auto s=std::make_unique<State>();s->id=id;s->scene=&scene;s->input=input;s->logs=&impl->logs;s->audio=&impl->audio;s->hud=&impl->hud;s->label=scene.names.at(id)+" ["+component.file+"]";
        try {
            auto code=ReadScript(project,component.file);
            s->L=lua_newstate(Allocate,s.get());if(!s->L)throw std::runtime_error("cannot allocate Lua state");
            lua_pushlightuserdata(s->L,s.get());lua_pushcclosure(s->L,Setup,1);
            if(!Protected(*s,0))continue;
            auto chunk="@"+component.file;
            if(luaL_loadbufferx(s->L,code.data(),code.size(),chunk.c_str(),"t")!=LUA_OK){Error(*s);continue;}
            if(!Protected(*s,0))continue;
            s->running=true;Callback(*s,"on_start",0,false);
            impl->states.push_back(std::move(s));
        } catch(const std::exception& e){Append(impl->logs,s->label+": "+e.what());}
    }
    Append(impl->logs,"Lua: "+std::to_string(ActiveCount())+" active script(s)");
}
void ScriptEngine::Update(float dt,const ScriptInput& input){for(auto& s:impl->states){if(!s->running)continue;s->input=input;Callback(*s,"on_update",dt,true);}}
void ScriptEngine::AfterPhysics(Registry& scene){
    auto events=impl->contacts.Step(scene);
    for(auto e:events){
        const char* fn=e.phase==ContactEvent::Enter?"on_collision_enter":e.phase==ContactEvent::Stay?"on_collision_stay":"on_collision_exit";
        for(auto& s:impl->states){
            Entity other=s->id==e.a?e.b:s->id==e.b?e.a:0;
            if(other&&scene.Exists(other)&&scene.Exists(s->id))ContactCallback(*s,fn,other,scene.names.at(other));
        }
    }
}
void ScriptEngine::UpdateAudio(bool paused){impl->audio.Update(paused);}
const std::array<std::string,4>& ScriptEngine::HUD()const{return impl->hud;}
void ScriptEngine::DrawHUD()const{
    int y=12;
    for(const auto& line:impl->hud)if(!line.empty()){
        DrawRectangle(12,y,std::min(936,MeasureText(line.c_str(),20)+20),28,Color{20,30,42,220});
        DrawText(line.c_str(),22,y+4,20,RAYWHITE);y+=32;
    }
}
std::size_t ScriptEngine::ActiveCount()const{std::size_t n=0;for(auto& s:impl->states)if(s->running)++n;return n;}
const std::vector<std::string>& ScriptEngine::Logs()const{return impl->logs;}
void ScriptEngine::ClearLogs(){impl->logs.clear();}
ScriptInput CaptureScriptInput(Vector2 mouse,bool inView,bool accept){
    ScriptInput result;result.mouse=mouse;if(!accept||!IsWindowFocused())return result;
    result.mouseInView=inView;
    for(auto& k:keys){result.down[k.key]=IsKeyDown(k.key);result.pressed[k.key]=IsKeyPressed(k.key);result.released[k.key]=IsKeyReleased(k.key);}
    for(int b=0;b<3;++b){result.mouseDown[b]=IsMouseButtonDown(b);result.mousePressed[b]=IsMouseButtonPressed(b);result.mouseReleased[b]=IsMouseButtonReleased(b);}
    return result;
}
}
