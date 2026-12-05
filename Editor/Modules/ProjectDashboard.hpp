#pragma once
#include "Engine/Scene/Project.hpp"
#include "Editor/Modules/PluginManager.hpp"
#include "imgui.h"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

namespace Nova::Editor {
namespace ProjectManagement {
// All operations are restricted to immediate project directories under Games.
inline bool ExistsEntry(const fs::path& path) {
    return fs::exists(fs::symlink_status(path));
}
inline fs::path DirectDirectory(const fs::path& parent, const fs::path& name) {
    const auto path = parent / name;
    if (!fs::is_directory(fs::symlink_status(path)) || fs::canonical(path) != path)
        throw std::runtime_error("Unsafe or missing directory: " + path.u8string());
    return path;
}
inline fs::path ProjectsDirectory(const fs::path& projects) {
    return DirectDirectory(fs::canonical(projects.parent_path()), projects.filename());
}
inline fs::path ProjectDirectory(const fs::path& projects, const std::string& name) {
    if (!ValidName(name)) throw std::runtime_error("Invalid project name.");
    const auto path = DirectDirectory(ProjectsDirectory(projects), fs::u8path(name));
    if (name != "ForestAdventure" && !fs::is_regular_file(fs::symlink_status(path / "project.json")))
        throw std::runtime_error("Not a recognized Nova2D project.");
    return path;
}
inline void EditProject(const fs::path& projects, const std::string& oldName,
                        const std::string& newName, const std::string& openingScene) {
    if (!ValidName(newName)) throw std::runtime_error("Use 1-80 letters, digits, spaces, hyphens or underscores.");
    const auto source = ProjectDirectory(projects, oldName);
    if (!fs::is_regular_file(fs::symlink_status(source / "project.json")))
        throw std::runtime_error("Initialize this project before editing it.");
    auto manifest = ReadJson(source / "project.json");
    if (manifest.at("format") != "nova2d-project" || manifest.at("version") != 1)
        throw std::runtime_error("Unsupported project format.");
    if (!fs::is_regular_file(fs::symlink_status(ScenePath(source, openingScene))))
        throw std::runtime_error("Choose an existing scene to open.");
    // Preserve unknown metadata. Existing scenes refer to assets by filename, not absolute paths.
    manifest["name"] = newName;
    manifest["lastScene"] = openingScene;
    const auto destination = source.parent_path() / fs::u8path(newName);
    const bool renamed = oldName != newName;
    if (renamed) {
        if (ExistsEntry(destination))
            throw std::runtime_error("A project with that name already exists (case-only renames are not supported).");
        fs::rename(source, destination);
    }
    try {
        // Reject redirected metadata files before writing (including temporary and backup files).
        for (const char* file : {"project.json", "project.json.tmp", "project.json.bak"}) {
            const auto p = destination / file;
            if (ExistsEntry(p) && (!fs::is_regular_file(fs::symlink_status(p)) || fs::canonical(p) != p))
                throw std::runtime_error("Unsafe project metadata path.");
        }
        WriteJson(destination / "project.json", manifest);
    } catch (...) {
        if (renamed) {
            std::error_code ec;
            fs::rename(destination, source, ec);
            if (ec) throw std::runtime_error("Project edit failed and folder rollback failed. Project is at: " + destination.u8string());
        }
        throw;
    }
}
inline fs::path TrashProject(const fs::path& projects, const std::string& name) {
    const auto source = ProjectDirectory(projects, name);
    const auto root = source.parent_path().parent_path();
    // Keep deleted projects out of the active Games list and the existing ignored backup directory.
    fs::create_directory(root / "_backups");
    const auto backups = DirectDirectory(root, "_backups");
    fs::create_directory(backups / "ProjectTrash");
    const auto trash = DirectDirectory(backups, "ProjectTrash");
    auto destination = trash / fs::u8path(name);
    for (int suffix = 2; ExistsEntry(destination); ++suffix) {
        if (suffix > 100000) throw std::runtime_error("No unique project trash folder available.");
        destination = trash / fs::u8path(name + "_deleted_" + std::to_string(suffix));
    }
    // Same-volume directory move: no recursive removal, no file copying or overwriting.
    fs::rename(source, destination);
    return destination;
}
} // namespace ProjectManagement

class ProjectDashboard {
    char newName[81]{}, filter[81]{}, editedName[81]{};
    std::string editTarget, deleteTarget, openingScene;
    std::vector<std::string> scenes;
    std::string dialogError;
    static void Module(const char* name, const char* description) {
        ImGui::TextUnformatted(name);
        ImGui::TextDisabled("%s", description);
        ImGui::Separator();
    }
public:
    void Draw(const fs::path& projects, std::string& requested, bool& create, std::string& status) {
        ImGui::TextUnformatted("NOVA2D  |  MAIN MENU");
        ImGui::Separator();
        ImGui::TextWrapped("Manage independent games, saved scenes and engine extensions.");
        ImGui::TextWrapped("Projects: %s", projects.u8string().c_str());
        ImGui::TextWrapped("%s", status.c_str());
        if (!ImGui::BeginTabBar("MainMenuTabs")) return;
        if (ImGui::BeginTabItem("Projects")) {
            ImGui::SetNextItemWidth(320);
            ImGui::InputTextWithHint("##newProject", "New project name", newName, sizeof(newName));
            ImGui::SameLine();
            ImGui::BeginDisabled(!ValidName(newName));
            if (ImGui::Button("+ Create New Project")) { requested = newName; create = true; }
            ImGui::EndDisabled();
            if (newName[0] && !ValidName(newName)) ImGui::TextDisabled("Use letters, digits, spaces, hyphens or underscores.");
            ImGui::SetNextItemWidth(320);
            ImGui::InputTextWithHint("##filterProjects", "Search projects", filter, sizeof(filter));
            ImGui::Separator();
            bool edit = false, remove = false;
            ImGui::BeginChild("ProjectList", {0,0}, ImGuiChildFlags_Borders);
            bool found = false;
            for (const auto& name : ListNames(projects, true)) {
                std::error_code ec;
                const bool ready = fs::is_regular_file(projects / fs::u8path(name) / "project.json", ec);
                if (!ready && name != "ForestAdventure") continue;
                if (filter[0] && name.find(filter) == std::string::npos) continue;
                found = true;
                ImGui::PushID(name.c_str());
                ImGui::TextUnformatted(name.c_str());
                ImGui::TextDisabled("%s", ready ? "Nova2D project" : "Legacy project - initialize before editing");
                if (ImGui::Button(ready ? "Open Project" : "Initialize Project")) { requested = name; create = false; }
                ImGui::SameLine();
                ImGui::BeginDisabled(!ready);
                if (ImGui::Button("Edit Project")) {
                    try {
                        const auto path = ProjectManagement::ProjectDirectory(projects, name);
                        openingScene = LastScene(path);
                        scenes = ListNames(path / "Scenes", false);
                        if (scenes.empty()) throw std::runtime_error("This project has no saved scenes.");
                        if (std::find(scenes.begin(), scenes.end(), openingScene) == scenes.end()) openingScene = scenes.front();
                        editTarget = name;
                        std::snprintf(editedName, sizeof(editedName), "%s", name.c_str());
                        dialogError.clear(); edit = true;
                    } catch (const std::exception& ex) { status = ex.what(); }
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::Button("Delete Project")) { deleteTarget = name; dialogError.clear(); remove = true; }
                ImGui::Separator();
                ImGui::PopID();
            }
            if (!found) ImGui::TextDisabled("No matching projects. Create one above.");
            ImGui::EndChild();
            if (edit) ImGui::OpenPopup("Edit project settings");
            if (remove) ImGui::OpenPopup("Delete project?");
            if (ImGui::BeginPopupModal("Edit project settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::Text("Project: %s", editTarget.c_str());
                ImGui::SetNextItemWidth(320);
                ImGui::InputText("Name", editedName, sizeof(editedName));
                ImGui::SetNextItemWidth(320);
                if (ImGui::BeginCombo("Scene to open", openingScene.c_str())) {
                    for (const auto& scene : scenes) if (ImGui::Selectable(scene.c_str(), scene == openingScene)) openingScene = scene;
                    ImGui::EndCombo();
                }
                ImGui::TextWrapped("Renaming keeps all assets, scenes and scripts. The selected scene opens next time.");
                if (!dialogError.empty()) ImGui::TextWrapped("%s", dialogError.c_str());
                ImGui::BeginDisabled(!ValidName(editedName));
                if (ImGui::Button("Save Changes")) {
                    try {
                        ProjectManagement::EditProject(projects, editTarget, editedName, openingScene);
                        status = "Updated project: " + std::string(editedName);
                        ImGui::CloseCurrentPopup();
                    } catch (const std::exception& ex) { dialogError = ex.what(); }
                }
                ImGui::EndDisabled(); ImGui::SameLine();
                if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            if (ImGui::BeginPopupModal("Delete project?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::Text("Project: %s", deleteTarget.c_str());
                ImGui::TextWrapped("Move the entire project to recoverable trash? All scenes, assets and scripts move together. Nothing is permanently erased.");
                if (!dialogError.empty()) ImGui::TextWrapped("%s", dialogError.c_str());
                if (ImGui::Button("Move to Project Trash")) {
                    try {
                        auto path = ProjectManagement::TrashProject(projects, deleteTarget);
                        status = "Project moved to: " + path.u8string();
                        ImGui::CloseCurrentPopup();
                    } catch (const std::exception& ex) { dialogError = ex.what(); }
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Engine Modules")) {
            ImGui::TextWrapped("Open a game project to use its editing and runtime tools. Manage native extensions here.");
            DrawPluginToggle();
            ImGui::Separator();
            Module("Scene & Project Management", "Create, open, save and manage scenes.");
            Module("Scene Editor & Inspector", "Objects, components, transforms and environment.");
            Module("Asset Browser & Asset Context Menu", "Import PNGs, sprite sheets, attach assets and manage unused images.");
            Module("Sprite Animation", "Sprite sheets and PNG frame sequences.");
            Module("Physics & Input", "Rigidbody, box collider and optional movement presets.");
            Module("Lua Scripting & Console", "Attach gameplay scripts, play, reload and inspect script errors.");
            ImGui::TextDisabled("Planned: Camera, UI, audio, timeline, tilemaps and standalone export.");
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
};
} // namespace Nova::Editor
