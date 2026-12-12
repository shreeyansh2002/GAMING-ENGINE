#include "Engine/Game.hpp"
#include "Engine/Scene/Export.hpp"
#include "Editor/Modules/History.hpp"
#include <iostream>

using namespace Nova;
static void Check(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(message);
}
template<class F> static void Reject(F f) {
    try { f(); } catch(const std::exception&) { return; }
    throw std::runtime_error("Expected failure");
}
static void Physics() {
    Registry scene;
    auto actor=scene.Create("actor",{20,90.1f},{10,10},WHITE);
    auto floor=scene.Create("floor",{0,100},{200,10},WHITE);
    auto wall=scene.Create("wall",{50,0},{1,100},WHITE);
    for(auto id:{actor,floor,wall}) scene.colliders[id]={};
    auto& body=scene.bodies[actor];
    body.type=BodyType::Dynamic;
    auto& pos=scene.transforms[actor].position;
    UpdatePhysics(scene,FixedStep,{});
    Check(pos.y==90 && body.grounded,"initial penetration");
    body.velocity.x=4000;
    UpdatePhysics(scene,FixedStep,{});
    Check(pos.x==40 && body.velocity.x==0,"horizontal sweep");
    scene.controllers[actor]={};
    body.velocity.x=-30;
    UpdatePhysics(scene,FixedStep,{});
    Check(pos.x<40 && body.velocity.x==-30,"controller erased impulse");
    UpdatePhysics(scene,FixedStep,{0,true});
    Check(pos.y<90 && !body.grounded,"jump");
    scene.transforms[wall]={{0,0},{100,100}};
    scene.colliders[wall].trigger=true;
    UpdatePhysics(scene,FixedStep,{});
    Check(scene.contacts.count({wall,actor})==1,"trigger contact");
    scene.Destroy(wall);
    scene.Destroy(floor);
    scene.controllers.clear();
    auto lower=scene.Create("lower",{0,100},{100,10},WHITE);
    scene.colliders[lower]={};
    scene.bodies[lower]={BodyType::Dynamic,{},0};
    pos={10,80};body.velocity={0,1500};
    UpdatePhysics(scene,FixedStep,{});
    Check(pos.y==90 && body.grounded,"dynamic collision");
}
static void Editing(AssetLibrary& assets) {
    Registry scene;
    auto id=scene.Create("sprite",{0,0},{100,10},WHITE);
    Reject([&]{scene.Restore(0,"",{},{},WHITE);});
    Reject([&]{scene.Restore(UINT32_MAX,"",{},{},WHITE);});
    Reject([&]{scene.Restore(id,"",{},{},WHITE);});
    auto& sprite=scene.sprites[id];
    sprite.rotation=90;
    Check(HitSprite(scene,assets,{50,40},true)==id && !HitSprite(scene,assets,{2,2},true),"rotated picking");
    auto copy=scene.Duplicate(id);
    Check(scene.DrawOrder().back()==copy,"tie order");
    sprite.layer=1;
    Check(scene.DrawOrder().back()==id,"layer cache stale");
    sprite.frames=sprite.columns=2;sprite.loop=false;sprite.fps=49;
    UpdateAnimations(scene,assets,1,false);
    Check(sprite.elapsed*sprite.fps>=1,"last frame stalled");
    Editor::History history;
    Color bg=BLACK;
    history.Reset(scene,bg);
    sprite.elapsed=0;
    history.Capture(scene,bg,false);
    Check(!history.Dirty(),"preview dirtied scene");
    for(int i=1;i<=10;i++) {
        scene.transforms[id].position.x=static_cast<float>(i);
        history.Capture(scene,bg,true);
    }
    history.Capture(scene,bg,false);
    Check(history.Dirty(),"edit not tracked");
    history.Move(-1,scene,bg);
    Check(scene.transforms[id].position.x==0 && !history.Dirty(),"drag undo");
    history.Move(1,scene,bg);
    Check(scene.transforms[id].position.x==10 && history.Dirty(),"redo");
    history.MarkSaved();
    history.Move(-1,scene,bg);
    scene.Destroy(copy);
    history.Capture(scene,bg,false);
    Check(history.Dirty() && !history.CanRedo(),"branch after undo");
}
static void Persistence(const fs::path& dir,AssetLibrary& assets,const fs::path& player) {
    Registry scene;
    auto id=scene.Create("sprite",{1,2},{10,15},WHITE);
    scene.cameraTarget=id;
    scene.colliders[id].trigger=true;
    auto& sprite=scene.sprites[id];
    sprite.asset=assets.Reference("lost.png");
    sprite.sequence={assets.Reference("second.PNG")};
    Color bg=WHITE;
    SaveProject(dir,"Test","Main");
    SaveScene(dir,"Main",scene,assets,bg);
    AssetLibrary fresh(dir/"Assets"/"Imported");
    Registry loaded;
    LoadScene(dir,"Main",fresh,loaded,bg);
    Check(Serialize(loaded,fresh,bg)==Serialize(scene,assets,bg),"missing reference lost");
    Check(loaded.cameraTarget==id && loaded.colliders.at(id).trigger,"new fields lost");
    Reject([&]{ExportGame(dir,player);});
    auto path=ScenePath(dir,"Main");
    auto original=ReadJson(path);
    fs::create_directory(path.string()+".bak");
    Reject([&]{WriteJson(path,Json::object());});
    Check(ReadJson(path)==original,"failed save damaged primary");
    fs::remove(path.string()+".bak");
    sprite.asset=0;sprite.sequence.clear();
    SaveScene(dir,"Main",scene,assets,bg);
    Check(ReadJson(path.string()+".bak")==original,"backup damaged");
    std::ofstream(dir/"Audio"/"lift.wav")<<"test";
    auto build=ExportGame(dir,player);
    Check(fs::file_size(build/"Nova2D-Notices.txt")>1000,"missing player notices");
    Check(fs::is_regular_file(build/"Game"/"Audio"/"lift.wav"),"sound missing from export");
    Check(fs::exists(build/player.filename()) && LastScene(build/"Game")=="Main","incomplete export");
    Check(!fs::exists(build/"Game"/"Scenes"/"Main.json.bak"),"export copied backups");
    std::ofstream(dir/"deep.json")<<std::string(1000,'[')<<std::string(1000,']');
    Reject([&]{ReadJson(dir/"deep.json");});
    Check(ValidScript("PLAYER.LUA")&&!ValidScript("../test.lua"),"script path");
    Reject([&]{fresh.Reference("../bad.png");});
    fs::rename(path,dir/"Scenes"/"Main.JSON");
    LoadScene(dir,"Main",fresh,loaded,bg);
}
static void Scripting(const fs::path& dir,AssetLibrary& library) {
    Registry scene;
    auto id=scene.CreateEmpty("script",{0,0});
    scene.scripts[id]={"Test.lua",true};
    Scripts scripts;
    auto file=dir/"Scripts"/"Test.lua";
    std::ofstream(file)<<"assert(not io and not os and not package and not load)\n"
                         "function on_start() x=5 play_sound(\"jump.wav\",0.5) end\nfunction on_update(dt) x=x+direction*60*dt end";
    scripts.Start(scene,dir);
    Tick(scene,library,scripts,{1,false});
    Tick(scene,library,scripts,{1,false});
    Check(scripts.error.empty() && scene.transforms[id].position.x==7,"script lifecycle");
    for(auto code:{"bad syntax !","while true do end","function on_update() x=0/0 end",
                   "function on_update() local t={} for i=1,500000 do t[i]=i end end"}) {
        std::ofstream(file)<<code;
        scripts.Start(scene,dir);
        Tick(scene,library,scripts,{});
        Check(!scripts.error.empty() && scene.transforms[id].position.x==7,"script isolation");
    }
}
static void Graphics(const fs::path& dir) {
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(128,128,"Nova graphics tests");
    Check(IsWindowReady(),"window unavailable");
    struct Guard { ~Guard(){ CloseWindow(); } } window;
    auto folder=dir/"Assets"/"Imported";
    auto path=dir/fs::u8path(u8"sprite-\u03a9.PNG");
    AssetLibrary assets(folder);
    std::string status;
    auto png=[](const fs::path& file,int width) {
        auto image=GenImageColor(width,16,RED);
        int size=0;
        auto bytes=ExportImageToMemory(image,".png",&size);
        UnloadImage(image);
        Check(bytes && size>0,"cannot encode test PNG");
        std::ofstream(file,std::ios::binary).write(reinterpret_cast<char*>(bytes),size);
        MemFree(bytes);
    };
    png(path,16);
    auto id=assets.Import(path,status);
    Check(id && assets.Get(id) && assets.Get(id)->texture.width==16,"Unicode PNG import");
    auto imported=assets.Get(id)->path;
    auto modified=fs::last_write_time(imported);
    png(imported,32);
    fs::last_write_time(imported,modified+std::chrono::seconds(5));
    assets.Scan(status);
    Check(assets.Get(id) && assets.Get(id)->texture.width==32,"texture reload");
    fs::remove(imported);
    assets.Scan(status);
    Check(!assets.Get(id) && AssetName(assets,id)==path.filename().u8string(),"deleted texture retained");
    Check(assets.Import(path,status)==id && assets.Get(id),"restored texture changed ID");
    SpriteRenderer sprite;
    sprite.asset=id;
    sprite.sequence={id,assets.Reference("missing.png")};
    sprite.useSequence=true;sprite.fps=49;sprite.elapsed=1.f/49;
    Check(!CurrentFrame(sprite,assets).image,"missing final frame fell back to other texture");
}
int main(int argc,char** argv) try {
    Check(argc==3,"test mode and runtime path required");
    auto dir=fs::temp_directory_path()/("NovaRegression-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Check(fs::create_directory(dir),"test folder");
    struct Cleanup { fs::path dir; ~Cleanup(){std::error_code ec;fs::remove_all(dir,ec);} } cleanup{dir};
    EnsureFolders(dir);
    AssetLibrary library(dir/"Assets"/"Imported");
    std::string mode=argv[1];
    if(mode=="graphics") Graphics(dir);
    else if(mode=="physics") Physics();
    else if(mode=="editing") Editing(library);
    else if(mode=="persistence") Persistence(dir,library,fs::u8path(argv[2]));
    else if(mode=="scripting") Scripting(dir,library);
    else throw std::runtime_error("unknown test");
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
