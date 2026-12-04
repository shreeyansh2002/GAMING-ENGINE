#include "Editor/Modules/PluginManager.hpp"
#include "Engine/PluginAPI/NovaPluginAPI.hpp"
#include "Engine/PluginAPI/NovaAssetActionAPI.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "imgui.h"
#include <algorithm>
#include <cctype>
#include <exception>
#include <string>
#include <vector>

// Keep Win32 headers out of raylib translation units (both declare names such as CloseWindow).
namespace Nova::Editor {
namespace {
namespace fs = std::filesystem;
using namespace Nova::Plugins;
struct Entry {
    fs::path path;
    HMODULE handle;
    const PluginV1* api;
    bool enabled = true;
};
struct State {
    bool open = false;
    bool scanned = false;
    std::vector<Entry> entries;
    std::vector<std::string> errors;
    ~State() {
        // No unloading while UI callbacks are running. Process exit only.
        for (auto& entry : entries) FreeLibrary(entry.handle);
    }
};
State& Manager() { static State state; return state; }
void HostText(const char* value) { ImGui::TextUnformatted(value ? value : ""); }
int HostButton(const char* label) { return label && ImGui::Button(label) ? 1 : 0; }
const HostV1 host{AbiVersion, static_cast<std::uint32_t>(sizeof(HostV1)), HostText, HostButton};

void Discover(const fs::path& directory) {
    auto& s = Manager();
    s.scanned = true;
    s.errors.clear();
    try {
        const auto root = fs::absolute(directory).lexically_normal();
        fs::create_directories(root);
        for (const auto& file : fs::directory_iterator(root)) {
            if (!file.is_regular_file()) continue;
            const auto path = file.path().lexically_normal();
            auto extension = path.extension().u8string();
            std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
            if (extension != ".dll") continue;
            if (std::any_of(s.entries.begin(), s.entries.end(), [&](const Entry& e){ return e.path == path; })) continue;
            HMODULE library = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
            if (!library) {
                const auto error = GetLastError();
                s.errors.push_back(path.filename().u8string() + ": DLL load failed (Windows error " + std::to_string(error) + ").");
                continue;
            }
            auto query = reinterpret_cast<GetPluginV1>(GetProcAddress(library, "NovaGetPluginV1"));
            const PluginV1* api = query ? query() : nullptr;
            if (!api || api->version != AbiVersion || api->size < sizeof(PluginV1) || !api->name || !api->draw) {
                FreeLibrary(library);
                s.errors.push_back(path.filename().u8string() + ": missing or incompatible Nova2D plugin ABI v1.");
                continue;
            }
            s.entries.push_back({path, library, api, true});
        }
    } catch (const std::exception& ex) {
        s.errors.push_back(std::string("Plugin discovery failed: ") + ex.what());
    }
}
}

void DrawPluginToggle() {
    if (ImGui::Button("Plugins (F8)")) Manager().open = !Manager().open;
}
void DrawPluginManager(const fs::path& directory, bool togglePressed) {
    auto& s = Manager();
    if (togglePressed) s.open = !s.open;
    if (!s.open) return;
    if (!s.scanned) Discover(directory);
    ImGui::SetNextWindowSize(ImVec2(480, 380), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Nova2D Plugin Manager", &s.open)) {
        ImGui::TextUnformatted("Native editor plugin API v1");
        ImGui::TextWrapped("Only install trusted DLLs. New DLLs can be discovered without rebuilding the editor. Restart Nova2D to replace loaded DLLs.");
        if (ImGui::Button("Discover new plugins")) Discover(directory);
        ImGui::SameLine();
        ImGui::Text("Loaded: %d", static_cast<int>(s.entries.size()));
        if (s.entries.empty()) ImGui::TextDisabled("No compatible plugins loaded.");
        for (auto& entry : s.entries) {
            ImGui::PushID(entry.path.u8string().c_str());
            ImGui::Separator();
            ImGui::Checkbox("Enabled", &entry.enabled);
            ImGui::SameLine();
            ImGui::TextUnformatted(entry.api->name);
            if (entry.api->description) ImGui::TextWrapped("%s", entry.api->description);
            if (entry.enabled) entry.api->draw(&host);
            ImGui::PopID();
        }
        if (!s.errors.empty()) {
            ImGui::Separator();
            ImGui::TextUnformatted("Plugin load errors:");
            for (const auto& message : s.errors) ImGui::TextWrapped("%s", message.c_str());
        }
    }
    ImGui::End();
}
void DrawAssetActions(const std::filesystem::path& directory, int id, const char* name, void* user, void (*requestTrash)(void*, int)) {
    auto& s = Manager();
    if (!s.scanned) Discover(directory);
    bool available = false;
    for (auto& entry : s.entries) {
        if (!entry.enabled) continue;
        auto query = reinterpret_cast<Nova::Plugins::GetAssetActionV1>(GetProcAddress(entry.handle, "NovaGetAssetActionV1"));
        if (!query) continue;
        const auto* action = query();
        if (!action || action->version != Nova::Plugins::AbiVersion || action->size < sizeof(Nova::Plugins::AssetActionV1) || !action->label || !action->invoke) continue;
        available = true;
        ImGui::PushID(entry.path.u8string().c_str());
        if (ImGui::MenuItem(action->label)) {
            const Nova::Plugins::AssetContextV1 context{Nova::Plugins::AbiVersion, sizeof(Nova::Plugins::AssetContextV1), id, name, user, requestTrash};
            action->invoke(&context);
        }
        ImGui::PopID();
    }
    if (!available) ImGui::TextDisabled("No enabled asset actions. Open Plugins (F8) to discover or enable plugins.");
}
}
