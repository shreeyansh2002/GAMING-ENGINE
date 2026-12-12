#include "Editor/Modules/PluginManager.hpp"
#include "Engine/PluginAPI/NovaPluginAPI.hpp"
#include "Engine/PluginAPI/NovaAssetActionAPI.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif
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
#ifdef _WIN32
using Handle=HMODULE;
static Handle Open(const fs::path& path) {
    return LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
}
static void Release(Handle h) { FreeLibrary(h); }
template<class T> T Symbol(Handle h,const char* name) {
    return reinterpret_cast<T>(GetProcAddress(h,name));
}
#else
using Handle=void*;
static Handle Open(const fs::path& path) { return dlopen(path.c_str(),RTLD_NOW|RTLD_LOCAL); }
static void Release(Handle h) { dlclose(h); }
template<class T> T Symbol(Handle h,const char* name) { return reinterpret_cast<T>(dlsym(h,name)); }
#endif
struct Entry {
    fs::path path;
    Handle handle;
    const PluginV1* api;
    const AssetActionV1* action;
    void (*shutdown)();
    bool enabled=true;
    void Unload() {
        if(!handle) return;
        try { if(shutdown) shutdown(); } catch(...) {}
        Release(handle);
        handle=nullptr;
        api=nullptr;
        action=nullptr;
        shutdown=nullptr;
        enabled=false;
    }
};
struct State {
    bool open = false;
    bool scanned = false;
    std::vector<Entry> entries;
    std::vector<std::string> errors;
};
State& Manager() { static State state; return state; }
void HostText(const char* value) { ImGui::TextUnformatted(value ? value : ""); }
int buttonIndex=0;
int HostButton(const char* label) {
    ImGui::PushID(buttonIndex++);
    bool pressed=ImGui::Button(label && *label ? label : "##button");
    ImGui::PopID();
    return pressed;
}
const HostV1 host{AbiVersion, static_cast<std::uint32_t>(sizeof(HostV1)), HostText, HostButton};

bool Load(Entry& entry) {
    entry.handle=Open(entry.path);
    if (!entry.handle) return false;
    try {
        auto query=Symbol<GetPluginV1>(entry.handle,"NovaGetPluginV1");
        auto api=query?query():nullptr;
        if(api && api->version==AbiVersion && api->size>=sizeof(PluginV1) && api->name && api->draw) {
            entry.api=api;
            entry.shutdown=Symbol<void(*)()>(entry.handle,"NovaShutdown");
            auto action=Symbol<GetAssetActionV1>(entry.handle,"NovaGetAssetActionV1");
            auto a=action?action():nullptr;
            if(a && a->version==AbiVersion && a->size>=sizeof(AssetActionV1) && a->label && a->invoke)
                entry.action=a;
            entry.enabled=true;
            return true;
        }
    } catch(...) {}
    entry.Unload();
    return false;
}
void Discover(const fs::path& directory) {
    auto& s=Manager();
    s.scanned=true;
    s.errors.clear();
    try {
        auto root=fs::absolute(directory).lexically_normal();
        if(fs::is_symlink(root) || !fs::is_directory(root)) return;
        for(const auto& file:fs::directory_iterator(root)) {
            if (!fs::is_regular_file(file.symlink_status())) continue;
            auto path=file.path();
            if(path.extension()!=NOVA_PLUGIN_SUFFIX) continue;
            if(std::any_of(s.entries.begin(),s.entries.end(),[&](const Entry& e){return e.path==path;})) continue;
            s.entries.push_back({path,nullptr,nullptr,nullptr,nullptr,false});
            if(path.stem()=="AssetContextMenu" || path.stem()=="HelloPlugin")
                if(!Load(s.entries.back())) s.errors.push_back("Cannot load "+path.filename().u8string());
        }
    } catch(const std::exception& ex) { s.errors.push_back(ex.what()); }
}
}
bool BundledPluginsReady() {
    bool hello=false,asset=false;
    for (const auto& entry:Manager().entries) {
        if(entry.enabled && entry.path.stem()=="HelloPlugin") hello=true;
        if(entry.enabled && entry.path.stem()=="AssetContextMenu" && entry.action) asset=true;
    }
    return hello && asset;
}
void ShutdownPlugins() {
    auto& s=Manager();
    for(auto& entry:s.entries) entry.Unload();
    s.entries.clear();
    s.scanned=false;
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
        ImGui::TextWrapped("Enable only trusted native modules. Disable a module to unload it before rebuilding.");
        if (ImGui::Button("Discover new plugins")) Discover(directory);
        ImGui::SameLine();
        ImGui::Text("Discovered: %d", static_cast<int>(s.entries.size()));
        if (s.entries.empty()) ImGui::TextDisabled("No compatible plugins loaded.");
        for (auto& entry : s.entries) {
            ImGui::PushID(entry.path.u8string().c_str());
            ImGui::Separator();
            bool enabled=entry.enabled;
            if(ImGui::Checkbox("Enabled",&enabled)) {
                if(!enabled) entry.Unload();
                else if(!Load(entry)) s.errors.push_back("Cannot load "+entry.path.filename().u8string());
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(entry.enabled?entry.api->name:entry.path.filename().u8string().c_str());
            if(entry.enabled) {
                if(entry.api->description) ImGui::TextWrapped("%s",entry.api->description);
                buttonIndex=0;
                try { entry.api->draw(&host); }
                catch(...) { entry.Unload(); s.errors.push_back("Plugin draw failed."); }
            }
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
        auto action=entry.action;
        if(!action) continue;
        available = true;
        ImGui::PushID(entry.path.u8string().c_str());
        if (ImGui::MenuItem(action->label)) {
            const Nova::Plugins::AssetContextV1 context{Nova::Plugins::AbiVersion, sizeof(Nova::Plugins::AssetContextV1), id, name, user, requestTrash};
            try { action->invoke(&context); } catch(...) { entry.Unload(); s.errors.push_back("Asset action failed."); }
        }
        ImGui::PopID();
    }
    if (!available) ImGui::TextDisabled("No enabled asset actions. Open Plugins (F8) to discover or enable plugins.");
}
}
