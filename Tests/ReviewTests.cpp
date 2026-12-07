#include "Engine/Scene/Project.hpp"
#include "Engine/Rendering/CameraSystem.hpp"
#include "Engine/Physics/Physics.hpp"
#include "Engine/Physics/CollisionEvents.hpp"
#include "Engine/Scripting/ScriptEngine.hpp"
#include <chrono>
#include <iostream>
#include <fstream>
#include <stdexcept>
using namespace Nova;
static void check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
int main(){
 auto dir=fs::temp_directory_path()/("NovaReview_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 try{
  EnsureFolders(dir);Registry s;AssetLibrary assets(dir/"Assets/Imported");Color bg=BLACK;
  auto p=s.CreateEmpty("Player",{0,0});auto coin=s.CreateEmpty("Coin",{20,0});s.colliders[p]={};s.colliders[coin]={true};s.bodies[p]={BodyType::Dynamic};s.bodies[p].gravity=0;s.scripts[p]={"Test.lua",true};s.cameras[p]={true,2,0,{4,5},0,true};
  SaveScene(dir,"Main",s,assets,bg);Registry loaded;LoadScene(dir,"Main",assets,loaded,bg);
  check(loaded.colliders.at(coin).trigger,"trigger JSON");check(loaded.cameras.at(p).zoom==2,"camera JSON");auto cam=MakeGameCamera(loaded,960,540);check(cam.zoom==2&&cam.target.x==24&&cam.target.y==25,"camera follow");
  auto copy=loaded.Duplicate(p);check(loaded.cameras.count(copy)==1,"camera duplication");loaded.Destroy(copy);check(!loaded.cameras.count(copy),"camera removal");
  std::ofstream file(dir/"Scripts/Test.lua");file<<R"LUA(function on_start() input.bind_action('go','D'); hud.set(1,'ready'); assert(audio.play('missing.wav')==false) end
function on_update(dt) if input.is_action_down('go') then entity:set_velocity(100,0) end end
function on_collision_enter(id,name) if name=='Coin' then hud.set(2,'enter') end end
function on_collision_stay(id,name) if name=='Coin' then hud.set(3,'stay') end end
function on_collision_exit(id,name) if name=='Coin' then hud.set(4,'exit') end end)LUA";file.close();
  ScriptEngine runtime;runtime.Start(loaded,dir);check(runtime.ActiveCount()==1&&runtime.HUD()[0]=="ready","Lua startup, HUD and missing audio");
  ScriptInput in;in.down[KEY_D]=true;runtime.Update(.1f,in);check(loaded.bodies.at(p).velocity.x==100,"action binding");
  UpdatePhysics(loaded,.1f,{});check(loaded.transforms.at(p).position.x==10,"trigger does not block movement");
  runtime.AfterPhysics(loaded);check(runtime.HUD()[1]=="enter","enter callback");runtime.AfterPhysics(loaded);check(runtime.HUD()[2]=="stay","stay callback");
  loaded.transforms.at(coin).position={500,0};runtime.AfterPhysics(loaded);check(runtime.HUD()[3]=="exit","exit callback");runtime.Stop();check(runtime.HUD()[0].empty(),"runtime reset");
  fs::remove_all(dir);std::cout<<"PASS: camera, trigger JSON, action, HUD, collision callbacks and missing audio\n";return 0;
 }catch(const std::exception& e){std::error_code ec;fs::remove_all(dir,ec);std::cerr<<e.what()<<'\n';return 1;}
}
