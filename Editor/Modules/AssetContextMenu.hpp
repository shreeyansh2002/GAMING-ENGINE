#pragma once
#include "Editor/Modules/PluginManager.hpp"
#include "Engine/Scene/Project.hpp"
#include "imgui.h"
#include <algorithm>
#include <stdexcept>
namespace Nova::Editor {
namespace AssetSafety {
inline void RequireUnused(const Registry& scene, int id, const std::string& name, const fs::path& project) {
    for (const auto& entry : scene.sprites) {
        const auto& s = entry.second;
        if (s.asset == id || std::find(s.sequence.begin(), s.sequence.end(), id) != s.sequence.end())
            throw std::runtime_error("Asset is used in the current scene. Detach it or remove its animation frames, then save.");
    }
    for(const auto& [entity,g]:scene.generators) if(g.platformAsset==id||g.coinAsset==id)
        throw std::runtime_error("Asset is used by the current Endless Generator. Detach it and save first.");
    // Fail closed if any saved scene cannot be inspected. Backups are recoverable from trash.
    for (const auto& file : fs::directory_iterator(project / "Scenes")) {
        auto ext = file.path().extension().u8string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
        if (ext != ".json") continue;
        if (!file.is_regular_file()) throw std::runtime_error("Cannot inspect scene: " + file.path().u8string());
        const auto doc = ReadJson(file.path());
        if (doc.at("format") != "nova2d-scene" || doc.at("version") != 1 || !doc.at("entities").is_array())
            throw std::runtime_error("Unsupported scene: " + file.path().u8string());
        for (const auto& e : doc.at("entities")) {
            if (!e.is_object()) throw std::runtime_error("Invalid saved entity.");
            if(e.contains("endlessGenerator")){const auto& g=e.at("endlessGenerator");
                if(g.at("platformAsset")==name||g.at("coinAsset")==name)
                    throw std::runtime_error("Asset is used by an Endless Generator in saved scene: "+file.path().filename().u8string());}
            if (!e.contains("sprite")) continue;
            const auto& s = e.at("sprite");
            const auto& sequence = s.at("sequence");
            if (!sequence.is_array()) throw std::runtime_error("Invalid saved animation sequence.");
            bool used = s.at("texture").get<std::string>() == name;
            for (const auto& frame : sequence) if (frame.get<std::string>() == name) used = true;
            if (used) throw std::runtime_error("Asset is used in saved scene: " + file.path().filename().u8string() + ". Detach it and save first.");
        }
    }
}
inline fs::path MoveUnusedToTrash(const fs::path& path, const fs::path& project) {
    const auto root = fs::canonical(project);
    const auto imported = root / "Assets" / "Imported";
    if (fs::canonical(imported) != imported || !fs::is_regular_file(fs::symlink_status(path)))
        throw std::runtime_error("Unsafe imported asset path. No file moved.");
    const auto source = fs::canonical(path);
    auto ext = source.extension().u8string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    if (source.parent_path() != imported || source.filename() != path.filename() || ext != ".png")
        throw std::runtime_error("Only project-owned imported PNGs may be moved.");
    const auto trash = root / ".AssetTrash";
    fs::create_directory(trash);
    if (!fs::is_directory(trash) || fs::canonical(trash) != trash)
        throw std::runtime_error("Unsafe trash directory. No file moved.");
    auto destination = trash / source.filename();
    for (int suffix = 2; fs::exists(fs::symlink_status(destination)); ++suffix) {
        if (suffix > 100000) throw std::runtime_error("No unique trash filename available.");
        destination = trash / fs::u8path(source.stem().u8string() + "_" + std::to_string(suffix) + source.extension().u8string());
    }
    fs::rename(source, destination);
    return destination;
}
}
class AssetContextMenu {
    int pending = 0, queued = 0;
    bool open = false;
    static void RequestTrash(void* user, int id) {
        auto& self = *static_cast<AssetContextMenu*>(user);
        self.pending = id; self.open = true;
    }
public:
    void Reset() { pending = queued = 0; open = false; }
    void DrawThumbnail(const fs::path& plugins, int id, const ImageAsset& asset, bool playing, int& chosen) {
        // Called after EndGroup, while the unique thumbnail ID is still active.
        if (!playing && ImGui::BeginPopupContextItem("NovaAssetActions", ImGuiPopupFlags_MouseButtonRight)) {
            chosen = id;
            ImGui::TextUnformatted(asset.name.c_str());
            ImGui::Separator();
            DrawAssetActions(plugins, id, asset.name.c_str(), this, RequestTrash);
            ImGui::EndPopup();
        }
    }
    void DrawConfirmation(const AssetLibrary& library, bool unavailable) {
        if (open) { ImGui::OpenPopup("Delete imported asset?"); open = false; }
        if (ImGui::BeginPopupModal("Delete imported asset?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            const auto* asset = library.Get(pending);
            if (!asset || unavailable) { pending = 0; ImGui::CloseCurrentPopup(); }
            else {
                ImGui::TextUnformatted(asset->name.c_str());
                ImGui::TextWrapped("Move this imported PNG to project trash? Original external files are not affected.");
                ImGui::TextWrapped("Assets referenced by any saved scene or animation cannot be removed.");
                if (ImGui::Button("Move to trash")) { queued = pending; pending = 0; ImGui::CloseCurrentPopup(); }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) { pending = 0; ImGui::CloseCurrentPopup(); }
            }
            ImGui::EndPopup();
        }
    }
    void Process(Registry& scene, AssetLibrary& library, const fs::path& project, bool unavailable, int& chosen, std::string& status) {
        if (!queued) return;
        const int id = queued; queued = 0;
        try {
            const auto* asset = library.Get(id);
            if (unavailable || !asset) throw std::runtime_error("No editable asset selected.");
            AssetSafety::RequireUnused(scene, id, asset->name, project);
            auto destination = AssetSafety::MoveUnusedToTrash(asset->path, project);
            // No GPU resources are freed until the frame's ImGui draw data has been submitted.
            library.ForgetImportedTexture(id);
            if (chosen == id) chosen = 0;
            status = "Asset removed. Recover from: " + destination.u8string();
        } catch (const std::exception& e) { status = std::string("Delete blocked: ") + e.what(); }
    }
};
}
