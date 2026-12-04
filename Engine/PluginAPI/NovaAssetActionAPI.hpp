#pragma once
#include <cstdint>
#include "Engine/PluginAPI/NovaPluginAPI.hpp"
namespace Nova::Plugins {
// Optional extension to the existing v1 plugin ABI. No STL or ImGui types cross the DLL boundary.
struct AssetContextV1 {
    std::uint32_t version, size;
    int assetId;
    const char* name;
    void* user;
    void (*requestTrash)(void*, int);
};
struct AssetActionV1 {
    std::uint32_t version, size;
    const char* label;
    void (*invoke)(const AssetContextV1*);
};
using GetAssetActionV1 = const AssetActionV1* (*)();
}
