#include "Engine/Game.hpp"
namespace Nova {
static Vector2 RotateAround(Vector2 p,Vector2 c,float degrees) {
    float a=degrees*DEG2RAD, x=p.x-c.x, y=p.y-c.y;
    return {c.x+x*std::cos(a)-y*std::sin(a),c.y+x*std::sin(a)+y*std::cos(a)};
}
GameInput PollInput() {
    GameInput input;
    if (!IsWindowFocused()) return input;
    if (IsKeyDown(KEY_A)||IsKeyDown(KEY_LEFT)) --input.direction;
    if (IsKeyDown(KEY_D)||IsKeyDown(KEY_RIGHT)) ++input.direction;
    input.jump=IsKeyPressed(KEY_SPACE);
    input.punch=IsKeyDown(KEY_J);
    input.kick=IsKeyDown(KEY_K);
    input.block=IsKeyDown(KEY_L);
    input.restart=IsKeyDown(KEY_R);
    if (IsGamepadAvailable(0)) {
        input.punch |= IsGamepadButtonDown(0,GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
        input.kick |= IsGamepadButtonDown(0,GAMEPAD_BUTTON_RIGHT_FACE_UP);
        input.block |= IsGamepadButtonDown(0,GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
        input.restart |= IsGamepadButtonDown(0,GAMEPAD_BUTTON_MIDDLE_RIGHT);
        float axis=GetGamepadAxisMovement(0,GAMEPAD_AXIS_LEFT_X);
        if (std::abs(axis)>0.2f) input.direction=axis;
        input.jump |= IsGamepadButtonPressed(0,GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    }
    return input;
}
Camera2D GameCamera(const Registry& scene) {
    Camera2D camera{{},{},0,1};
    if(scene.Exists(scene.cameraTarget)) {
        auto r=scene.Bounds(scene.cameraTarget);
        camera.target={r.x+r.width/2,r.y+r.height/2};
        camera.offset={WORLD_WIDTH/2.f,WORLD_HEIGHT/2.f};
    }
    return camera;
}
void NormalizeSprite(SpriteRenderer& s, const ImageAsset* asset) {
    const int w = asset ? asset->texture.width : 1;
    const int h = asset ? asset->texture.height : 1;
    s.columns = std::clamp(s.columns, 1, std::min(128, w));
    s.rows = std::clamp(s.rows, 1, std::min(128, h));
    s.firstFrame = std::clamp(s.firstFrame, 0, s.columns*s.rows-1);
    s.frames = std::clamp(s.frames, 1, s.columns*s.rows-s.firstFrame);
    s.fps = std::clamp(s.fps, 1.0f, 60.0f);
    s.visualScale = std::clamp(s.visualScale, 0.05f, 20.0f);
}
int FrameCount(const SpriteRenderer& s) {
    return s.useSequence && !s.sequence.empty() ? static_cast<int>(s.sequence.size()) : std::max(1,s.frames);
}
FrameView CurrentFrame(const SpriteRenderer& s, const AssetLibrary& library) {
    const int count = FrameCount(s);
    const int index = std::clamp(static_cast<int>(s.elapsed*s.fps+0.0001f),0,count-1);
    if (s.useSequence && !s.sequence.empty()) {
        if (const auto* a = library.Get(s.sequence[index]))
            return {a,{0,0,static_cast<float>(a->texture.width),static_cast<float>(a->texture.height)}};
        return {};
    }
    if (const auto* a = library.Get(s.asset)) {
        int cols = std::clamp(s.columns,1,a->texture.width), rows = std::clamp(s.rows,1,a->texture.height);
        int cell = std::clamp(s.firstFrame+index,0,cols*rows-1);
        float w = static_cast<float>(a->texture.width/cols), h = static_cast<float>(a->texture.height/rows);
        return {a,{(cell%cols)*w,(cell/cols)*h,w,h}};
    }
    return {};
}
Rectangle VisualBounds(Rectangle body, const SpriteRenderer& s, Rectangle source) {
    float w=body.width,h=body.height;
    if (s.preserveAspect && source.width>0 && source.height>0) {
        float fit=std::min(w/source.width,h/source.height);
        w=source.width*fit; h=source.height*fit;
    }
    w*=s.visualScale; h*=s.visualScale;
    // Bottom-center anchor keeps feet on the collision ground; offsets are visual only.
    return {body.x+(body.width-w)*0.5f+s.visualOffset.x,
            body.y+body.height-h+s.visualOffset.y,w,h};
}
Entity HitSprite(const Registry& scene,const AssetLibrary& library,Vector2 p,bool includeBackground) {
    const auto& order=scene.DrawOrder();
    for (auto it=order.rbegin();it!=order.rend();++it) {
        Entity id=*it; const auto& s=scene.sprites.at(id);
        if (!includeBackground && s.layer<0) continue;
        auto body=scene.Bounds(id); auto frame=CurrentFrame(s,library);
        auto v=VisualBounds(body,s,frame.source);
        Vector2 center{v.x+v.width/2,v.y+v.height/2};
        if (CheckCollisionPointRec(RotateAround(p,center,-s.rotation),v)) return id;
    }
    // Transform-only entities can be selected and receive sprites too.
    for(auto it=scene.transforms.rbegin();it!=scene.transforms.rend();++it)
        if(!scene.sprites.count(it->first) && CheckCollisionPointRec(p,scene.Bounds(it->first))) return it->first;
    return 0;
}
void UpdateAnimations(Registry& scene,const AssetLibrary& library,float dt,bool playing) {
    for (auto& [id,s]:scene.sprites) {
        (void)library;
        bool animate=true;
        if (playing && s.animation!=AnimationMode::Always) {
            auto body=scene.bodies.find(id);
            animate=body!=scene.bodies.end() && body->second.type==BodyType::Dynamic &&
                (s.animation==AnimationMode::Moving?std::abs(body->second.velocity.x+body->second.drive)>0.1f:!body->second.grounded);
        }
        int count=FrameCount(s);
        if (animate && count>1) {
            float duration=static_cast<float>(count)/s.fps;
            s.elapsed=s.loop?std::fmod(s.elapsed+dt,duration):std::min(s.elapsed+dt,duration);
        } else s.elapsed=0;
    }
}
void RenderScene(const Registry& scene, const AssetLibrary& library, Color background, bool grid, bool edit, Entity selected, Camera2D camera) {
    ClearBackground(background);
    const auto origin=GetScreenToWorld2D({0,0},camera);
    const Rectangle visible{origin.x,origin.y,WORLD_WIDTH/camera.zoom,WORLD_HEIGHT/camera.zoom};
    auto draw = [&](Entity id) {
        const auto& s = scene.sprites.at(id);
        Rectangle destination = scene.Bounds(id);
        auto frame=CurrentFrame(s,library);
        {
            Rectangle visual=VisualBounds(destination,s,frame.source);
            Rectangle source=frame.source;
            if (s.flipWithDirection && s.facingLeft) source.width=-source.width;
            float angle=s.rotation;
            auto c=scene.controllers.find(id); auto b=scene.bodies.find(id);
            if (!edit && s.tiltWithFlight && c!=scene.controllers.end() && c->second.mode==ControlMode::Flappy && b!=scene.bodies.end())
                angle+=std::clamp(b->second.velocity.y*0.08f,-25.0f,65.0f);
            Vector2 pivot{visual.width/2,visual.height/2};
            visual.x+=pivot.x; visual.y+=pivot.y;
            // A circle around the pivot bounds the sprite even with flight tilt.
            float radius=std::sqrt(pivot.x*pivot.x+pivot.y*pivot.y);
            if(!CheckCollisionCircleRec({visual.x,visual.y},radius,visible)) return;
            if (frame.image) DrawTexturePro(frame.image->texture,source,visual,pivot,angle,s.tint);
            else DrawRectanglePro(visual,pivot,angle,(s.asset || (s.useSequence && !s.sequence.empty())) ? MAGENTA : s.tint);
        }
    };
    const auto& order = scene.DrawOrder();
    // Background layers are drawn first; the editing grid remains visible over them.
    for (Entity id : order) if (scene.sprites.at(id).layer < 0) draw(id);
    if (edit && grid) {
        constexpr Color line{155,170,190,40};
        const float spacing=camera.zoom<0.35f?128.f:32.f;
        for(int i=0;i<=static_cast<int>(visible.width/spacing)+1;++i) {
            float x=(std::floor(origin.x/spacing)+i)*spacing;
            DrawLineV({x,origin.y},{x,origin.y+visible.height},line);
        }
        for(int i=0;i<=static_cast<int>(visible.height/spacing)+1;++i) {
            float y=(std::floor(origin.y/spacing)+i)*spacing;
            DrawLineV({origin.x,y},{origin.x+visible.width,y},line);
        }
    }
    for (Entity id : order) if (scene.sprites.at(id).layer >= 0) draw(id);
    if (edit) for(const auto& [id,t]:scene.transforms)
        if(!scene.sprites.count(id)) DrawRectangleLinesEx(scene.Bounds(id),1,scene.colliders.count(id)?ORANGE:LIGHTGRAY);
    if (edit && scene.Exists(selected)) {
        Rectangle r = scene.Bounds(selected);
        if(scene.sprites.count(selected)) {
            auto frame=CurrentFrame(scene.sprites.at(selected),library);
            auto& sprite=scene.sprites.at(selected);
            auto v=VisualBounds(r,sprite,frame.source);
            Vector2 center{v.x+v.width/2,v.y+v.height/2};
            Vector2 points[]={{v.x,v.y},{v.x+v.width,v.y},{v.x+v.width,v.y+v.height},{v.x,v.y+v.height},{v.x,v.y}};
            for(auto& point:points) point=RotateAround(point,center,sprite.rotation);
            DrawLineStrip(points,5,SKYBLUE);
        }
        DrawRectangleLinesEx(r, 2, scene.colliders.count(selected)?GOLD:LIGHTGRAY);
        float handle = std::min({10.0f, r.width/3, r.height/3});
        DrawRectangleRec({r.x+r.width-handle, r.y+r.height-handle, handle, handle}, GOLD);
        DrawText(scene.names.at(selected).c_str(), static_cast<int>(r.x), std::max(0, static_cast<int>(r.y)-18), 16, RAYWHITE);
    }
}
}
