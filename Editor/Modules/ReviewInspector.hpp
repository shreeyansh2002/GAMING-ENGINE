#pragma once
#include "Engine/ECS/Registry.hpp"
#include "imgui.h"
#include <algorithm>
namespace Nova::Editor {
inline void AddCameraOption(Registry& scene,Entity selected){if(!scene.cameras.count(selected)&&ImGui::Selectable("Camera 2D"))scene.cameras[selected]={};}
inline void DrawCameraInspector(Registry& scene,Entity selected){
    auto it=scene.cameras.find(selected);if(it==scene.cameras.end())return;
    if(!ImGui::CollapsingHeader("Camera 2D",ImGuiTreeNodeFlags_DefaultOpen))return;
    auto& c=it->second;ImGui::Checkbox("Camera enabled",&c.enabled);ImGui::Checkbox("Follow vertical movement",&c.followY);
    ImGui::DragFloat("Camera zoom",&c.zoom,.02f,.1f,8);c.zoom=std::clamp(c.zoom,.1f,8.f);
    ImGui::DragFloat("Camera rotation",&c.rotation,1,-360,360);c.rotation=std::clamp(c.rotation,-360.f,360.f);
    ImGui::DragFloat2("Camera offset",&c.offset.x,1,-10000,10000);c.offset.x=std::clamp(c.offset.x,-10000.f,10000.f);c.offset.y=std::clamp(c.offset.y,-10000.f,10000.f);
    const char* label=c.follow&&scene.Exists(c.follow)?scene.names.at(c.follow).c_str():"This entity";
    if(ImGui::BeginCombo("Follow",label)){if(ImGui::Selectable("This entity",!c.follow))c.follow=0;for(const auto& [id,name]:scene.names){ImGui::PushID(static_cast<int>(id));if(ImGui::Selectable(name.c_str(),c.follow==id))c.follow=id;ImGui::PopID();}ImGui::EndCombo();}
    ImGui::TextWrapped("Camera affects Play mode. If several cameras are enabled, the first entity ID is used.");
    if(ImGui::Button("Remove Camera 2D",{-1,0}))scene.cameras.erase(it);
}
}
