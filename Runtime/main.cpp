#include "Engine/Game.hpp"
#include "Engine/Scene/Export.hpp"
#include <iostream>

using namespace Nova;
int main(int argc,char** argv) try {
    fs::path project=fs::absolute(fs::u8path(argv[0])).parent_path()/"Game";
    int ticks=-1;
    bool smoke=false,build=false;
    fs::path replay;
    for(int i=1;i<argc;++i) {
        std::string arg=argv[i];
        if(arg=="--headless" && i+1<argc) {
            size_t used=0;
            std::string value=argv[++i];
            ticks=std::stoi(value,&used);
            if(used!=value.size() || ticks<0) throw std::runtime_error("Expected a nonnegative tick count.");
        }
        else if(arg=="--smoke-test") smoke=true;
        else if(arg=="--export") build=true;
        else if(arg=="--replay" && i+1<argc) replay=fs::u8path(argv[++i]);
        else if(arg.rfind("--",0)==0) throw std::runtime_error("Usage: Nova2D_Runtime [project] [--headless ticks] [--replay file] [--export]");
        else project=fs::u8path(arg);
    }
    if(build) {
        auto player=fs::absolute(fs::u8path(argv[0]));
#ifdef _WIN32
        if(!player.has_extension()) player+=".exe";
#endif
        std::cout<<ExportGame(project,player).u8string()<<'\n';
        return 0;
    }
    std::vector<GameInput> inputs;
    if(!replay.empty()) {
        auto data=ReadJson(replay);
        if(!data.is_array()) throw std::runtime_error("Expected a replay array.");
        for(const auto& row:data) inputs.push_back({Number(row.at("direction"),-1,1),row.at("jump").get<bool>()});
        if(ticks<0) ticks=static_cast<int>(inputs.size());
    }
    auto name=LastScene(project);
    Registry scene;
    Color bg{};
    struct Window { ~Window(){ if(IsWindowReady()) CloseWindow(); } } window;
    AssetLibrary assets(project/"Assets"/"Imported");
    LoadScene(project,name,assets,scene,bg);
    Scripts scripts;
    if(ticks>=0) {
        scripts.Start(scene,project);
        for(int i=0;i<ticks;++i) Tick(scene,assets,scripts,static_cast<size_t>(i)<inputs.size()?inputs[i]:GameInput{});
        if(!scripts.error.empty()) throw std::runtime_error(scripts.error);
        std::cout<<Serialize(scene,assets,bg).dump()<<'\n';
        return 0;
    }
    if(smoke) SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(WORLD_WIDTH,WORLD_HEIGHT,project.filename().u8string().c_str());
    if(!IsWindowReady()) throw std::runtime_error("Window initialization failed.");
    scripts.Start(scene,project);
    SetTargetFPS(60);
    std::string status;
    assets.Scan(status);
    float accumulator=0;
    bool jump=false;
    int frames=0;
    while(!WindowShouldClose() && (!smoke || ++frames<=30)) {
        auto input=PollInput();
        jump |= input.jump || (smoke && frames==15);
        accumulator+=std::min(GetFrameTime(),0.1f);
        while(accumulator>=FixedStep) {
            Tick(scene,assets,scripts,{input.direction,jump});
            jump=false;
            accumulator-=FixedStep;
        }
        BeginDrawing();
        auto camera=GameCamera(scene);
        BeginMode2D(camera);
        RenderScene(scene,assets,bg,false,false,0,camera);
        EndMode2D();
        if(!scripts.error.empty()) DrawText(scripts.error.c_str(),10,10,18,RED);
        EndDrawing();
    }
    if(smoke && !scripts.error.empty()) throw std::runtime_error(scripts.error);
    return 0;
} catch(const std::exception& ex) {
    std::cerr<<ex.what()<<'\n';
    return 1;
}
