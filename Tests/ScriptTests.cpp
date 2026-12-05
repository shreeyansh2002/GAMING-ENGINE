#include "Engine/Scripting/ScriptEngine.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <cmath>
using namespace Nova;
namespace fs=std::filesystem;
static void Require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
int main(){
    auto root=fs::temp_directory_path()/("Nova2D_lua_test_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        fs::create_directories(root/"Scripts");
        auto put=[&](const char* file,const char* text){std::ofstream out(root/"Scripts"/file);out<<text;out.close();Require(bool(out),"write script");};
        put("Move.lua","n=0\nfunction on_start() entity:set_position(10,20);print('start') end\nfunction on_update(dt) if input.is_down('D') then entity:move(100*dt,0) end; if input.mouse_pressed('LEFT') and entity:is_mouse_over() then n=n+1;entity:move(0,n) end end");
        Registry scene;auto a=scene.CreateEmpty("A",{0,0});auto b=scene.CreateEmpty("B",{0,0});scene.scripts[a]={"Move.lua",true};scene.scripts[b]={"Move.lua",false};
        ScriptEngine runtime;runtime.Start(scene,root);Require(runtime.ActiveCount()==1,"one enabled script");Require(scene.transforms[a].position.x==10,"on_start");Require(scene.transforms[b].position.x==0,"disabled script");
        ScriptInput input;input.down[KEY_D]=true;input.mouseInView=true;input.mouse={25,25};input.mousePressed[0]=true;
        runtime.Update(.1f,input);Require(std::abs(scene.transforms[a].position.x-20)<.001,"movement");Require(scene.transforms[a].position.y==21,"mouse input");
        runtime.Stop();Require(runtime.ActiveCount()==0,"stop");runtime.Update(.1f,input);Require(scene.transforms[a].position.x==20,"stop prevents updates");
        put("Move.lua","function on_start() entity:set_position(50,60) end\nfunction on_update(dt) entity:move(0,10) end");runtime.Start(scene,root);runtime.Update(.1f,{});Require(scene.transforms[a].position.y==70,"reload changed file");
        put("Move.lua","function on_update(dt) while true do end end");runtime.Start(scene,root);runtime.Update(.1f,{});Require(runtime.ActiveCount()==0,"infinite loop interrupted");
        put("Move.lua","function on_update(dt) error('expected') end");runtime.Start(scene,root);runtime.Update(.1f,{});Require(runtime.ActiveCount()==0,"runtime error isolated");
        put("Move.lua","function broken(");runtime.Start(scene,root);Require(runtime.ActiveCount()==0,"syntax error isolated");
        put("Move.lua","function on_update(dt) entity:set_velocity(120,0) end");scene.bodies[a]={BodyType::Dynamic};runtime.Start(scene,root);runtime.Update(.1f,{});Require(scene.bodies[a].velocity.x==120,"velocity binding");
        scene.controllers[a]={};runtime.Update(.1f,{});Require(runtime.ActiveCount()==0,"controller conflict reported");
        runtime.Stop();fs::remove_all(root);std::cout<<"PASS: Nova2D Lua execution, input, reload, errors, loop limit and physics bindings\n";return 0;
    } catch(const std::exception& e){std::error_code ec;fs::remove_all(root,ec);std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
