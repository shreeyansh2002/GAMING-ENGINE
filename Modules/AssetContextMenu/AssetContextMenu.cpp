#include "Engine/PluginAPI/NovaAssetActionAPI.hpp"
namespace {
using namespace Nova::Plugins;
void Draw(const HostV1* h) {
    if (h && h->version == AbiVersion && h->size >= sizeof(HostV1))
        h->text("Right-click an imported PNG or sprite sheet to move it to project trash.");
}
void Invoke(const AssetContextV1* c) {
    if (c && c->version == AbiVersion && c->size >= sizeof(AssetContextV1) && c->requestTrash)
        c->requestTrash(c->user, c->assetId);
}
const PluginV1 plugin{AbiVersion, sizeof(PluginV1), "Asset Context Menu", "Safe asset deletion", Draw};
const AssetActionV1 action{AbiVersion, sizeof(AssetActionV1), "Delete asset...", Invoke};
}
NOVA_PLUGIN_EXPORT const Nova::Plugins::PluginV1* NovaGetPluginV1() { return &plugin; }
NOVA_PLUGIN_EXPORT const Nova::Plugins::AssetActionV1* NovaGetAssetActionV1() { return &action; }
