#pragma once
#include "Engine/Scripting/ScriptEngine.hpp"
#include "imgui.h"
#include "Editor/Modules/DisplayLayout.hpp"
namespace Nova::Editor {
inline void DrawScriptToolbar(ScriptEngine& scripts, bool& open, bool& reload, bool playing) {
    ImGui::SameLine(); if(ImGui::Button("Lua Console"))open=!open;
    ImGui::SameLine(); ImGui::BeginDisabled(!playing);
    if(ImGui::Button("Reload Lua"))reload=true;
    ImGui::EndDisabled();
    ImGui::SameLine(); ImGui::TextDisabled("Lua: %d",static_cast<int>(scripts.ActiveCount()));
}
inline void DrawScriptConsole(ScriptEngine& scripts,bool& open) {
    if(!open)return;
    PrepareResponsiveConsole();
    if(ImGui::Begin("Lua Console",&open)) {
        KeepConsoleOnScreen();
        if(ImGui::Button("Clear log"))scripts.ClearLogs();
        ImGui::BeginChild("LuaLog",{0,0},ImGuiChildFlags_Borders);
        const bool follow=ImGui::GetScrollY()>=ImGui::GetScrollMaxY()-1;
        for(auto& message:scripts.Logs())ImGui::TextWrapped("%s",message.c_str());
        if(follow)ImGui::SetScrollHereY(1);
        ImGui::EndChild();
    }
    ImGui::End();
}
}
