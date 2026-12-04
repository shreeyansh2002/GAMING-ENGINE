#pragma once
#include <cstdint>

// Versioned native ABI. No STL containers, C++ ownership, or ImGui types cross DLL boundaries.
// Host owns all UI calls. Plugin owns the descriptor and strings for its entire loaded lifetime.
// Callbacks run on the editor thread and must not throw exceptions across the ABI.
namespace Nova::Plugins {
inline constexpr std::uint32_t AbiVersion = 1;
struct HostV1 {
    std::uint32_t version;
    std::uint32_t size;
    void (*text)(const char*);
    int (*button)(const char*);
};
struct PluginV1 {
    std::uint32_t version;
    std::uint32_t size;
    const char* name;
    const char* description;
    void (*draw)(const HostV1*);
};
using GetPluginV1 = const PluginV1* (*)();
}
#if defined(_WIN32)
#define NOVA_PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
#define NOVA_PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif
