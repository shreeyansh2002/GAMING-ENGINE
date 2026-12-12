#pragma once
#include "Engine/Physics/Physics.hpp"
#include "Engine/Resources/AssetLibrary.hpp"
#include <memory>
#include "Engine/Audio.hpp"
namespace Nova {
constexpr int WORLD_WIDTH = 960;
constexpr int WORLD_HEIGHT = 540;

struct FrameView { const ImageAsset* image = nullptr; Rectangle source{}; };
void NormalizeSprite(SpriteRenderer& s, const ImageAsset* asset);
int FrameCount(const SpriteRenderer& s);
FrameView CurrentFrame(const SpriteRenderer& s, const AssetLibrary& library);
Rectangle VisualBounds(Rectangle body, const SpriteRenderer& s, Rectangle source);
Entity HitSprite(const Registry& scene,const AssetLibrary& library,Vector2 p,bool includeBackground);
void UpdateAnimations(Registry& scene,const AssetLibrary& library,float dt,bool playing);
void RenderScene(const Registry& scene, const AssetLibrary& library, Color background, bool grid, bool edit, Entity selected, Camera2D camera);

constexpr float FixedStep=1.f/60;
GameInput PollInput();
Camera2D GameCamera(const Registry& scene);
class Scripts {
    struct State;
    std::shared_ptr<State> state;
public:
    Audio audio;
    std::string error;
    void Start(Registry&,const fs::path&);
    void Update(Registry&, GameInput);
    void Draw();
    void Stop() { state.reset(); audio.Stop(); }
};
inline void Tick(Registry& scene,const AssetLibrary& library,Scripts& scripts,GameInput input) {
    scripts.Update(scene,input);
    UpdatePhysics(scene,FixedStep,input);
    UpdateAnimations(scene,library,FixedStep,true);
}
}
