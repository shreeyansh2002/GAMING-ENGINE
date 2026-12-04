#pragma once
#include <filesystem>
namespace Nova::Editor {
void DrawPluginToggle();
void DrawPluginManager(const std::filesystem::path& directory, bool togglePressed);
void DrawAssetActions(const std::filesystem::path& directory, int id, const char* name, void* user, void (*requestTrash)(void*, int));
}
