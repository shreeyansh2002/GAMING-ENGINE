#include "raylib.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "rlImGui.h"
#include "Editor/Modules/PluginManager.hpp"
#include "Editor/Modules/AssetContextMenu.hpp"
#include "Editor/Modules/ProjectDashboard.hpp"
#include "Engine/ECS/Registry.hpp"
#include "Engine/Physics/Physics.hpp"
#include "Engine/Resources/AssetLibrary.hpp"
#include "Engine/Scene/Project.hpp"
#include "Engine/Rendering/TextureLayout.hpp"
#include "Editor/Modules/AssetAttachment.hpp"
#include "Editor/Modules/DisplayLayout.hpp"
#include "Engine/Scripting/ScriptEngine.hpp"
#include "Engine/Rendering/CameraSystem.hpp"
#include "Editor/Modules/ReviewInspector.hpp"
#include "Editor/Modules/ScriptPanel.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace Nova;
constexpr int WORLD_WIDTH = 960;
constexpr int WORLD_HEIGHT = 540;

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
static void NormalizeSprite(SpriteRenderer& s, const ImageAsset* asset) {
    const int w = asset ? asset->texture.width : 1;
    const int h = asset ? asset->texture.height : 1;
    s.columns = std::clamp(s.columns, 1, std::min(128, w));
    s.rows = std::clamp(s.rows, 1, std::min(128, h));
    s.firstFrame = std::clamp(s.firstFrame, 0, s.columns*s.rows-1);
    s.frames = std::clamp(s.frames, 1, s.columns*s.rows-s.firstFrame);
    s.fps = std::clamp(s.fps, 1.0f, 60.0f);
    s.visualScale = std::clamp(s.visualScale, 0.05f, 20.0f);
}
static int FrameCount(const SpriteRenderer& s) {
    return s.useSequence && !s.sequence.empty() ? static_cast<int>(s.sequence.size()) : std::max(1,s.frames);
}
struct FrameView { const ImageAsset* image = nullptr; Rectangle source{}; };
static FrameView CurrentFrame(const SpriteRenderer& s, const AssetLibrary& library) {
    const int count = FrameCount(s);
    const int index = std::clamp(static_cast<int>(s.elapsed*s.fps),0,count-1);
    if (s.useSequence && !s.sequence.empty()) {
        if (const auto* a = library.Get(s.sequence[index]))
            return {a,{0,0,static_cast<float>(a->texture.width),static_cast<float>(a->texture.height)}};
    }
    if (const auto* a = library.Get(s.asset)) {
        int cols = std::clamp(s.columns,1,a->texture.width), rows = std::clamp(s.rows,1,a->texture.height);
        int cell = std::clamp(s.firstFrame+index,0,cols*rows-1);
        float w = static_cast<float>(a->texture.width/cols), h = static_cast<float>(a->texture.height/rows);
        return {a,{(cell%cols)*w,(cell/cols)*h,w,h}};
    }
    return {};
}
static Rectangle VisualBounds(Rectangle body, const SpriteRenderer& s, Rectangle source) {
    return Nova::Rendering::TextureBounds(body,s,source);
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
    if(asset && !fit) Nova::Editor::ChooseInitialTextureMode(scene,id,s);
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
    s.useSequence=true; s.sequence.push_back(asset); s.elapsed=0; s.tint=WHITE;
}
static Entity CreateSprite(Registry& scene, int asset, Vector2 pos, const AssetLibrary& library) {
    const auto* a=library.Get(asset);
    if (!a) return 0;
    Entity id=scene.Create(a->path.stem().u8string(),pos,{64,64},WHITE);
    AssignAsset(scene,id,asset,library,true);
    return id;
}
static Vector2 RotateAround(Vector2 p,Vector2 c,float angle){
    float a=angle*0.01745329252f,cs=std::cos(a),sn=std::sin(a),x=p.x-c.x,y=p.y-c.y;
    return {c.x+x*cs-y*sn,c.y+x*sn+y*cs};
}
static Vector2 Center(Rectangle r){return {r.x+r.width/2,r.y+r.height/2};}
static bool HitRotated(Rectangle r,Vector2 p,float angle){return CheckCollisionPointRec(RotateAround(p,Center(r),-angle),r);}
static void OutlineRotated(Rectangle r,float angle,Color color){
    auto c=Center(r);Vector2 pts[]={{r.x,r.y},{r.x+r.width,r.y},{r.x+r.width,r.y+r.height},{r.x,r.y+r.height}};
    for(int i=0;i<4;++i)DrawLineEx(RotateAround(pts[i],c,angle),RotateAround(pts[(i+1)%4],c,angle),2,color);
}
// Selection follows the actual rendered artwork, independently of collision settings.
struct SelectionFrame { Rectangle rect; float angle; };
static SelectionFrame SelectionBounds(const Registry& scene,Entity id,const AssetLibrary& library) {
    Rectangle body=scene.Bounds(id);
    float angle=scene.transforms.at(id).rotation;
    auto it=scene.sprites.find(id);
    if(it!=scene.sprites.end()) {
        const auto& sprite=it->second;
        auto frame=CurrentFrame(sprite,library);
        if(frame.image) {
            auto visual=VisualBounds(body,sprite,frame.source);
            auto vc=Center(visual), rotated=RotateAround(vc,Center(body),angle);
            visual.x+=rotated.x-vc.x; visual.y+=rotated.y-vc.y;
            return {visual,angle+sprite.rotation};
        }
    }
    return {body,angle};
}
static Vector2 FramePoint(const SelectionFrame& f,float x,float y) {
    return RotateAround({f.rect.x+f.rect.width*x,f.rect.y+f.rect.height*y},Center(f.rect),f.angle);
}
static Vector2 RotationGrip(const SelectionFrame& f) {
    return RotateAround({f.rect.x+f.rect.width/2,f.rect.y-24},Center(f.rect),f.angle);
}
static bool NearGrip(Vector2 p,Vector2 grip,float tolerance) {
    return std::abs(p.x-grip.x)<=tolerance && std::abs(p.y-grip.y)<=tolerance;
}
static void ResizeSelection(Registry& scene,Entity id,const AssetLibrary& library,
                            Vector2 positionStart,Vector2 sizeStart,const SelectionFrame& start,Vector2 delta) {
    // Project the mouse displacement into the object's local axes.
    auto local=RotateAround(delta,{0,0},-start.angle);
    float sx=1+local.x/std::max(start.rect.width,0.001f);
    float sy=1+local.y/std::max(start.rect.height,0.001f);
    auto sprite=scene.sprites.find(id);
    if(sprite!=scene.sprites.end() && CurrentFrame(sprite->second,library).image &&
       Nova::Rendering::EffectiveTextureMode(sprite->second)==TextureMode::Fit) {
        // Aspect-fit artwork must resize uniformly: project onto its diagonal.
        float w=start.rect.width,h=start.rect.height;
        sx=sy=1+(local.x*w+local.y*h)/std::max(w*w+h*h,0.001f);
        sx=sy=std::clamp(sx,std::max(1.f/sizeStart.x,1.f/sizeStart.y),
                                  std::min(10000.f/sizeStart.x,10000.f/sizeStart.y));
    }
    auto& t=scene.transforms.at(id);
    t.position=positionStart;
    t.size={std::clamp(sizeStart.x*sx,1.f,10000.f),std::clamp(sizeStart.y*sy,1.f,10000.f)};
    // Hold the opposite visible corner fixed while resizing.
    auto anchor=FramePoint(start,0,0);
    auto next=FramePoint(SelectionBounds(scene,id,library),0,0);
    t.position.x+=anchor.x-next.x; t.position.y+=anchor.y-next.y;
}
static Entity HitSprite(const Registry& scene,const AssetLibrary& library,Vector2 p,bool includeBackground) {
    auto order=scene.DrawOrder();
    for(auto it=order.rbegin();it!=order.rend();++it) {
        Entity id=*it;
        if(!includeBackground && scene.sprites.at(id).layer<0) continue;
        auto f=SelectionBounds(scene,id,library);
        if(HitRotated(f.rect,p,f.angle)) return id;
    }
    for(auto it=scene.transforms.rbegin();it!=scene.transforms.rend();++it) {
        if(scene.sprites.count(it->first)) continue;
        auto f=SelectionBounds(scene,it->first,library);
        if(HitRotated(f.rect,p,f.angle)) return it->first;
    }
    return 0;
}
static Entity TextureTarget(const Registry& scene,const AssetLibrary& library,Vector2 p,Entity selected) {
    return Nova::Editor::ResolveTextureTarget(scene,p,selected,[&](Entity id) {
        auto it=scene.sprites.find(id);
        if(it==scene.sprites.end()) return false;
        auto frame=CurrentFrame(it->second,library);
        auto body=scene.Bounds(id);auto local=RotateAround(p,Center(body),-scene.transforms.at(id).rotation);
        return frame.image && HitRotated(VisualBounds(body,it->second,frame.source),local,it->second.rotation);
    });
}
static Entity DropSprite(Registry& scene,int asset,Vector2 p,const AssetLibrary& library,bool forceNew,Entity selected,std::string& status) {
    if (!library.Get(asset)) return 0;
    Entity target=forceNew?0:TextureTarget(scene,library,p,selected);
    if (target) {
        AssignAsset(scene,target,asset,library,false);
        status="Texture attached to "+scene.names.at(target)+" (body and movement preserved).";
        return target;
    }
    target=CreateSprite(scene,asset,p,library);
    if (target) status="Created sprite: "+scene.names.at(target);
    return target;
}
static void UpdateAnimations(Registry& scene,const AssetLibrary& library,float dt,bool playing) {
    for (auto& [id,s]:scene.sprites) {
        NormalizeSprite(s,library.Get(s.asset));
        bool animate=true;
        if (playing && s.animation!=AnimationMode::Always) {
            auto body=scene.bodies.find(id);
            animate=body!=scene.bodies.end() && body->second.type==BodyType::Dynamic &&
                (s.animation==AnimationMode::Moving?std::abs(body->second.velocity.x)>0.1f:!body->second.grounded);
        }
        int count=FrameCount(s);
        if (animate && count>1) {
            float duration=static_cast<float>(count)/s.fps;
            s.elapsed=s.loop?std::fmod(s.elapsed+dt,duration):std::min(s.elapsed+dt,static_cast<float>(count-1)/s.fps);
        } else s.elapsed=0;
    }
}
static void RenderScene(const Registry& scene, const AssetLibrary& library, Color background, bool grid, bool edit, Entity selected) {
    ClearBackground(background);
    const Camera2D camera=MakeGameCamera(scene,WORLD_WIDTH,WORLD_HEIGHT);
    auto draw = [&](Entity id) {
        const auto& s = scene.sprites.at(id);
        Rectangle destination = scene.Bounds(id);
        auto frame=CurrentFrame(s,library);
        const float rotation=scene.transforms.at(id).rotation;
        if(!edit && s.layer<0 && (s.repeatX || s.repeatY) && frame.image){
            Nova::Rendering::DrawRepeatingBackground(frame.image->texture,frame.source,destination,s,camera,WORLD_WIDTH,WORLD_HEIGHT);
            return;
        }
        if (frame.image) {
            Rectangle visual=VisualBounds(destination,s,frame.source);
            auto vc=Center(visual),rotated=RotateAround(vc,Center(destination),rotation);
            visual.x+=rotated.x-vc.x;visual.y+=rotated.y-vc.y;
            Rectangle source=frame.source;
            float angle=s.rotation+rotation;
            auto c=scene.controllers.find(id); auto b=scene.bodies.find(id);
            if (!edit && s.tiltWithFlight && c!=scene.controllers.end() && c->second.mode==ControlMode::Flappy && b!=scene.bodies.end())
                angle+=std::clamp(b->second.velocity.y*0.08f,-25.0f,65.0f);
            Nova::Rendering::DrawTextureLayout(frame.image->texture,source,visual,s,angle);
        } else if(rotation==0) DrawRectangleRec(destination,s.tint);
        else {auto c=Center(destination);DrawRectanglePro({c.x,c.y,destination.width,destination.height},{destination.width/2,destination.height/2},rotation,s.tint);}
    };
    auto order = scene.DrawOrder();
    // Background layers are drawn first; the editing grid remains visible over them.
    for (Entity id : order) if (scene.sprites.at(id).layer < 0) draw(id);
    if (edit && grid) {
        for (int x = 0; x < WORLD_WIDTH; x += 32) DrawLine(x, 0, x, WORLD_HEIGHT, Color{155, 170, 190, 40});
        for (int y = 0; y < WORLD_HEIGHT; y += 32) DrawLine(0, y, WORLD_WIDTH, y, Color{155, 170, 190, 40});
    }
    for (Entity id : order) if (scene.sprites.at(id).layer >= 0) draw(id);
    if (edit && scene.Exists(selected)) {
        Rectangle body=scene.Bounds(selected);
        auto f=SelectionBounds(scene,selected,library);
        // Keep the true physics collider visible as a separate orange outline.
        // It must not pretend to rotate when collider rotation is disabled.
        if(scene.colliders.count(selected)) {
            float angle=ColliderAngle(scene,selected);
            OutlineRotated(body,angle,ORANGE);
        }
        OutlineRotated(f.rect,f.angle,GOLD);
        auto grip=RotationGrip(f);
        DrawLineEx(FramePoint(f,.5f,0),grip,1,SKYBLUE);
        DrawCircleV(grip,5,SKYBLUE);
        auto corner=FramePoint(f,1,1);
        float handle=std::clamp(std::min(f.rect.width,f.rect.height),6.f,12.f);
        DrawRectanglePro({corner.x,corner.y,handle,handle},{handle/2,handle/2},f.angle,GOLD);
        auto label=FramePoint(f,0,0);
        DrawText(scene.names.at(selected).c_str(),static_cast<int>(label.x),std::max(0,static_cast<int>(label.y)-18),16,RAYWHITE);
    }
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
static int CanvasAssetPayload(const ViewRect& view) {
    int id=0;
    if (ImGui::BeginDragDropTargetCustom(ImRect(view.min,view.max),ImGui::GetID("NovaCanvasAssetTarget"))) {
        if(const ImGuiPayload* p=ImGui::AcceptDragDropPayload("NOVA_PNG")) {
            if(p->IsDelivery() && p->DataSize==static_cast<int>(sizeof(id)))std::memcpy(&id,p->Data,sizeof(id));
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
        char name[128];
        std::snprintf(name, sizeof(name), "%s", scene.names.at(selected).c_str());
        if (ImGui::InputText("Name", name, sizeof(name))) scene.names[selected] = name;
        auto& t = scene.transforms.at(selected);
        if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::DragFloat("Position X", &t.position.x, 1);
            ImGui::DragFloat("Position Y", &t.position.y, 1);
            ImGui::DragFloat("Width", &t.size.x, 1, 1, 10000);
            ImGui::DragFloat("Height", &t.size.y, 1, 1, 10000);
            ImGui::DragFloat("Entity rotation (degrees)",&t.rotation,1,-360,360);
            t.rotation=std::clamp(t.rotation,-360.f,360.f);
            if(ImGui::Button("Reset entity rotation"))t.rotation=0;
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
            Nova::Editor::AddCameraOption(scene,selected);
            if(!scene.generators.count(selected)&&ImGui::Selectable("Endless Generator"))scene.generators[selected]={};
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
            const char* textureModes[]={"Stretch","Fit (keep aspect)","Fill (crop)","Tile horizontally"};
            int textureMode=static_cast<int>(Nova::Rendering::EffectiveTextureMode(s))-1;
            if(ImGui::Combo("Texture fit",&textureMode,textureModes,4)) {
                s.textureMode=static_cast<TextureMode>(textureMode+1);
                s.preserveAspect=s.textureMode==TextureMode::Fit;
            }
            if(s.textureMode==TextureMode::Tile) ImGui::TextWrapped("Repeats the PNG across the object; the collider remains unchanged.");
            ImGui::DragFloat("Visual scale", &s.visualScale, 0.02f, 0.05f, 20);
            ImGui::DragFloat("Sprite offset X", &s.visualOffset.x, 1);
            ImGui::DragFloat("Sprite offset Y", &s.visualOffset.y, 1);
            ImGui::DragFloat("Sprite rotation", &s.rotation, 1, -360, 360);
            s.visualScale=std::clamp(s.visualScale,0.05f,20.0f);
            ImGui::TextWrapped("Gold: visual selection and resize handle. Orange: actual collider (if different). Blue: rotation handle.");
            if (ImGui::Button("Reset visual alignment")) { s.visualScale=1; s.visualOffset={0,0}; s.rotation=0; }
            EditColor("Tint", s.tint);
            ImGui::DragInt("Layer", &s.layer, 1, -1000, 1000);
            ImGui::TextDisabled("Lower layers are behind.");
            if(s.layer<0){
                ImGui::Checkbox("Repeat background X",&s.repeatX);ImGui::Checkbox("Repeat background Y",&s.repeatY);
                ImGui::SliderFloat("Background parallax",&s.parallax,0,1);
                ImGui::TextWrapped("Repeats full PNG frame in Play mode; use seamless artwork. 0 = camera locked, 1 = world speed. Rotation ignored for repeating background.");
            }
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
            ImGui::Text("Frame %d / %d",std::clamp(static_cast<int>(s.elapsed*s.fps)+1,1,FrameCount(s)),FrameCount(s));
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
        Nova::Editor::DrawCameraInspector(scene,selected);
        if(scene.generators.count(selected)&&ImGui::CollapsingHeader("Endless Generator",ImGuiTreeNodeFlags_DefaultOpen)){
            auto& g=scene.generators.at(selected);ImGui::Checkbox("Enable endless mode",&g.enabled);
            const char* playerLabel=scene.Exists(g.player)?scene.names.at(g.player).c_str():"Choose player";
            if(ImGui::BeginCombo("Player entity",playerLabel)){
                for(const auto& [id,name]:scene.names){if(id==selected||!scene.bodies.count(id)||scene.bodies.at(id).type!=BodyType::Dynamic)continue;
                    ImGui::PushID(static_cast<int>(id));if(ImGui::Selectable(name.c_str(),g.player==id))g.player=id;ImGui::PopID();}
                ImGui::EndCombo();
            }
            int mode=static_cast<int>(g.mode);const char* modes[]={"Ground gaps","Floating platforms","Both"};
            if(ImGui::Combo("Generation type",&mode,modes,3))g.mode=static_cast<PlatformGeneration>(mode);
            auto assetPicker=[&](const char* label,int& value){auto* a=library.Get(value);
                if(ImGui::BeginCombo(label,a?a->name.c_str():"Solid colour")){
                    if(ImGui::Selectable("Solid colour",!value))value=0;
                    for(const auto& [id,item]:library.All()){ImGui::PushID(id);if(ImGui::Selectable(item.name.c_str(),value==id))value=id;ImGui::PopID();}
                    ImGui::EndCombo();}};
            assetPicker("Platform PNG",g.platformAsset);assetPicker("Coin PNG",g.coinAsset);
            ImGui::DragFloat("Min platform width",&g.minWidth,1,80,1000);g.minWidth=std::clamp(g.minWidth,80.f,1000.f);
            ImGui::DragFloat("Max platform width",&g.maxWidth,1,g.minWidth,1000);g.maxWidth=std::clamp(g.maxWidth,g.minWidth,1000.f);
            ImGui::DragFloat("Min gap",&g.minGap,1,0,500);g.minGap=std::clamp(g.minGap,0.f,500.f);
            ImGui::DragFloat("Max gap",&g.maxGap,1,g.minGap,500);g.maxGap=std::clamp(g.maxGap,g.minGap,500.f);
            ImGui::DragFloat("Maximum rise",&g.maxRise,1,0,300);g.maxRise=std::clamp(g.maxRise,0.f,300.f);
            ImGui::SliderFloat("Coin probability",&g.coinChance,0,1);
            ImGui::DragFloat("Generate ahead",&g.ahead,10,960,5000);g.ahead=std::clamp(g.ahead,960.f,5000.f);
            ImGui::DragFloat("Keep behind",&g.behind,10,960,5000);g.behind=std::clamp(g.behind,960.f,5000.f);
            ImGui::InputInt("Random seed",&g.seed);g.seed=std::max(0,g.seed);
            ImGui::TextWrapped("Place this object's X/Y at the right edge and top of the starting ground. First enabled generator wins. Player script is disabled in runtime only; A/D and Space use native controls. R restarts.");
            if(ImGui::Button("Remove Endless Generator",{-1,0}))scene.generators.erase(selected);
        }
        if (scene.colliders.count(selected)) {
            if(ImGui::CollapsingHeader("Box Collider 2D",ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::Checkbox("Trigger (no physical blocking)",&scene.colliders.at(selected).trigger);
                ImGui::Checkbox("Rotate collider with entity",&scene.colliders.at(selected).rotateWithEntity);
                ImGui::TextWrapped("Uses Transform width and height. Enable Rotate collider with entity to rotate physics with Transform rotation. Sprite rotation is visual only. Collider without a body acts as a static obstacle.");
                if(ImGui::Button("Remove Box Collider",{-1,0})) scene.colliders.erase(selected);
            }
        }
        if (scene.scripts.count(selected)) {
            if(ImGui::CollapsingHeader("Script attachment",ImGuiTreeNodeFlags_DefaultOpen)) {
                auto& script=scene.scripts.at(selected);
                char file[128]; std::snprintf(file,sizeof(file),"%s",script.file.c_str());
                if(ImGui::InputText("Lua filename",file,sizeof(file))) script.file=file;
                ImGui::Checkbox("Enabled",&script.enabled);
                ImGui::TextWrapped("Lua runs in Play mode. Edit files in the project Scripts folder; click Reload Lua to restart scripts. Use No controller for scripted rigidbody movement.");
                if(ImGui::Button("Create starter Lua file",{-1,0})) {
                    try {
                        if(script.file.empty()) script.file="Behaviour_"+std::to_string(selected)+".lua";
                        if(!ValidScript(script.file)) throw std::runtime_error("Enter a simple .lua filename.");
                        auto path=projectRoot/"Scripts"/fs::u8path(script.file);
                        if(fs::exists(path)) status="Script already exists: "+path.u8string();
                        else { std::ofstream out(path); out<<"-- Nova2D Lua behaviour. Called in Play mode.\nfunction on_start()\nend\n\nfunction on_update(dt)\nend\n"; out.close(); if(!out) throw std::runtime_error("Cannot create script."); status="Created "+path.u8string(); }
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
                ImGui::DragFloat("Gravity", &body.gravity, 10, 0, 5000);
                ImGui::DragFloat("Initial velocity X", &body.velocity.x, 1, -1600, 1600);
                ImGui::DragFloat("Initial velocity Y", &body.velocity.y, 1, -1600, 1600);
                body.gravity = std::clamp(body.gravity, 0.0f, 5000.0f);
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

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1440, 850, "Nova2D Engine - Visual Editor v0.3");
    SetWindowMinSize(1080, 690); SetExitKey(KEY_NULL); SetTargetFPS(60);
    MaximizeWindow();
    rlImGuiSetup(true);
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4; style.ChildRounding = 4; style.FrameRounding = 4;
    ImGui::GetIO().IniFilename = nullptr;
    RenderTexture2D viewport = LoadRenderTexture(WORLD_WIDTH, WORLD_HEIGHT);
    if (!viewport.id) { rlImGuiShutdown(); CloseWindow(); return 1; }
    std::error_code ec;
    fs::path root = fs::current_path(ec);
    fs::path candidate = (fs::u8path(GetApplicationDirectory()) / "..").lexically_normal();
    if (fs::exists(candidate / "CMakeLists.txt", ec)) root = candidate;
    const fs::path projectsRoot=root/"Games";
    AssetLibrary library(projectsRoot/"ForestAdventure"/"Assets"/"Imported");
    std::string status = "Create a project or open ForestAdventure to continue the legacy demo.";
    Registry scene, original;
    ScriptEngine scriptRuntime;
    EndlessRuntime endless;
    bool scriptConsoleOpen=false, scriptReload=false;
    Entity selected = 0;
    bool manager=true;
    fs::path projectRoot;
    std::string projectName, sceneName="Main";
    Nova::Editor::ProjectDashboard dashboard;
    char newScene[81]={};
    Color background{37, 48, 65, 255};
    bool playing = false, paused = false, grid = true, previewAnimations = true;
    bool jumpRequested = false;
    enum class Drag { None, Move, Resize, Rotate };
    float rotationStart=0;
    Drag drag = Drag::None;
    Vector2 dragStart{}, positionStart{}, sizeStart{};
    SelectionFrame resizeStart{};
    float accumulator = 0;
    constexpr float fixedStep = 1.0f/60.0f;
    Nova::Editor::DisplayLayout displayLayout;
    ViewRect previousView, previousInspector;
    std::map<Entity,ViewRect> previousHierarchy;
    int chosenAsset=0;
    Nova::Editor::AssetContextMenu assetContext;
    bool forceNewSprite=false;
    char importPath[1024] = {};
    int pendingTemplate = -1;
    auto saveCurrent=[&]() {
        try { SaveScene(projectRoot,sceneName,scene,library,background); SaveProject(projectRoot,projectName,sceneName); status="Saved "+sceneName; return true; }
        catch(const std::exception& ex) {status=std::string("Save failed: ")+ex.what(); return false;}
    };
    auto openProject=[&](const std::string& name,bool create) {
        try {
            if(!ValidName(name)) throw std::runtime_error("Use 1-80 letters, digits, spaces, hyphens or underscores.");
            auto dir=projectsRoot/fs::u8path(name);
            if(create && fs::exists(dir)) throw std::runtime_error("Project already exists. Open it instead.");
            bool legacy=!create && name=="ForestAdventure" && !fs::exists(dir/"project.json");
            if(!create && !legacy && !fs::exists(dir/"project.json")) throw std::runtime_error("Project manifest is missing.");
            EnsureFolders(dir);
            library.Reset(dir/"Assets"/"Imported",status);
            Registry next; Color bg{37,48,65,255}; std::string nextScene="Main";
            if(create || legacy) {
                if(fs::exists(ScenePath(dir,nextScene))) throw std::runtime_error("Main scene already exists; restore its project.json rather than overwrite it.");
                if(legacy) MakeDemo(next,false);
                SaveScene(dir,nextScene,next,library,bg); SaveProject(dir,name,nextScene);
            } else { nextScene=LastScene(dir); LoadScene(dir,nextScene,library,next,bg); }
            scene=std::move(next); original=Registry{}; background=bg; projectRoot=dir;projectName=name;sceneName=nextScene;
            selected=scene.names.empty()?0:scene.names.begin()->first;
            assetContext.Reset(); chosenAsset=0; drag=Drag::None; previousView={};previousInspector={};previousHierarchy.clear(); pendingTemplate=-1;
            playing=paused=false; accumulator=0;jumpRequested=false;manager=false;newScene[0]=0;
            status="Opened "+name+" / "+sceneName;
        } catch(const std::exception& ex) {status=std::string("Open/create failed: ")+ex.what();}
    };
    auto switchScene=[&](const std::string& name,bool create) {
        try {
            auto path=ScenePath(projectRoot,name);
            if(create && fs::exists(path)) throw std::runtime_error("Scene already exists.");
            if(!create && name==sceneName) return;
            if(!saveCurrent()) return;
            Registry next; Color bg{37,48,65,255};
            if(create) SaveScene(projectRoot,name,next,library,bg); else LoadScene(projectRoot,name,library,next,bg);
            SaveProject(projectRoot,projectName,name);
            scene=std::move(next);background=bg;sceneName=name;selected=0;drag=Drag::None;previousView={};previousInspector={};previousHierarchy.clear();
            status="Opened scene: "+name;
        } catch(const std::exception& ex) {status=std::string("Scene operation failed: ")+ex.what();}
    };
    while (!WindowShouldClose()) {
        if(displayLayout.BeginFrame(manager)) {
            previousView={}; previousInspector={}; previousHierarchy.clear(); drag=Drag::None;
        }
        if(manager) {
            // Return to menu only after the previous rendered frame has finished.
            // Release the old project's loaded state before allowing rename/delete.
            if (!projectRoot.empty()) {
                scriptRuntime.Stop(); scriptConsoleOpen=false; scriptReload=false;
                assetContext.Reset(); library.Clear(); scene=Registry{}; original=Registry{};
                selected=0; chosenAsset=0; projectRoot.clear(); projectName.clear();
                previousView={}; previousInspector={}; previousHierarchy.clear();
                drag=Drag::None; pendingTemplate=-1;
            }
            if(IsFileDropped()) {auto dropped=LoadDroppedFiles();UnloadDroppedFiles(dropped);}
            std::string requested;bool create=false;
            BeginDrawing();ClearBackground(BLACK);rlImGuiBegin();
            ImGui::SetNextWindowPos({0,0});ImGui::SetNextWindowSize({static_cast<float>(GetScreenWidth()),static_cast<float>(GetScreenHeight())});
            ImGui::Begin("Project Manager",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
            displayLayout.DrawMenuButton();
            dashboard.Draw(projectsRoot, requested, create, status);
            ImGui::End();
            Nova::Editor::DrawPluginManager(root / "Plugins", IsKeyPressed(KEY_F8));
            rlImGuiEnd(); EndDrawing();
            if(!requested.empty()) openProject(requested,create);
            continue;
        }
        float dt = std::min(GetFrameTime(), 0.1f);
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
                    if (!forceNewSprite && previousView.Contains(mouse)) target=TextureTarget(scene,library,previousView.World(mouse),selected);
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
                        Vector2 p=previousView.World(mouse);
                        for (int id:imported) {selected=CreateSprite(scene,id,p,library);p.x+=20;p.y+=20;}
                    } else status="Imported PNG(s). Select a character and attach an asset or add animation frames.";
                    drag=Drag::None;
                }
            } else status="Stop the game before importing assets.";
            UnloadDroppedFiles(files);
        }
        if(playing && endless.active && !paused && IsWindowFocused() && !ImGui::GetIO().WantTextInput && IsKeyPressed(KEY_R)){
            scriptRuntime.Stop();scene=original;endless.Start(scene,WORLD_WIDTH,WORLD_HEIGHT,status);scriptRuntime.Start(scene,projectRoot);
            accumulator=0;jumpRequested=false;
        }
        // Script callbacks run before physics; direct transforms and physical velocity are separate APIs.
        if (playing) {
            Vector2 nativeMouse = GetMousePosition();
            ImVec2 mouse{nativeMouse.x,nativeMouse.y};
            bool inside = previousView.Contains(mouse);
            Vector2 worldMouse = inside ? previousView.World(mouse) : Vector2{};
            if(inside)worldMouse=GetScreenToWorld2D(worldMouse,MakeGameCamera(scene,WORLD_WIDTH,WORLD_HEIGHT));
            auto scriptInput = CaptureScriptInput(worldMouse, inside && !scriptConsoleOpen,
                !ImGui::GetIO().WantTextInput);
            if (scriptReload) { scriptReload=false; scriptRuntime.Start(scene,projectRoot,scriptInput); }
            if (!paused && !endless.dead) scriptRuntime.Update(dt,scriptInput);
        }
        if (playing && !paused && !endless.dead) {
            float direction = 0;
            if (IsWindowFocused()) {
                if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) direction -= 1;
                if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) direction += 1;
                if (IsKeyPressed(KEY_SPACE)) jumpRequested = true;
            } else jumpRequested = false;
            accumulator += dt;
            while (accumulator >= fixedStep) {
                endless.Generate(scene);
                UpdatePhysics(scene, fixedStep, {direction, jumpRequested});
                scriptRuntime.AfterPhysics(scene);
                endless.AfterPhysics(scene);
                jumpRequested = false; accumulator -= fixedStep;
                if(endless.dead){accumulator=0;break;}
            }
            for (auto& [id, body] : scene.bodies) {
                auto& t = scene.transforms.at(id);
                if (endless.active && id==endless.player)continue;
                if (scene.controllers.count(id) && body.type == BodyType::Dynamic && (t.position.y > WORLD_HEIGHT+120 || t.position.x > WORLD_WIDTH+120 || t.position.x+t.size.x < -120 || t.position.y+t.size.y < -120)) {
                    if (original.Exists(id)) t = original.transforms.at(id);
                    body.velocity = {0,0}; body.grounded = false;
                }
            }
            UpdateAnimations(scene, library, dt, true);
        } else if (!playing && previewAnimations) UpdateAnimations(scene, library, dt, false);
        BeginTextureMode(viewport);
        if(playing) BeginMode2D(MakeGameCamera(scene,WORLD_WIDTH,WORLD_HEIGHT));
        RenderScene(scene, library, background, grid, !playing, selected);
        if(playing){EndMode2D();scriptRuntime.DrawHUD();
            if(endless.active){std::string score="NOVA2D | COINS: "+std::to_string(endless.score);
                DrawRectangle(8,8,380,64,Fade(BLACK,.7f));DrawText(score.c_str(),16,14,22,WHITE);
                DrawText(endless.dead?"GAME OVER - R to restart":"A/D: move | SPACE: jump | R: restart",16,42,16,WHITE);}}
        if(playing)scriptRuntime.UpdateAudio(paused);
        EndTextureMode();
        BeginDrawing(); ClearBackground(BLACK); rlImGuiBegin();
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight())});
        ImGui::Begin("Nova2D", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
        ImGui::Text("NOVA2D v0.3 | %s / %s",projectName.c_str(),sceneName.c_str());
        ImGui::SameLine(); Nova::Editor::DrawPluginToggle();
        ImGui::BeginDisabled(playing);
        if(ImGui::Button("Save Scene")) saveCurrent();ImGui::SameLine();
        if(ImGui::Button("Menu")) {
            if(saveCurrent()) manager=true;
            else ImGui::OpenPopup("Cannot save scene");
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Save the current scene and return to the main menu.");
        if(ImGui::BeginPopupModal("Cannot save scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextWrapped("%s", status.c_str());
            ImGui::TextWrapped("Return to the main menu without saving? Unsaved changes will be lost.");
            if(ImGui::Button("Discard changes & Menu")) { manager=true; ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if(ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(std::min(320.0f,std::max(110.0f,ImGui::GetContentRegionAvail().x-95.0f)));
        if(ImGui::BeginCombo("Open scene",sceneName.c_str())) {
            for(const auto& name:ListNames(projectRoot/"Scenes",false))
                if(ImGui::Selectable(name.c_str(),name==sceneName)) switchScene(name,false);
            ImGui::EndCombo();
        }
        ImGui::SetNextItemWidth(180);ImGui::InputTextWithHint("##newscene","New scene name",newScene,sizeof(newScene));ImGui::SameLine();
        ImGui::BeginDisabled(!ValidName(newScene));
        if(ImGui::Button("New blank scene")) {switchScene(newScene,true);}
        ImGui::EndDisabled();
        if(!playing && (IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_S)) saveCurrent();
        ImGui::EndDisabled();
        ImGui::Separator();
        ImGui::BeginDisabled(playing);
        if (ImGui::Button("Play", {66,28})) { original = scene; playing = true; paused = false; drag = Drag::None; accumulator = 0; jumpRequested = false; scriptReload=false; endless.Start(scene,WORLD_WIDTH,WORLD_HEIGHT,status); scriptRuntime.Start(scene,projectRoot); }
        ImGui::EndDisabled(); ImGui::SameLine(); ImGui::BeginDisabled(!playing);
        if (ImGui::Button(paused ? "Resume" : "Pause", {68,28})) { paused = !paused; jumpRequested = false; }
        ImGui::SameLine();
        if (ImGui::Button("Stop", {66,28})) { scriptRuntime.Stop(); scriptReload=false; scene = original; endless.Reset(); playing = paused = false; accumulator = 0; jumpRequested = false; drag = Drag::None; }
        ImGui::EndDisabled(); ImGui::SameLine(); ImGui::Text("%s | %d FPS", playing ? (paused ? "PAUSED" : "PLAY MODE") : "EDIT MODE", GetFPS());
        Nova::Editor::DrawScriptToolbar(scriptRuntime,scriptConsoleOpen,scriptReload,playing);
        displayLayout.DrawToolbar();
        ImGui::Separator();
        const ImVec2 layoutArea=ImGui::GetContentRegionAvail();
        const auto panels=Nova::Editor::ComputeDisplayPanels(layoutArea.x,layoutArea.y,style.ItemSpacing.y,displayLayout.Focus());
        float top=panels.sceneHeight;
        if(!displayLayout.Focus()) {
        ImGui::BeginChild("Hierarchy", {panels.hierarchy,top}, ImGuiChildFlags_Borders);
        ImGui::TextUnformatted("SCENE HIERARCHY"); ImGui::Separator(); ImGui::BeginDisabled(playing);
        if (ImGui::Button("+ Empty Object", {-1,26})) selected=scene.CreateEmpty("Empty Object",{350,150});
        if (ImGui::Button("+ Sprite Object", {-1,26})) selected = scene.Create("New Object", {350,150}, {50,50}, ORANGE);
        if (ImGui::Button("+ Platform", {-1,26})) selected = AddPlatform(scene, "New Platform", {350,250}, {150,25});
        if (ImGui::Button("+ Player", {-1,26})) selected = AddCharacter(scene, false, {100,250});
        if (ImGui::Button("+ Bird", {-1,26})) selected = AddCharacter(scene, true, {140,180});
        if (ImGui::Button("+ Background", {-1,26})) { selected = scene.Create("Background", {0,0}, {960,540}, Color{50,75,100,255}); scene.sprites[selected].layer = -100; scene.sprites[selected].preserveAspect=false; }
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
            if (ImGui::Selectable(name.c_str(),selected==id)) {selected=id;drag=Drag::None;}
            previousHierarchy[id]={ImGui::GetItemRectMin(),ImGui::GetItemRectMax()};
            if (!playing) if (int asset=AssetPayload()) {AssignAsset(scene,id,asset,library,false);selected=id;drag=Drag::None;status="Texture attached to "+name;}
            ImGui::PopID();
        }
        ImGui::Separator(); ImGui::BeginDisabled(playing || !scene.Exists(selected));
        if(ImGui::Button("Duplicate selected",{-1,26})) {selected=scene.Duplicate(selected);drag=Drag::None;}
        if (ImGui::Button("Delete selected", {-1,26})) { scene.Destroy(selected); selected = 0; drag = Drag::None; }
        ImGui::EndDisabled(); ImGui::Text("Entities: %d", static_cast<int>(scene.names.size()));
        ImGui::EndChild(); ImGui::SameLine();
        } else previousHierarchy.clear();
        float center = displayLayout.Focus()?0.0f:std::max(1.0f, ImGui::GetContentRegionAvail().x - panels.inspector - style.ItemSpacing.x);
        ImGui::BeginChild("Scene", {center,top}, ImGuiChildFlags_Borders);
        ImGui::TextUnformatted(playing ? "GAME VIEW" : "SCENE VIEW");
        if (playing) ImGui::TextDisabled("A/D or arrows: move | SPACE: jump/flap");
        else { ImGui::Checkbox("Grid",&grid); ImGui::SameLine(); ImGui::Checkbox("Preview animations",&previewAnimations);
            ImGui::Checkbox("Always create new sprite on canvas drop",&forceNewSprite);
            ImGui::TextDisabled("Drop on highlighted entity to attach. Enable new sprite to create over a background."); }
        ImGui::Separator();
        ViewRect view;
        ImVec2 avail = ImGui::GetContentRegionAvail();
        if (avail.x > 10 && avail.y > 10) {
            Nova::Editor::DrawCenteredGameTexture(viewport);
            view = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
            if (!playing && view.Valid()) {
                ImVec2 mouse = ImGui::GetIO().MousePos;
                Vector2 p = view.World(mouse);
                const bool hovered = ImGui::IsItemHovered();
                // Show the actual target before a browser thumbnail is released.
                if(const ImGuiPayload* payload=ImGui::GetDragDropPayload()) {
                    if(payload->IsDataType("NOVA_PNG") && view.Contains(mouse)) {
                        Entity target=forceNewSprite?0:TextureTarget(scene,library,p,selected);
                        auto* dl=ImGui::GetWindowDrawList();
                        dl->PushClipRect(view.min,view.max,true);
                        if(target) {
                            auto f=SelectionBounds(scene,target,library);
                            if(Nova::Editor::PhysicalEntity(scene,target))
                                f={scene.Bounds(target),scene.colliders.count(target)?ColliderAngle(scene,target):scene.transforms.at(target).rotation};
                            const float sx=(view.max.x-view.min.x)/WORLD_WIDTH,sy=(view.max.y-view.min.y)/WORLD_HEIGHT;
                            auto screen=[&](Vector2 v){return ImVec2{view.min.x+v.x*sx,view.min.y+v.y*sy};};
                            ImVec2 corners[]={screen(FramePoint(f,0,0)),screen(FramePoint(f,1,0)),screen(FramePoint(f,1,1)),screen(FramePoint(f,0,1))};
                            dl->AddPolyline(corners,4,IM_COL32(100,255,155,255),ImDrawFlags_Closed,3.0f);
                            ImVec2 a=corners[0];
                            std::string label="Attach to: "+scene.names.at(target);
                            dl->AddText({a.x+3,std::max(view.min.y+2,a.y-18)},IM_COL32(100,255,155,255),label.c_str());
                        } else dl->AddText({view.min.x+6,view.min.y+6},IM_COL32(255,230,140,255),"Create new sprite");
                        dl->PopClipRect();
                    }
                }
                if (int asset=CanvasAssetPayload(view)) {Entity target=DropSprite(scene,asset,p,library,forceNewSprite,selected,status);if(target) selected=target;drag=Drag::None;}
                if (hovered && !ImGui::GetDragDropPayload() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    drag = Drag::None;
                    if (scene.Exists(selected)) {
                        auto f=SelectionBounds(scene,selected,library);
                        float tol=12.0f*WORLD_WIDTH/(view.max.x-view.min.x);
                        if(NearGrip(p,RotationGrip(f),tol)) drag=Drag::Rotate;
                        else if(NearGrip(p,FramePoint(f,1,1),tol)) drag=Drag::Resize;
                    }
                    if (drag == Drag::None) {
                        selected=HitSprite(scene,library,p,true);
                        if (selected) drag=Drag::Move;
                    }
                    if (scene.Exists(selected) && drag != Drag::None) {
                        dragStart = p; positionStart = scene.transforms.at(selected).position; sizeStart = scene.transforms.at(selected).size;rotationStart=scene.transforms.at(selected).rotation;
                        resizeStart=SelectionBounds(scene,selected,library);
                    }
                }
                if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) drag = Drag::None;
                else if (scene.Exists(selected) && drag != Drag::None) {
                    auto& t = scene.transforms.at(selected);
                    if (drag == Drag::Move) t.position = {positionStart.x+p.x-dragStart.x, positionStart.y+p.y-dragStart.y};
                    else if(drag==Drag::Rotate){auto c=Center(scene.Bounds(selected));
                        float a=std::atan2(p.y-c.y,p.x-c.x)-std::atan2(dragStart.y-c.y,dragStart.x-c.x);
                        t.rotation=std::remainder(rotationStart+a*57.2957795f,360.f);}
                    else ResizeSelection(scene,selected,library,positionStart,sizeStart,resizeStart,{p.x-dragStart.x,p.y-dragStart.y});
                }
            }
        }
        previousView = view;
        ImGui::EndChild();
        if(!displayLayout.Focus()) {
        ImGui::SameLine();
        ImGui::BeginChild("Inspector", {panels.inspector,top}, ImGuiChildFlags_Borders);
        ImGui::PushItemWidth(std::max(90.0f,ImGui::GetContentRegionAvail().x*0.53f));
        DrawInspector(scene,selected,library,background,playing,chosenAsset,status,projectRoot);
        ImGui::PopItemWidth();
        ImGui::EndChild();
        previousInspector={ImGui::GetItemRectMin(),ImGui::GetItemRectMax()};
        // Asset panel. Thumbnails are stable map entries until the render is complete.
        ImGui::BeginChild("Assets", {0,panels.assets}, ImGuiChildFlags_Borders);
        ImGui::TextUnformatted("ASSET BROWSER | PNG & SPRITE SHEETS"); ImGui::SameLine();
        ImGui::BeginDisabled(playing);
        ImGui::SetNextItemWidth(260);
        ImGui::InputText("##importPath", importPath, sizeof(importPath)); ImGui::SameLine();
        if (ImGui::Button("Import path")) {
            std::string path(importPath);
            if (path.size() >= 2 && path.front() == '"' && path.back() == '"') path = path.substr(1, path.size()-2);
            if (int id=library.Import(fs::u8path(path),status)) chosenAsset=id;
        }
        ImGui::SameLine(); if (ImGui::Button("Refresh")) library.Scan(status);
        ImGui::EndDisabled();
        ImGui::BeginDisabled(playing || !scene.Exists(selected) || !library.Get(chosenAsset));
        if (ImGui::Button("Attach selected PNG to object")) {AssignAsset(scene,selected,chosenAsset,library,false);status="Texture attached to "+scene.names.at(selected);}
        ImGui::EndDisabled(); ImGui::SameLine();
        ImGui::Text("Selected asset: %s",library.Get(chosenAsset)?library.Get(chosenAsset)->name.c_str():"click a thumbnail");
        ImGui::TextWrapped("%s",status.c_str());
        ImGui::Separator();
        ImGui::BeginChild("Thumbnails", {0,0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
        ImGui::BeginDisabled(playing);
        if (library.All().empty()) ImGui::TextDisabled("Drag PNGs from Explorer here, then drag a thumbnail onto the scene or Inspector.");
        for (const auto& [id, asset] : library.All()) {
            ImGui::PushID(id); ImGui::BeginGroup();
            float scale = std::min(80.0f/asset.texture.width, 60.0f/asset.texture.height);
            Vector2 size{std::max(1.0f, asset.texture.width*scale), std::max(1.0f, asset.texture.height*scale)};
            if (rlImGuiImageButtonSize("thumbnail", &asset.texture, size)) chosenAsset=id;
            if (!playing && ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("NOVA_PNG", &id, sizeof(id));
                ImGui::TextUnformatted(asset.name.c_str()); rlImGuiImageSizeV(&asset.texture, size); ImGui::EndDragDropSource();
            }
            ImGui::Text("%s%.18s",chosenAsset==id?"> ":"",asset.name.c_str());
            ImGui::EndGroup(); assetContext.DrawThumbnail(root / "Plugins", id, asset, playing, chosenAsset); ImGui::PopID(); ImGui::SameLine();
        }
        ImGui::EndDisabled(); ImGui::EndChild(); ImGui::EndChild();
        } else previousInspector={};
        assetContext.DrawConfirmation(library, playing || manager);
        Nova::Editor::DrawScriptConsole(scriptRuntime,scriptConsoleOpen);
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
        ImGui::End();
        Nova::Editor::DrawPluginManager(root / "Plugins", IsKeyPressed(KEY_F8));
        rlImGuiEnd(); EndDrawing();
        assetContext.Process(scene, library, projectRoot, playing || manager, chosenAsset, status);
    }
    scriptRuntime.Stop();
    rlImGuiShutdown(); library.Clear(); UnloadRenderTexture(viewport); CloseWindow();
    return 0;
}
