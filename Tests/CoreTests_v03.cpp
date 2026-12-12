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
        struct Cleanup { fs::path root; ~Cleanup(){std::error_code ec;fs::remove_all(root,ec);} } cleanup{base};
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
        std::cout<<"Nova2D core tests passed\n";return 0;
    }catch(const std::exception& ex){std::cerr<<ex.what()<<"\n";return 1;}
}
