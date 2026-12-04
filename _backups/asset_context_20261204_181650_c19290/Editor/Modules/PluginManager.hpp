#pragma once
#include <filesystem>
namespace Nova::Editor {
void DrawPluginToggle();
void DrawPluginManager(const std::filesystem::path& directory, bool togglePressed);
}
