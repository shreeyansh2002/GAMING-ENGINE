#include "Engine/PluginAPI/NovaPluginAPI.hpp"
namespace {
using namespace Nova::Plugins;
void Draw(const HostV1* host) {
    if (!host || host->version != AbiVersion || host->size < sizeof(HostV1)) return;
    static unsigned int clicks = 0;
    host->text("Independent DLL loaded successfully.");
    if (host->button("Test plugin button")) ++clicks;
    if (clicks) host->text("Plugin callback works!");
}
const PluginV1 plugin{AbiVersion, static_cast<std::uint32_t>(sizeof(PluginV1)), "Hello Plugin", "A separate native module for verifying discovery and UI callbacks.", Draw};
}
NOVA_PLUGIN_EXPORT const Nova::Plugins::PluginV1* NovaGetPluginV1() { return &plugin; }
