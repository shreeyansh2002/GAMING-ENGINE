#include "Engine/Scene/Project.hpp"
#include "Engine/Physics/Physics.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>
using namespace Nova;
static void Check(bool value,const char* msg) {if(!value) throw std::runtime_error(msg);}
int main() {
    auto base=fs::temp_directory_path()/ ("Nova2D_test_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        if(!fs::create_directory(base)) throw std::runtime_error("Cannot create test folder.");
        auto a=base/"Chess", b=base/"Platformer"; EnsureFolders(a); EnsureFolders(b);
        AssetLibrary lib(a/"Assets"/"Imported");
        Registry scene;
        Entity empty=scene.CreateEmpty("Chess logic",{40,50});
        scene.scripts[empty]={"Rules.lua",true};
        auto player=scene.Create("Player",{10,0},{10,10},WHITE);
        scene.bodies[player]={BodyType::Dynamic};scene.colliders[player]={};scene.controllers[player]={};
        scene.sprites[player].layer=10;scene.sprites[player].visualScale=1.4f;scene.sprites[player].rotation=20;
        auto ground=scene.CreateEmpty("Ground",{0,100});scene.transforms[ground].size={300,20};scene.colliders[ground]={};
        for(int i=0;i<120;i++) UpdatePhysics(scene,1.0f/60.0f,{});
        Check(scene.bodies[player].grounded,"Collider-only ground must stop a falling body");
        Check(std::abs(scene.transforms[player].position.y-90)<0.01f,"Ground contact Y incorrect");
        auto dup=scene.Duplicate(empty);Check(!scene.sprites.count(dup)&&scene.scripts.count(dup),"Transform-only duplicate lost optional component rules");
        scene.Destroy(dup);Check(!scene.Exists(dup)&&!scene.scripts.count(dup),"Destroy leaked script component");
        Color bg{30,40,50,255};
        SaveScene(a,"Main",scene,lib,bg); SaveProject(a,"Chess","Main");
        Check(LastScene(a)=="Main","Project manifest failed");
        Registry loaded; Color actual{}; LoadScene(a,"Main",lib,loaded,actual);
        Check(Serialize(loaded,lib,actual)==Serialize(scene,lib,bg),"Scene round-trip changed persistent properties");
        Check(!loaded.sprites.count(empty)&&loaded.scripts.at(empty).file=="Rules.lua","Optional script-only entity not restored");
        auto oldCount=loaded.names.size();
        auto invalid=Serialize(loaded,lib,actual);invalid["entities"][0]["size"]=Json::array({-1,2});
        bool rejected=false;try{Deserialize(invalid,lib,loaded,actual);}catch(...){rejected=true;}
        Check(rejected&&loaded.names.size()==oldCount,"Invalid scene must not replace existing scene");
        auto newEntity=loaded.CreateEmpty("Next",{0,0});Check(newEntity>ground,"Next entity ID was not restored");
        SaveScene(a,"Main",loaded,lib,bg);Check(fs::exists(a/"Scenes"/"Main.json.bak"),"Previous scene backup missing");
        Registry blank;AssetLibrary other(b/"Assets"/"Imported");SaveScene(b,"Main",blank,other,bg);
        Registry second;LoadScene(b,"Main",other,second,actual);Check(second.names.empty(),"Independent project not blank");
        Check(!ValidName("../bad")&&!ValidName("CON")&&ValidName("Stickman Fighter"),"Project name validation failed");
        // Native endless mode: deterministic generation, collision, score, cleanup and save/load.
        Registry endlessScene;
        auto runner=endlessScene.Create("Runner",{20,350},{36,48},WHITE);
        endlessScene.bodies[runner]={BodyType::Dynamic};endlessScene.colliders[runner]={};
        endlessScene.scripts[runner]={"Old.lua",true};
        auto start=endlessScene.CreateEmpty("Generator",{100,400});
        auto& gen=endlessScene.generators[start];gen.player=runner;gen.coinChance=1;
        auto sky=endlessScene.Create("Sky",{0,0},{960,540},WHITE);
        endlessScene.sprites[sky].repeatX=true;endlessScene.sprites[sky].parallax=.5f;
        endlessScene.transforms[runner].rotation=30;endlessScene.colliders[runner].rotateWithEntity=true;
        Registry roundtrip;Deserialize(Serialize(endlessScene,lib,bg),lib,roundtrip,actual);
        Check(roundtrip.generators.at(start).player==runner && roundtrip.sprites.at(sky).repeatX && roundtrip.transforms.at(runner).rotation==30 && roundtrip.colliders.at(runner).rotateWithEntity,"Native component JSON round trip");
        for(auto mode:{PlatformGeneration::Ground,PlatformGeneration::Floating,PlatformGeneration::Both}){
            Registry runtimeScene=endlessScene;runtimeScene.generators[start].mode=mode;
            EndlessRuntime endless;std::string status;
            Check(endless.Start(runtimeScene,960,540,status),"Endless start failed");
            Check(!runtimeScene.scripts.count(runner)&&runtimeScene.controllers.count(runner),"Native player control missing");
            Check(endlessScene.scripts.count(runner),"Edit scene changed during Play");
            Entity coin=0;for(const auto& [id,name]:runtimeScene.names)if(name=="Generated coin"){coin=id;break;}
            Check(coin!=0,"No generated coin");
            runtimeScene.transforms[runner].position=runtimeScene.transforms.at(coin).position;
            endless.AfterPhysics(runtimeScene);Check(endless.score>=1&&!runtimeScene.Exists(coin),"Native coin pickup failed");
            auto score=endless.score;endless.AfterPhysics(runtimeScene);Check(endless.score==score,"Coin counted twice");
            for(int n=1;n<=100;++n){runtimeScene.transforms[runner].position.x=n*200.f;endless.Generate(runtimeScene);}
            Check(runtimeScene.names.size()<100,"Endless streaming leaked entities");
            runtimeScene.transforms[runner].position.y=800;endless.AfterPhysics(runtimeScene);Check(endless.dead,"Fall did not end game");
            runtimeScene=endlessScene;Check(endless.Start(runtimeScene,960,540,status)&&endless.score==0&&!endless.dead,"Restart failed");
        }
        Registry rotated;auto mover=rotated.Create("Mover",{45,0},{10,10},WHITE);
        rotated.bodies[mover]={BodyType::Dynamic};rotated.colliders[mover]={};
        auto slope=rotated.Create("Slope",{0,100},{100,20},WHITE);
        rotated.colliders[slope]={false,true};rotated.transforms[slope].rotation=30;
        for(int n=0;n<120;++n)UpdatePhysics(rotated,1.f/60,{});
        Check(rotated.bodies[mover].grounded && rotated.transforms[mover].position.y<100,"Rotated solid failed to stop falling body");
        Check(CollidersOverlap(rotated,mover,slope,.01f),"Rotated contact not detected");
        rotated.colliders[slope].rotateWithEntity=false;
        Check(ColliderAngle(rotated,slope)==0,"Visual-only rotation did not preserve axis-aligned collider");
        fs::remove_all(base);std::cout<<"Nova2D v0.3 core tests passed\n";return 0;
    }catch(const std::exception& ex){std::cerr<<ex.what()<<"\n";return 1;}
}
