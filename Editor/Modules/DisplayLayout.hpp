#pragma once
#include "raylib.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>

namespace Nova::Editor {
struct DisplayPanels {
    float hierarchy, inspector, assets, sceneHeight;
};
inline DisplayPanels ComputeDisplayPanels(float width, float height, float gapY, bool focus) {
    width = std::max(1.0f, width);
    height = std::max(1.0f, height);
    if (focus) return {0,0,0,height};
    float left = std::min(std::clamp(width * 0.145f, 155.0f, 280.0f), width * 0.23f);
    float right = std::min(std::clamp(width * 0.24f, 255.0f, 430.0f), width * 0.38f);
    float bottom = std::min(std::clamp(height * 0.24f, 150.0f, 245.0f), height * 0.46f);
    return {left,right,bottom,std::max(1.0f,height-bottom-std::max(0.0f,gapY))};
}
inline ImVec2 FitGameSize(ImVec2 area, float width, float height) {
    if (area.x <= 0 || area.y <= 0 || width <= 0 || height <= 0) return {0,0};
    float scale = std::min(area.x/width,area.y/height);
    return {width*scale,height*scale};
}
// Submit one ImGui image item. Existing hit-testing reads its actual screen rect.
inline void DrawCenteredGameTexture(const RenderTexture2D& target) {
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const ImVec2 size = FitGameSize(available, float(target.texture.width), float(target.texture.height));
    const ImVec2 cursor = ImGui::GetCursorPos();
    ImGui::SetCursorPos({cursor.x+std::max(0.0f,(available.x-size.x)*0.5f),
                        cursor.y+std::max(0.0f,(available.y-size.y)*0.5f)});
    // RenderTexture has a bottom-left origin; flip the V coordinate once.
    ImGui::Image(static_cast<ImTextureID>(target.texture.id),size,{0,1},{1,0});
}
class DisplayLayout {
    bool focus_ = false, requestFocus_ = false, requestFullscreen_ = false;
    int width_ = 0, height_ = 0;
public:
    bool Focus() const { return focus_; }
    bool BeginFrame(bool menu) {
        bool change = false;
        const bool keyFocus = IsWindowFocused() && IsKeyPressed(KEY_F10);
        const bool keyFullscreen = IsWindowFocused() && IsKeyPressed(KEY_F11);
        // Change native window state before starting ImGui's frame.
        if (requestFullscreen_ || keyFullscreen) { ToggleBorderlessWindowed(); change = true; }
        if (menu) { if(focus_) change=true; focus_=false; }
        else if (requestFocus_ || keyFocus) { focus_=!focus_; change=true; }
        requestFocus_=requestFullscreen_=false;
        const int w=GetScreenWidth(), h=GetScreenHeight();
        if (w!=width_ || h!=height_) { width_=w; height_=h; change=true; }
        return change;
    }
    void DrawToolbar() {
        if (ImGui::Button(focus_?"Restore panels (F10)":"Expand view (F10)")) requestFocus_=true;
        ImGui::SameLine();
        if (ImGui::Button(IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)?"Windowed (F11)":"Full screen (F11)")) requestFullscreen_=true;
    }
    void DrawMenuButton() {
        if (ImGui::Button(IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)?"Windowed (F11)":"Full screen (F11)")) requestFullscreen_=true;
        ImGui::Separator();
    }
};
struct ConsoleLayout { ImVec2 size, position, maximum; };
inline ConsoleLayout ComputeConsoleLayout(ImVec2 screen, ImVec2 origin) {
    const float maxW=std::max(1.0f,screen.x-16.0f);
    const float maxH=std::max(1.0f,screen.y-16.0f);
    const float w=std::min(std::clamp(screen.x*0.62f,360.0f,960.0f),maxW);
    const float h=std::min(std::clamp(screen.y*0.30f,170.0f,420.0f),maxH);
    return {{w,h},{origin.x+(screen.x-w)*0.5f,origin.y+std::max(0.0f,screen.y-h-8.0f)},{maxW,maxH}};
}
inline void PrepareResponsiveConsole() {
    const auto* vp = ImGui::GetMainViewport();
    const auto bounds=ComputeConsoleLayout(vp->WorkSize,vp->WorkPos);
    static ImVec2 previous{-1,-1};
    static ImVec2 previousOrigin{-1,-1};
    bool changed = previous.x!=vp->WorkSize.x || previous.y!=vp->WorkSize.y ||
                   previousOrigin.x!=vp->WorkPos.x || previousOrigin.y!=vp->WorkPos.y;
    previous=vp->WorkSize; previousOrigin=vp->WorkPos;
    ImGui::SetNextWindowSizeConstraints({std::min(280.0f,bounds.maximum.x),std::min(110.0f,bounds.maximum.y)},bounds.maximum);
    ImGui::SetNextWindowSize(bounds.size, changed?ImGuiCond_Always:ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(bounds.position, changed?ImGuiCond_Always:ImGuiCond_FirstUseEver);
}
inline void KeepConsoleOnScreen() {
    const auto* vp=ImGui::GetMainViewport();
    const ImVec2 p=ImGui::GetWindowPos(), s=ImGui::GetWindowSize();
    ImVec2 next{std::clamp(p.x,vp->WorkPos.x,vp->WorkPos.x+std::max(0.0f,vp->WorkSize.x-s.x)),
                std::clamp(p.y,vp->WorkPos.y,vp->WorkPos.y+std::max(0.0f,vp->WorkSize.y-s.y))};
    if(next.x!=p.x || next.y!=p.y) ImGui::SetWindowPos(next,ImGuiCond_Always);
}
}
