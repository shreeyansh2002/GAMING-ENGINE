#pragma once
#include "Engine/ECS/Registry.hpp"
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Nova {
struct ScriptInput {
    std::array<bool, 512> down{}, pressed{}, released{};
    std::array<bool, 3> mouseDown{}, mousePressed{}, mouseReleased{};
    Vector2 mouse{};
    bool mouseInView = false;
};
// Capture on the editor thread. Mouse position is already mapped to scene coordinates.
ScriptInput CaptureScriptInput(Vector2 worldMouse, bool inView, bool acceptInput);
class ScriptEngine {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    ScriptEngine();
    ~ScriptEngine();
    ScriptEngine(const ScriptEngine&) = delete;
    ScriptEngine& operator=(const ScriptEngine&) = delete;
    void Start(Registry& scene, const std::filesystem::path& project, const ScriptInput& input = {});
    void Update(float dt, const ScriptInput& input);
    void Stop();
    void AfterPhysics(Registry& scene);
    void UpdateAudio(bool paused);
    void DrawHUD() const;
    const std::array<std::string,4>& HUD() const;
    std::size_t ActiveCount() const;
    const std::vector<std::string>& Logs() const;
    void ClearLogs();
};
}
