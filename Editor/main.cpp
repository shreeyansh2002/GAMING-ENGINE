#include "raylib.h"
#include "Editor/Modules/History.hpp"
#include "Engine/Scene/Export.hpp"
#include "imgui.h"
#include "rlImGui.h"
#include "Editor/Modules/PluginManager.hpp"
#include "Editor/Modules/AssetContextMenu.hpp"
#include "Engine/ECS/Registry.hpp"
#include "Engine/Game.hpp"
#include "Engine/Resources/AssetLibrary.hpp"
#include "Engine/Scene/Project.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace Nova;
static Entity AddPlatform(Registry& scene, const char* name, Vector2 pos, Vector2 size) {
    Entity id = scene.Create(name, pos, size, Color{85, 145, 100, 255});
    scene.bodies[id] = {BodyType::Static};
    scene.colliders[id] = {};
    scene.sprites[id].preserveAspect = false;
    return id;
}
static Entity AddCharacter(Registry& scene, bool bird, Vector2 pos) {
    Entity id = scene.Create(bird ? "Bird" : "Player", pos, bird ? Vector2{48, 36} : Vector2{36, 48}, bird ? GOLD : SKYBLUE);
    scene.bodies[id] = {BodyType::Dynamic};
    scene.colliders[id] = {};
    scene.controllers[id] = {};
    if (bird) {
        scene.controllers[id].mode = ControlMode::Flappy;
        scene.controllers[id].jump = 350;
        scene.bodies[id].gravity = 700;
    }
    scene.sprites[id].layer = 10;
    scene.sprites[id].flipWithDirection = !bird;
    scene.sprites[id].tiltWithFlight = bird;
    return id;
}
static Entity MakeDemo(Registry& scene, bool bird) {
    scene = Registry{};
    Entity player = AddCharacter(scene, bird, bird ? Vector2{140, 180} : Vector2{100, 400});
    AddPlatform(scene, "Ground", {0, 480}, {960, 60});
    if (bird) {
        AddPlatform(scene, "Pipe top", {460, 0}, {65, 170});
        AddPlatform(scene, "Pipe bottom", {460, 330}, {65, 150});
    } else {
        AddPlatform(scene, "Platform A", {250, 380}, {220, 25});
        AddPlatform(scene, "Platform B", {550, 290}, {200, 25});
    }
    return player;
}
static void FitFrame(Registry& scene, Entity id, const AssetLibrary& library, bool limit) {
    auto& s=scene.sprites.at(id);
    auto f=CurrentFrame(s,library);
    if (!f.image) return;
    float w=f.source.width,h=f.source.height;
    float scale=limit?std::min(1.0f,160.0f/std::max(w,h)):1.0f;
    scene.transforms.at(id).size={std::max(1.0f,w*scale),std::max(1.0f,h*scale)};
}
static void AssignAsset(Registry& scene, Entity id, int asset, const AssetLibrary& library, bool fit) {
    if (!scene.Exists(id) || (asset && !library.Get(asset))) return;
    auto& s=scene.sprites[id];
    s.asset=asset; s.columns=s.rows=s.frames=1; s.firstFrame=0;
    s.elapsed=0; s.sequence.clear(); s.useSequence=false;
    if (asset) s.tint=WHITE;
    // Never change a pre-existing entity's transform or physics on assignment.
    if (fit) FitFrame(scene,id,library,true);
}
static void AddSequenceFrame(Registry& scene,Entity id,int asset,const AssetLibrary& library) {
    if (!scene.Exists(id) || !library.Get(asset)) return;
    auto& s=scene.sprites[id];
    if (!s.asset) s.asset=asset;
    if(s.sequence.size()>=16384) return;
    s.useSequence=true; s.sequence.push_back(asset); s.elapsed=0; s.tint=WHITE;
}
static Entity CreateSprite(Registry& scene, int asset, Vector2 pos, const AssetLibrary& library) {
    const auto* a=library.Get(asset);
    if (!a || scene.names.size()>=20000) return 0;
    Entity id=scene.Create(a->path.stem().u8string(),pos,{64,64},WHITE);
    AssignAsset(scene,id,asset,library,true);
    return id;
}
static Entity DropSprite(Registry& scene,int asset,Vector2 p,const AssetLibrary& library,bool forceNew,std::string& status) {
    if (!library.Get(asset)) return 0;
    Entity target=forceNew?0:HitSprite(scene,library,p,false);
    if (target) {
        AssignAsset(scene,target,asset,library,false);
        status="Texture attached to "+scene.names.at(target)+" (body and movement preserved).";
        return target;
    }
    target=CreateSprite(scene,asset,p,library);
    if (target) status="Created sprite: "+scene.names.at(target);
    return target;
}
struct ViewRect {
    ImVec2 min{0, 0}, max{0, 0};
    bool Valid() const { return max.x > min.x && max.y > min.y; }
    bool Contains(ImVec2 p) const { return Valid() && p.x >= min.x && p.x < max.x && p.y >= min.y && p.y < max.y; }
    Vector2 World(ImVec2 p) const {
        return {(p.x-min.x)*WORLD_WIDTH/(max.x-min.x), (p.y-min.y)*WORLD_HEIGHT/(max.y-min.y)};
    }
};
static int AssetPayload() {
    int id = 0;
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("NOVA_PNG")) {
            if (p->DataSize == static_cast<int>(sizeof(id))) std::memcpy(&id, p->Data, sizeof(id));
        }
        ImGui::EndDragDropTarget();
    }
    return id;
}
static void EditColor(const char* label, Color& tint) {
    float c[4] = {tint.r/255.0f, tint.g/255.0f, tint.b/255.0f, tint.a/255.0f};
    if (ImGui::ColorEdit4(label, c)) {
        auto byte = [](float v){return static_cast<unsigned char>(std::clamp(v, 0.0f, 1.0f)*255);};
        tint = {byte(c[0]), byte(c[1]), byte(c[2]), byte(c[3])};
    }
}
static void DrawInspector(Registry& scene, Entity selected, const AssetLibrary& library, Color& background, bool playing, int chosenAsset, std::string& status, const fs::path& projectRoot) {
    ImGui::TextUnformatted("INSPECTOR"); ImGui::Separator();
    ImGui::BeginDisabled(playing);
    if (scene.Exists(selected)) {
        ImGui::PushID(static_cast<int>(selected));
        char name[4097];
        std::snprintf(name, sizeof(name), "%s", scene.names.at(selected).c_str());
        if (ImGui::InputText("Name", name, sizeof(name))) scene.names[selected] = name;
        bool follow=scene.cameraTarget==selected;
        if(ImGui::Checkbox("Follow with game camera",&follow)) scene.cameraTarget=follow?selected:0;
        auto& t = scene.transforms.at(selected);
        if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::DragFloat("Position X", &t.position.x, 1);
            ImGui::DragFloat("Position Y", &t.position.y, 1);
            ImGui::DragFloat("Width", &t.size.x, 1, 1, 10000);
            ImGui::DragFloat("Height", &t.size.y, 1, 1, 10000);
            t.size.x = std::clamp(t.size.x, 1.0f, 10000.0f);
            t.size.y = std::clamp(t.size.y, 1.0f, 10000.0f);
        }
        // Components are opt-in. A blank object needs only a Transform.
        if (ImGui::BeginCombo("Add component", "Choose component...")) {
            if (!scene.sprites.count(selected) && ImGui::Selectable("Sprite Renderer")) scene.sprites[selected].tint=WHITE;
            if (!scene.bodies.count(selected) && ImGui::Selectable("Rigidbody 2D")) scene.bodies[selected]={BodyType::Dynamic};
            if (!scene.colliders.count(selected) && ImGui::Selectable("Box Collider 2D")) scene.colliders[selected]={};
            if (!scene.controllers.count(selected) && ImGui::Selectable("Optional motion preset")) {
                scene.controllers[selected]={}; scene.bodies[selected].type=BodyType::Dynamic;
            }
            if (!scene.scripts.count(selected) && ImGui::Selectable("Script attachment")) scene.scripts[selected]={};
            ImGui::EndCombo();
        }
        if (scene.sprites.count(selected)) {
        auto& s = scene.sprites.at(selected);
        if (ImGui::CollapsingHeader("Sprite Renderer", ImGuiTreeNodeFlags_DefaultOpen)) {
            const auto* asset = library.Get(s.asset);
            if (ImGui::BeginCombo("Texture", asset ? asset->name.c_str() : "None")) {
                if (ImGui::Selectable("None", s.asset == 0)) AssignAsset(scene, selected, 0, library, false);
                for (const auto& [id, item] : library.All()) {
                    ImGui::PushID(id);
                    if (ImGui::Selectable(item.name.c_str(), s.asset == id)) AssignAsset(scene, selected, id, library, false);
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            ImGui::Button("Drop PNG here to attach", ImVec2(-1, 28));
            if (!playing) if (int id=AssetPayload()) { AssignAsset(scene,selected,id,library,false); status="Texture attached to "+scene.names.at(selected); }
            ImGui::BeginDisabled(!library.Get(chosenAsset));
            if (ImGui::Button("Attach selected asset",{-1,25})) { AssignAsset(scene,selected,chosenAsset,library,false); status="Texture attached to "+scene.names.at(selected); }
            ImGui::EndDisabled();
            if (const auto* preview = library.Get(s.asset)) {
                float scale = std::min(112.0f/preview->texture.width, 72.0f/preview->texture.height);
                rlImGuiImageSizeV(&preview->texture, {std::max(1.0f, preview->texture.width*scale), std::max(1.0f, preview->texture.height*scale)});
                ImGui::SameLine(); ImGui::Text("%d x %d", preview->texture.width, preview->texture.height);
            }
            ImGui::Checkbox("Keep aspect ratio", &s.preserveAspect);
            ImGui::DragFloat("Visual scale", &s.visualScale, 0.02f, 0.05f, 20);
            ImGui::DragFloat("Sprite offset X", &s.visualOffset.x, 1);
            ImGui::DragFloat("Sprite offset Y", &s.visualOffset.y, 1);
            ImGui::DragFloat("Sprite rotation", &s.rotation, 1, -360, 360);
            s.visualScale=std::clamp(s.visualScale,0.05f,20.0f);
            ImGui::TextWrapped("Gold: collider bounds. Grey: transform bounds without collider. Blue: visual bounds.");
            if (ImGui::Button("Reset visual alignment")) { s.visualScale=1; s.visualOffset={0,0}; s.rotation=0; }
            EditColor("Tint", s.tint);
            ImGui::DragInt("Layer", &s.layer, 1, -1000, 1000);
            ImGui::TextDisabled("Lower layers are behind.");
        }
        if (ImGui::CollapsingHeader("Sprite Animation", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* sources[]={"Sprite sheet","PNG frame sequence"};
            int sourceMode=s.useSequence?1:0;
            if (ImGui::Combo("Frame source",&sourceMode,sources,2)) { s.useSequence=sourceMode==1; s.elapsed=0; }
            if (s.useSequence) {
                ImGui::TextWrapped("Drop PNG frames here or select an asset below and add it. Order is playback order.");
                ImGui::Button("Drop animation frame",{-1,32});
                if (!playing) if (int id=AssetPayload()) AddSequenceFrame(scene,selected,id,library);
                ImGui::BeginDisabled(!library.Get(chosenAsset));
                if (ImGui::Button("Add selected asset as frame",{-1,24})) AddSequenceFrame(scene,selected,chosenAsset,library);
                ImGui::EndDisabled();
                if (ImGui::BeginCombo("Add frame by name","Choose PNG...")) {
                    for (const auto& [id,a]:library.All()) { ImGui::PushID(id); if (ImGui::Selectable(a.name.c_str())) AddSequenceFrame(scene,selected,id,library); ImGui::PopID(); }
                    ImGui::EndCombo();
                }
                int remove=-1, move=-1, direction=0;
                for (int i=0;i<static_cast<int>(s.sequence.size());++i) {
                    ImGui::PushID(i);
                    const auto* a=library.Get(s.sequence[i]);
                    ImGui::Text("%d. %.22s",i+1,a?a->name.c_str():"Missing asset");
                    if (ImGui::Button("Up") && i>0) {move=i;direction=-1;} ImGui::SameLine();
                    if (ImGui::Button("Down") && i+1<static_cast<int>(s.sequence.size())) {move=i;direction=1;} ImGui::SameLine();
                    if (ImGui::Button("Remove")) remove=i;
                    ImGui::PopID();
                }
                if (remove>=0) { s.sequence.erase(s.sequence.begin()+remove); s.elapsed=0; }
                else if (move>=0) { std::swap(s.sequence[move],s.sequence[move+direction]); s.elapsed=0; }
                if (ImGui::Button("Clear frames")) {s.sequence.clear();s.elapsed=0;}
            } else if (const auto* a=library.Get(s.asset)) {
                bool changed=ImGui::DragInt("Columns",&s.columns,1,1,std::min(128,a->texture.width));
                changed|=ImGui::DragInt("Rows",&s.rows,1,1,std::min(128,a->texture.height));
                NormalizeSprite(s,a);
                changed|=ImGui::DragInt("First cell (0-based)",&s.firstFrame,1,0,s.columns*s.rows-1);
                NormalizeSprite(s,a);
                if (ImGui::Button("Use all remaining cells")) {s.frames=s.columns*s.rows-s.firstFrame;changed=true;}
                changed|=ImGui::DragInt("Frame count",&s.frames,1,1,s.columns*s.rows-s.firstFrame);
                NormalizeSprite(s,a);
                if (changed) s.elapsed=0;
                if (a->texture.width%s.columns || a->texture.height%s.rows) ImGui::TextWrapped("Use an evenly divided sheet without padding.");
            } else ImGui::TextWrapped("Attach a PNG or sprite sheet first.");
            if (ImGui::DragFloat("Animation FPS",&s.fps,0.25f,1,60)) s.elapsed=0;
            s.fps=std::clamp(s.fps,1.0f,60.0f);
            ImGui::Checkbox("Loop",&s.loop);
            const char* modes[]={"Always","Moving","Airborne"};
            int mode=static_cast<int>(s.animation);
            if (ImGui::Combo("Animate when",&mode,modes,3)) {s.animation=static_cast<AnimationMode>(mode);s.elapsed=0;}
            ImGui::Checkbox("Flip with direction",&s.flipWithDirection);
            ImGui::Checkbox("Tilt while flying",&s.tiltWithFlight);
            ImGui::Text("Frame %d / %d",std::clamp(static_cast<int>(s.elapsed*s.fps+0.0001f)+1,1,FrameCount(s)),FrameCount(s));
            auto current=CurrentFrame(s,library);
            if (current.image) {
                float fit=std::min(120.0f/current.source.width,80.0f/current.source.height);
                rlImGuiImageRect(&current.image->texture,std::max(1,static_cast<int>(current.source.width*fit)),std::max(1,static_cast<int>(current.source.height*fit)),current.source);
                ImGui::SameLine(); ImGui::TextDisabled("Live frame");
            }
            if (ImGui::Button("Restart animation")) s.elapsed=0;
            if (ImGui::Button("Resize BODY to frame (optional)",{-1,0})) FitFrame(scene,selected,library,false);
        }
        if (ImGui::Button("Remove Sprite Renderer",{-1,0})) scene.sprites.erase(selected);
        }
        if (scene.colliders.count(selected)) {
            if(ImGui::CollapsingHeader("Box Collider 2D",ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::Checkbox("Trigger (no collision)",&scene.colliders.at(selected).trigger);
                ImGui::TextWrapped("Uses Transform width and height. Collider without a body acts as a static obstacle.");
                if(ImGui::Button("Remove Box Collider",{-1,0})) scene.colliders.erase(selected);
            }
        }
        if (scene.scripts.count(selected)) {
            if(ImGui::CollapsingHeader("Script attachment",ImGuiTreeNodeFlags_DefaultOpen)) {
                auto& script=scene.scripts.at(selected);
                char file[128]; std::snprintf(file,sizeof(file),"%s",script.file.c_str());
                if(ImGui::InputText("Lua filename",file,sizeof(file))) script.file=file;
                ImGui::Checkbox("Enabled",&script.enabled);
                ImGui::TextWrapped("Scripts reload on Play. on_update(dt) can edit x, y, vx and vy.");
                if(ImGui::Button("Create starter Lua file",{-1,0})) {
                    try {
                        if(script.file.empty()) script.file="Behaviour_"+std::to_string(selected)+".lua";
                        if(!ValidScript(script.file)) throw std::runtime_error("Enter a simple .lua filename.");
                        auto path=projectRoot/"Scripts"/fs::u8path(script.file);
                        if(fs::is_symlink(path.parent_path()) || fs::is_symlink(path)) throw std::runtime_error("Linked script path.");
                        if(fs::exists(path)) status="Script already exists: "+path.u8string();
                        else { std::ofstream out(path); out<<"-- Nova2D fixed-step script\nfunction on_start()\nend\n\nfunction on_update(dt)\nend\n"; out.close(); if(!out) throw std::runtime_error("Cannot create script."); status="Created "+path.u8string(); }
                    } catch(const std::exception& ex) {status=ex.what();}
                }
                if(ImGui::Button("Remove Script attachment",{-1,0})) scene.scripts.erase(selected);
            }
        }
        if (ImGui::CollapsingHeader("Physics and Movement", ImGuiTreeNodeFlags_DefaultOpen)) {
            int quickMotion=0;
            if (scene.controllers.count(selected)) quickMotion=scene.controllers.at(selected).mode==ControlMode::Platformer?1:2;
            const char* quickModes[]={"No controller","Platformer movement","Flappy bird movement"};
            if (ImGui::Combo("Motion preset",&quickMotion,quickModes,3)) {
                if (quickMotion==0) scene.controllers.erase(selected);
                else {
                    auto& body=scene.bodies[selected]; body.type=BodyType::Dynamic;
                    auto& c=scene.controllers[selected];
                    c.mode=quickMotion==1?ControlMode::Platformer:ControlMode::Flappy;
                    c.jump=quickMotion==1?540.0f:350.0f;
                    body.gravity=quickMotion==1?980.0f:700.0f;
                    if(scene.sprites.count(selected)) {
                        auto& s=scene.sprites.at(selected);
                        s.tiltWithFlight=quickMotion==2; s.flipWithDirection=quickMotion==1;
                        s.layer=std::max(s.layer,10);
                    }
                }
            }
            int type = 0;
            if (scene.bodies.count(selected)) type = scene.bodies.at(selected).type == BodyType::Static ? 1 : 2;
            const char* types[] = {"None", "Static", "Dynamic"};
            if (ImGui::Combo("Body type", &type, types, 3)) {
                if (type == 0) { scene.bodies.erase(selected); scene.controllers.erase(selected); }
                else { scene.bodies[selected] = {type == 1 ? BodyType::Static : BodyType::Dynamic}; if (type != 2) scene.controllers.erase(selected); }
            }
            if (type == 2) {
                auto& body = scene.bodies.at(selected);
                ImGui::DragFloat("Gravity", &body.gravity, 10, -5000, 5000);
                ImGui::DragFloat("Initial velocity X", &body.velocity.x, 1, -5000, 5000);
                ImGui::DragFloat("Initial velocity Y", &body.velocity.y, 1, -5000, 5000);
                body.gravity = std::clamp(body.gravity, -5000.0f, 5000.0f);
                int movement = 0;
                if (scene.controllers.count(selected)) movement = scene.controllers.at(selected).mode == ControlMode::Platformer ? 1 : 2;
                const char* movements[] = {"None", "Platformer", "Flappy bird"};
                if (ImGui::Combo("Controller", &movement, movements, 3)) {
                    if (movement == 0) scene.controllers.erase(selected);
                    else {
                        auto& c = scene.controllers[selected];
                        c.mode = movement == 1 ? ControlMode::Platformer : ControlMode::Flappy;
                        c.jump = movement == 1 ? 540.0f : 350.0f;
                    }
                }
                if (movement != 0) {
                    auto& c = scene.controllers.at(selected);
                    ImGui::DragFloat("Move speed", &c.speed, 5, 0, 1000);
                    ImGui::DragFloat("Jump / flap", &c.jump, 5, 0, 1500);
                    if (movement == 2) ImGui::DragFloat("Auto speed", &c.autoSpeed, 5, -500, 500);
                    c.speed = std::clamp(c.speed, 0.0f, 1000.0f);
                    c.jump = std::clamp(c.jump, 0.0f, 1500.0f);
                    c.autoSpeed = std::clamp(c.autoSpeed, -500.0f, 500.0f);
                }
            }
        }
        ImGui::PopID();
    } else ImGui::TextDisabled("No object selected");
    ImGui::Separator();
    if (ImGui::CollapsingHeader("Environment", ImGuiTreeNodeFlags_DefaultOpen)) {
        EditColor("Scene colour", background); background.a = 255;
        ImGui::TextWrapped("Canvas: 960 x 540. Add a Background entity for an image.");
    }
    ImGui::EndDisabled();
}

static int RunEditor(bool smoke) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | (smoke ? FLAG_WINDOW_HIDDEN : 0));
    InitWindow(1440, 850, "Nova2D Engine - Visual Editor v0.4");
    if(!IsWindowReady()) return 1;
    struct WindowGuard { ~WindowGuard(){ CloseWindow(); } } window;
    SetWindowMinSize(1080, 690); SetExitKey(KEY_NULL); SetTargetFPS(60);
    rlImGuiSetup(true);
    struct GuiGuard { ~GuiGuard(){ Nova::Editor::ShutdownPlugins(); rlImGuiShutdown(); } } gui;
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4; style.ChildRounding = 4; style.FrameRounding = 4;
    ImGui::GetIO().IniFilename = nullptr;
    RenderTexture2D viewport = LoadRenderTexture(WORLD_WIDTH, WORLD_HEIGHT);
    if (!viewport.id) return 1;
    struct ViewGuard { RenderTexture2D rt; ~ViewGuard(){ UnloadRenderTexture(rt); } } guard{viewport};
    const auto app=fs::u8path(GetApplicationDirectory());
    const auto root=fs::exists(app/"Games") ? app : fs::u8path(NOVA_SOURCE_ROOT);
    const fs::path projectsRoot=root/"Games";
    AssetLibrary library(projectsRoot/"ForestAdventure"/"Assets"/"Imported");
    std::string status = "Create a project or open ForestAdventure to continue the legacy demo.";
    Registry scene, original;
    Entity selected = 0;
    bool manager=true;
    fs::path projectRoot;
    std::string projectName, sceneName="Main";
    char newProject[81]={}, newScene[81]={};
    Color background{37, 48, 65, 255};
    bool playing = false, paused = false, grid = true, previewAnimations = true;
    bool jumpRequested = false;
    enum class Drag { None, Move, Resize };
    Drag drag = Drag::None;
    Vector2 dragStart{}, positionStart{}, sizeStart{};
    float accumulator = 0;
    Scripts scripts;
    Camera2D camera{{},{},0,1};
    bool snap=false,refresh=false,quit=false,profiler=false;
    Nova::Editor::History history;
    enum class Action { None, Exit, Projects, Open, Create };
    Action pending=Action::None;
    std::string destination;
    ViewRect previousView, previousInspector;
    std::map<Entity,ViewRect> previousHierarchy;
    int chosenAsset=0;
    Nova::Editor::AssetContextMenu assetContext;
    bool forceNewSprite=false;
    char importPath[1024] = {};
    ImGuiTextFilter assetFilter;
    int pendingTemplate = -1;
    auto saveCurrent=[&]() {
        try { SaveScene(projectRoot,sceneName,scene,library,background); SaveProject(projectRoot,projectName,sceneName); history.MarkSaved(); status="Saved "+sceneName; return true; }
        catch(const std::exception& ex) {status=std::string("Save failed: ")+ex.what(); return false;}
    };
    auto openProject=[&](const std::string& name,bool create) {
        try {
            if(!ValidName(name)) throw std::runtime_error("Use 1-80 letters, digits, spaces, hyphens or underscores.");
            auto dir=projectsRoot/fs::u8path(name);
            if(create && fs::exists(dir)) throw std::runtime_error("Project already exists. Open it instead.");
            bool legacy=!create && name=="ForestAdventure" && !fs::exists(dir/"project.json");
            if(!create && !legacy && !fs::exists(dir/"project.json")) throw std::runtime_error("Project manifest is missing.");
            auto working=dir;
            if(create) {
                fs::create_directories(projectsRoot);
                working=projectsRoot/(".creating-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
                if(!fs::create_directory(working)) throw std::runtime_error("Cannot create project staging directory.");
            }
            struct Cleanup {
                fs::path path;
                ~Cleanup(){ if(!path.empty()) { std::error_code ec; fs::remove_all(path,ec); } }
            } cleanup{create?working:fs::path{}};
            EnsureFolders(working);
            AssetLibrary nextLibrary(dir/"Assets"/"Imported");
            if(!create) nextLibrary.Scan(status);
            Registry next; Color bg{37,48,65,255}; std::string nextScene="Main";
            if(create || legacy) {
                if(fs::exists(ScenePath(dir,nextScene))) throw std::runtime_error("Main scene already exists; restore its project.json rather than overwrite it.");
                if(legacy) MakeDemo(next,false);
                SaveScene(working,nextScene,next,nextLibrary,bg); SaveProject(working,name,nextScene);
                if(create) {fs::rename(working,dir);cleanup.path.clear();}
            } else { nextScene=LastScene(dir); LoadScene(dir,nextScene,nextLibrary,next,bg); }
            library=std::move(nextLibrary);
            scene=std::move(next); original=Registry{}; background=bg; projectRoot=dir;projectName=name;sceneName=nextScene;
            selected=scene.names.empty()?0:scene.names.begin()->first;
            assetContext.Reset(); chosenAsset=0; drag=Drag::None; previousView={};previousInspector={};previousHierarchy.clear(); pendingTemplate=-1;
            playing=paused=false; accumulator=0;jumpRequested=false;manager=false;newScene[0]=0;
            newProject[0]=0; history.Reset(scene,background); camera={{},{},0,1};
            status="Opened "+name+" / "+sceneName;
        } catch(const std::exception& ex) {status=std::string("Open/create failed: ")+ex.what();}
    };
    auto switchScene=[&](const std::string& name,bool create) {
        try {
            auto path=ScenePath(projectRoot,name);
            if(create && fs::exists(path)) throw std::runtime_error("Scene already exists.");
            if(!create && name==sceneName) return;
            Registry next; Color bg{37,48,65,255};
            if(create) SaveScene(projectRoot,name,next,library,bg); else LoadScene(projectRoot,name,library,next,bg);
            SaveProject(projectRoot,projectName,name);
            scene=std::move(next);background=bg;sceneName=name;selected=0;drag=Drag::None;previousView={};previousInspector={};previousHierarchy.clear();
            history.Reset(scene,background); camera={{},{},0,1}; newScene[0]=0;
            status="Opened scene: "+name;
        } catch(const std::exception& ex) {status=std::string("Scene operation failed: ")+ex.what();}
    };
    auto stop=[&](){
        scripts.Stop(); scene=std::move(original); playing=paused=false;
        accumulator=0; jumpRequested=false; drag=Drag::None;
    };
    auto proceed=[&]() {
        auto action=pending;
        pending=Action::None;
        if(action==Action::Exit) quit=true;
        if(action==Action::Projects) manager=true;
        if(action==Action::Open || action==Action::Create) switchScene(destination,action==Action::Create);
    };
    int frames=0;
    if(smoke) {
        manager=false;
        selected=MakeDemo(scene,false);
        history.Reset(scene,background);
    }
    while (!quit) {
        if(smoke && ++frames>5) break;
        if(WindowShouldClose()) {
            if(manager || !history.Dirty()) break;
            if(playing) stop();
            pending=Action::Exit;
        }
        if(IsKeyPressed(KEY_F9)) profiler=!profiler;
        if(manager) {
            if(IsFileDropped()) {auto dropped=LoadDroppedFiles();UnloadDroppedFiles(dropped);}
            std::string requested;bool create=false;
            BeginDrawing();ClearBackground(BLACK);rlImGuiBegin();
            ImGui::SetNextWindowPos({0,0});ImGui::SetNextWindowSize({static_cast<float>(GetScreenWidth()),static_cast<float>(GetScreenHeight())});
            ImGui::Begin("Project Manager",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextUnformatted("NOVA2D v0.4  |  PROJECT MANAGER");ImGui::Separator();
            ImGui::TextWrapped("Each game has independent scenes, assets and scripts. Start with an empty project or open an existing one.");
            ImGui::Text("Projects: %s",projectsRoot.u8string().c_str());
            ImGui::SetNextItemWidth(360);ImGui::InputText("New project name",newProject,sizeof(newProject));ImGui::SameLine();
            if(ImGui::Button("Create blank project")) {requested=newProject;create=true;if(requested.empty())status="Enter a project name.";}
            ImGui::Separator();ImGui::TextUnformatted("YOUR PROJECTS");
            ImGui::BeginChild("ProjectsList",{0,-80},ImGuiChildFlags_Borders);
            for(const auto& name:ListNames(projectsRoot,true)) {
                std::error_code err; bool ready=fs::exists(projectsRoot/fs::u8path(name)/"project.json",err);
                if(!ready && name!="ForestAdventure") continue;
                ImGui::PushID(name.c_str());ImGui::TextUnformatted(name.c_str());ImGui::SameLine(400);
                if(ImGui::Button(ready?"Open":"Initialize legacy demo")) {requested=name;create=false;}
                ImGui::Separator();ImGui::PopID();
            }
            ImGui::EndChild();ImGui::TextWrapped("%s",status.c_str());
            ImGui::End();
            Nova::Editor::DrawPluginManager(app / "Plugins", IsKeyPressed(KEY_F8) || (smoke && frames==1));
            rlImGuiEnd(); EndDrawing();
            if(!requested.empty()) openProject(requested,create);
            continue;
        }
        float dt = std::min(GetFrameTime(), 0.1f);
        if (playing && !paused) {
            bool capture=ImGui::GetIO().WantCaptureKeyboard || !IsWindowFocused();
            auto input=capture?GameInput{}:PollInput();
            jumpRequested=!capture && (jumpRequested || input.jump);
            accumulator+=dt;
            while(accumulator>=FixedStep) {
                input.jump=jumpRequested;
                Tick(scene,library,scripts,input);
                accumulator-=FixedStep;
                jumpRequested=false;
            }
            if(!scripts.error.empty()) status=scripts.error;
        } else if (!playing && previewAnimations) UpdateAnimations(scene, library, dt, false);
        BeginTextureMode(viewport);
        auto viewCamera=playing?GameCamera(scene):camera;
        BeginMode2D(viewCamera);
        RenderScene(scene, library, background, grid, !playing, selected,viewCamera);
        EndMode2D();
        if(playing) scripts.Draw();
        EndTextureMode();
        BeginDrawing(); ClearBackground(BLACK); rlImGuiBegin();
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight())});
        ImGui::Begin("Nova2D", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
        ImGui::Text("NOVA2D v0.4 | %s / %s%s",projectName.c_str(),sceneName.c_str(),history.Dirty()?" *":"");
        if(profiler) {
            static float times[180]{};
            static int offset=0;
            times[offset]=GetFrameTime()*1000;
            offset=(offset+1)%180;
            ImGui::Begin("Frame profiler (F9)",&profiler);
            ImGui::Text("%.2f ms | %zu entities | %zu bodies",GetFrameTime()*1000,scene.names.size(),scene.bodies.size());
            ImGui::PlotLines("ms",times,180,offset,nullptr,0,50,{320,90});
            ImGui::End();
        }
        ImGui::SameLine(); Nova::Editor::DrawPluginToggle();
        ImGui::BeginDisabled(playing);
        if(ImGui::Button("Save Scene")) saveCurrent();ImGui::SameLine();
        if(ImGui::Button("Projects")) pending=Action::Projects;
        ImGui::SameLine();
        if(ImGui::Button("Export game") && saveCurrent()) {
            try {
                auto path=ExportGame(projectRoot,app/"Nova2D_Runtime" NOVA_EXE_SUFFIX);
                status="Exported to "+path.u8string();
            } catch(const std::exception& ex) { status=ex.what(); }
        }
        bool shortcuts=!playing && !ImGui::GetIO().WantTextInput && ImGui::GetIO().KeyCtrl && pending==Action::None;
        ImGui::SameLine();
        if(ImGui::Button("Undo") || (shortcuts && IsKeyPressed(KEY_Z))) history.Move(-1,scene,background);
        ImGui::SameLine();
        if(ImGui::Button("Redo") || (shortcuts && IsKeyPressed(KEY_Y))) history.Move(1,scene,background);
        if(!scene.Exists(selected)) selected=0;
        ImGui::SameLine();
        if(ImGui::BeginCombo("Open scene",sceneName.c_str())) {
            for(const auto& name:ListNames(projectRoot/"Scenes",false))
                if(ImGui::Selectable(name.c_str(),name==sceneName)) {pending=Action::Open;destination=name;}
            ImGui::EndCombo();
        }
        ImGui::SetNextItemWidth(180);ImGui::InputTextWithHint("##newscene","New scene name",newScene,sizeof(newScene));ImGui::SameLine();
        if(ImGui::Button("New blank scene")) {pending=Action::Create;destination=newScene;}
        if(!playing && (IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_S)) saveCurrent();
        ImGui::EndDisabled();
        ImGui::Separator();
        ImGui::BeginDisabled(playing);
        if (ImGui::Button("Play", {66,28})) { original = scene; scripts.Start(scene,projectRoot); playing = true; paused = false; drag = Drag::None; accumulator = 0; jumpRequested = false; }
        ImGui::EndDisabled(); ImGui::SameLine(); ImGui::BeginDisabled(!playing);
        if (ImGui::Button(paused ? "Resume" : "Pause", {68,28})) { paused = !paused; scripts.audio.Pause(paused); jumpRequested = false; }
        ImGui::SameLine();
        if (ImGui::Button("Stop", {66,28})) { stop(); }
        ImGui::EndDisabled(); ImGui::SameLine(); ImGui::Text("%s | %d FPS", playing ? (paused ? "PAUSED" : "PLAY MODE") : "EDIT MODE", GetFPS());
        ImGui::Separator();
        float top = std::max(100.0f, ImGui::GetContentRegionAvail().y - 185.0f - style.ItemSpacing.y);
        ImGui::BeginChild("Hierarchy", {205,top}, ImGuiChildFlags_Borders);
        ImGui::TextUnformatted("SCENE HIERARCHY"); ImGui::Separator(); ImGui::BeginDisabled(playing);
        ImGui::BeginDisabled(scene.names.size()>=20000);
        if (ImGui::Button("+ Empty Object", {-1,26})) selected=scene.CreateEmpty("Empty Object",{350,150});
        if (ImGui::Button("+ Sprite Object", {-1,26})) selected = scene.Create("New Object", {350,150}, {50,50}, ORANGE);
        if (ImGui::Button("+ Platform", {-1,26})) selected = AddPlatform(scene, "New Platform", {350,250}, {150,25});
        if (ImGui::Button("+ Player", {-1,26})) selected = AddCharacter(scene, false, {100,250});
        if (ImGui::Button("+ Bird", {-1,26})) selected = AddCharacter(scene, true, {140,180});
        if (ImGui::Button("+ Background", {-1,26})) { selected = scene.Create("Background", {0,0}, {960,540}, Color{50,75,100,255}); scene.sprites[selected].layer = -100; scene.sprites[selected].preserveAspect=false; }
        ImGui::EndDisabled();
        if (ImGui::BeginCombo("Template", "Choose...")) {
            if (ImGui::Selectable("Empty scene")) pendingTemplate = 0;
            if (ImGui::Selectable("Platformer test")) pendingTemplate = 1;
            if (ImGui::Selectable("Flappy test")) pendingTemplate = 2;
            ImGui::EndCombo();
        }
        ImGui::EndDisabled(); ImGui::Separator();
        previousHierarchy.clear();
        for (const auto& [id,name]:scene.names) {
            ImGui::PushID(static_cast<int>(id));
            auto labelPos=ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##entity",selected==id)) {selected=id;drag=Drag::None;}
            if (ImGui::IsItemVisible()) {
                auto list=ImGui::GetWindowDrawList();
                list->AddText(labelPos,ImGui::GetColorU32(ImGuiCol_Text),name.empty()?"(unnamed)":name.c_str());
                auto lo=ImGui::GetItemRectMin(), hi=ImGui::GetItemRectMax();
                auto a=list->GetClipRectMin(), b=list->GetClipRectMax();
                previousHierarchy[id]={{std::max(lo.x,a.x),std::max(lo.y,a.y)},{std::min(hi.x,b.x),std::min(hi.y,b.y)}};
            }
            if (!playing) if (int asset=AssetPayload()) {AssignAsset(scene,id,asset,library,false);selected=id;drag=Drag::None;status="Texture attached to "+name;}
            ImGui::PopID();
        }
        ImGui::Separator(); ImGui::BeginDisabled(playing || !scene.Exists(selected));
        ImGui::BeginDisabled(scene.names.size()>=20000);
        if(ImGui::Button("Duplicate selected",{-1,26})) {selected=scene.Duplicate(selected);drag=Drag::None;}
        ImGui::EndDisabled();
        if (ImGui::Button("Delete selected", {-1,26})) { scene.Destroy(selected); selected = 0; drag = Drag::None; }
        ImGui::EndDisabled(); ImGui::Text("Entities: %d", static_cast<int>(scene.names.size()));
        ImGui::EndChild(); ImGui::SameLine();
        float center = std::max(100.0f, ImGui::GetContentRegionAvail().x - 300.0f - style.ItemSpacing.x);
        ImGui::BeginChild("Scene", {center,top}, ImGuiChildFlags_Borders);
        ImGui::TextUnformatted(playing ? "GAME VIEW" : "SCENE VIEW");
        if (playing) ImGui::TextDisabled("A/D or arrows: move | SPACE: jump/flap");
        else { ImGui::Checkbox("Grid",&grid); ImGui::SameLine(); ImGui::Checkbox("Preview animations",&previewAnimations);
            ImGui::SameLine(); ImGui::Checkbox("Snap 32",&snap); ImGui::SameLine();
            if(ImGui::Button("Reset view")) camera={{},{},0,1};
            ImGui::Checkbox("Always create new sprite on canvas drop",&forceNewSprite);
            ImGui::TextDisabled("Wheel to zoom | Middle drag to pan | F to frame | Gold corner resizes"); }
        ImGui::Separator();
        ViewRect view;
        ImVec2 avail = ImGui::GetContentRegionAvail();
        if (avail.x > 10 && avail.y > 10) {
            rlImGuiImageRenderTextureFit(&viewport, false);
            view = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
            if (!playing && view.Valid()) {
                ImVec2 mouse = ImGui::GetIO().MousePos;
                Vector2 p = GetScreenToWorld2D(view.World(mouse),camera);
                const bool hovered = ImGui::IsItemHovered();
                if(hovered) {
                    float wheel=ImGui::GetIO().MouseWheel;
                    if(wheel!=0) {
                        camera.zoom=std::clamp(camera.zoom*std::pow(1.15f,wheel),0.1f,12.f);
                        auto after=GetScreenToWorld2D(view.World(mouse),camera);
                        camera.target.x+=p.x-after.x;camera.target.y+=p.y-after.y;
                    }
                    if(ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
                        auto delta=ImGui::GetIO().MouseDelta;
                        float scale=WORLD_WIDTH/((view.max.x-view.min.x)*camera.zoom);
                        camera.target.x-=delta.x*scale; camera.target.y-=delta.y*scale;
                    }
                    if(IsKeyPressed(KEY_F) && scene.Exists(selected) && !ImGui::GetIO().WantTextInput) {
                        auto r=scene.Bounds(selected);
                        camera.target={r.x+r.width/2-WORLD_WIDTH/(2*camera.zoom),r.y+r.height/2-WORLD_HEIGHT/(2*camera.zoom)};
                    }
                }
                if (int asset=AssetPayload()) {Entity target=DropSprite(scene,asset,p,library,forceNewSprite,status);if(target) selected=target;drag=Drag::None;}
                if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    drag = Drag::None;
                    if (scene.Exists(selected)) {
                        Rectangle r = scene.Bounds(selected);
                        float hx = r.x+r.width, hy = r.y+r.height;
                        auto hit=HitSprite(scene,library,p,true);
                        float tol = (!hit || hit==selected) ? std::min({10.f,r.width/3,r.height/3}) : -1.f;
                        if (std::abs(p.x-hx) <= tol && std::abs(p.y-hy) <= tol) drag = Drag::Resize;
                    }
                    if (drag != Drag::Resize) {
                        selected=HitSprite(scene,library,p,true);
                        if (selected) drag=Drag::Move;
                    }
                    if (scene.Exists(selected) && drag != Drag::None) {
                        dragStart = p; positionStart = scene.transforms.at(selected).position; sizeStart = scene.transforms.at(selected).size;
                    }
                }
                if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) drag = Drag::None;
                else if (scene.Exists(selected) && drag != Drag::None) {
                    auto& t = scene.transforms.at(selected);
                    if (drag == Drag::Move) t.position = {positionStart.x+p.x-dragStart.x, positionStart.y+p.y-dragStart.y};
                    if (drag==Drag::Move && snap) t.position={32*std::round(t.position.x/32),32*std::round(t.position.y/32)};
                    if (drag==Drag::Resize) t.size = {std::clamp(sizeStart.x+p.x-dragStart.x, 1.0f, 10000.0f), std::clamp(sizeStart.y+p.y-dragStart.y, 1.0f, 10000.0f)};
                }
            }
        }
        previousView = view;
        ImGui::EndChild(); ImGui::SameLine();
        ImGui::BeginChild("Inspector", {300,top}, ImGuiChildFlags_Borders);
        DrawInspector(scene,selected,library,background,playing,chosenAsset,status,projectRoot);
        ImGui::EndChild();
        previousInspector={ImGui::GetItemRectMin(),ImGui::GetItemRectMax()};
        // Native Explorer drops: on an entity/Inspector = attach, on empty canvas = create.
        if (IsFileDropped()) {
            FilePathList files=LoadDroppedFiles();
            if (!playing) {
                Vector2 m=GetMousePosition(); ImVec2 mouse{m.x,m.y};
                std::vector<int> imported;
                for (unsigned int i=0;i<files.count;++i) {
                    int id=library.Import(fs::u8path(files.paths[i]),status);
                    if (id) imported.push_back(id);
                }
                if (!imported.empty()) {
                    chosenAsset=imported.front();
                    Entity target=0;
                    if (!forceNewSprite && previousView.Contains(mouse)) target=HitSprite(scene,library,GetScreenToWorld2D(previousView.World(mouse),camera),false);
                    if (!target && previousInspector.Contains(mouse) && scene.Exists(selected)) target=selected;
                    if (!target) for (const auto& [id,rect]:previousHierarchy) if (rect.Contains(mouse) && scene.Exists(id)) {target=id;break;}
                    if (target) {
                        selected=target;
                        AssignAsset(scene,target,imported.front(),library,false);
                        if (imported.size()>1) {
                            std::stable_sort(imported.begin(),imported.end(),[&](int a,int b){return library.Get(a)->name<library.Get(b)->name;});
                            for (int id:imported) AddSequenceFrame(scene,target,id,library);
                            status="PNG sequence attached to "+scene.names.at(target)+" (filename order).";
                        } else status="Texture attached to "+scene.names.at(target)+" (movement preserved).";
                    } else if (previousView.Contains(mouse)) {
                        Vector2 p=GetScreenToWorld2D(previousView.World(mouse),camera);
                        for (int id:imported) {selected=CreateSprite(scene,id,p,library);p.x+=20;p.y+=20;}
                    } else status="Imported PNG(s). Select a character and attach an asset or add animation frames.";
                    drag=Drag::None;
                }
            } else status="Stop the game before importing assets.";
            UnloadDroppedFiles(files);
        }
        // Asset panel. Thumbnails are stable map entries until the render is complete.
        ImGui::BeginChild("Assets", {0,185}, ImGuiChildFlags_Borders);
        ImGui::TextUnformatted("PNG ASSETS"); ImGui::SameLine();
        ImGui::BeginDisabled(playing);
        ImGui::SetNextItemWidth(260);
        ImGui::InputText("##importPath", importPath, sizeof(importPath)); ImGui::SameLine();
        if (ImGui::Button("Import path")) {
            std::string path(importPath);
            if (path.size() >= 2 && path.front() == '"' && path.back() == '"') path = path.substr(1, path.size()-2);
            if (int id=library.Import(fs::u8path(path),status)) chosenAsset=id;
        }
        ImGui::SameLine(); if (ImGui::Button("Refresh")) refresh=true;
        ImGui::SameLine();
        if(ImGui::Button("Restore PNG")) ImGui::OpenPopup("Restore from trash");
        if(ImGui::BeginPopup("Restore from trash")) {
            try {
                auto trash=projectRoot/".AssetTrash";
                bool empty=true;
                if(fs::is_directory(trash) && !fs::is_symlink(trash)) {
                    for(auto& file:fs::directory_iterator(trash)) {
                        if(!fs::is_regular_file(file.symlink_status()) || !HasExtension(file.path(),".png")) continue;
                        empty=false;
                        if(ImGui::Selectable(file.path().filename().u8string().c_str())) {
                            auto dir=projectRoot/"Assets"/"Imported";
                            if(fs::is_symlink(dir) || fs::is_symlink(dir.parent_path())) throw std::runtime_error("Linked asset folder.");
                            auto dest=dir/file.path().filename();
                            fs::copy_file(file.path(),dest,fs::copy_options::none);
                            refresh=true;
                            fs::remove(file.path());
                            break;
                        }
                    }
                }
                if(empty) ImGui::TextDisabled("Trash is empty.");
            } catch(const std::exception& ex) {status=ex.what();}
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(playing || !scene.Exists(selected) || !library.Get(chosenAsset));
        if (ImGui::Button("Attach selected PNG to object")) {AssignAsset(scene,selected,chosenAsset,library,false);status="Texture attached to "+scene.names.at(selected);}
        ImGui::EndDisabled(); ImGui::SameLine();
        assetFilter.Draw("Filter",135); ImGui::SameLine();
        ImGui::Text("Selected asset: %s",library.Get(chosenAsset)?library.Get(chosenAsset)->name.c_str():"click a thumbnail");
        ImGui::TextWrapped("%s",status.c_str());
        ImGui::Separator();
        ImGui::BeginChild("Thumbnails", {0,0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
        ImGui::BeginDisabled(playing);
        if (library.All().empty()) ImGui::TextDisabled("Drag PNGs from Explorer here, then drag a thumbnail onto the scene or Inspector.");
        for (const auto& [id, asset] : library.All()) {
            if(!assetFilter.PassFilter(asset.name.c_str())) continue;
            if(!asset.texture.id) {
                ImGui::TextColored({1,.45f,.5f,1},"Missing: %s",asset.name.c_str());
                ImGui::SameLine(); continue;
            }
            ImGui::PushID(id); ImGui::BeginGroup();
            float scale = std::min(80.0f/asset.texture.width, 60.0f/asset.texture.height);
            Vector2 size{std::max(1.0f, asset.texture.width*scale), std::max(1.0f, asset.texture.height*scale)};
            if (rlImGuiImageButtonSize("thumbnail", &asset.texture, size)) chosenAsset=id;
            if (!playing && ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("NOVA_PNG", &id, sizeof(id));
                ImGui::TextUnformatted(asset.name.c_str()); rlImGuiImageSizeV(&asset.texture, size); ImGui::EndDragDropSource();
            }
            ImGui::Text("%s%.18s",chosenAsset==id?"> ":"",asset.name.c_str());
            ImGui::EndGroup(); assetContext.DrawThumbnail(app / "Plugins", id, asset, playing, chosenAsset); ImGui::PopID(); ImGui::SameLine();
        }
        ImGui::EndDisabled(); ImGui::EndChild(); ImGui::EndChild();
        assetContext.DrawConfirmation(library, playing || manager);
        if (pendingTemplate >= 0 && !ImGui::IsPopupOpen("Replace scene?")) ImGui::OpenPopup("Replace scene?");
        if (ImGui::BeginPopupModal("Replace scene?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextWrapped("This replaces the current scene in memory. Use Save Scene to persist the replacement. Imported PNG files will remain.");
            if (ImGui::Button("Replace")) {
                if (pendingTemplate == 0) { scene = Registry{}; selected = 0; }
                else selected = MakeDemo(scene, pendingTemplate == 2);
                drag = Drag::None; pendingTemplate = -1; ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine(); if (ImGui::Button("Cancel")) { pendingTemplate = -1; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
        // If Escape dismisses the modal, cancel the pending replacement.
        if (pendingTemplate >= 0 && !ImGui::IsPopupOpen("Replace scene?")) pendingTemplate = -1;
        if(!playing) {
            history.Capture(scene,background,drag!=Drag::None || ImGui::IsAnyItemActive());
        }
        if(pending!=Action::None && !history.Dirty()) proceed();
        if(pending!=Action::None && !ImGui::IsPopupOpen("Unsaved changes")) ImGui::OpenPopup("Unsaved changes");
        if(ImGui::BeginPopupModal("Unsaved changes",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Save changes to %s?",sceneName.c_str());
            ImGui::TextUnformatted(status.c_str());
            if(ImGui::Button("Save") && saveCurrent()) {proceed(); ImGui::CloseCurrentPopup();}
            ImGui::SameLine();
            if(ImGui::Button("Discard")) {proceed(); ImGui::CloseCurrentPopup();}
            ImGui::SameLine();
            if(ImGui::Button("Cancel")) {pending=Action::None; ImGui::CloseCurrentPopup();}
            ImGui::EndPopup();
        }
        ImGui::End();
        Nova::Editor::DrawPluginManager(app / "Plugins", IsKeyPressed(KEY_F8) || (smoke && frames==1));
        rlImGuiEnd(); EndDrawing();
        if(refresh) {library.Scan(status);refresh=false;}
        assetContext.Process(scene, library, projectRoot, playing || manager, chosenAsset, status);
    }

    return smoke && !Nova::Editor::BundledPluginsReady() ? 1 : 0;
}

int main(int argc,char** argv) try {
    return RunEditor(argc==2 && std::string(argv[1])=="--smoke-test");
} catch(const std::exception& ex) {
    std::fprintf(stderr,"Editor failed: %s\n",ex.what());
    return 1;
}
