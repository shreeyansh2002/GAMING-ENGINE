# Nova2D 0.4

A C++17 2D editor and desktop player. Start with **SkySteps** to try a scrolling platformer with scripted respawn, a trigger gate, and a short WAV effect. **ForestAdventure** remains a separate project.

## Stickman Rivals

![Stickman Rivals rooftop arena](Games/StickmanRivals/Assets/Imported/Rooftop.png)

Open **StickmanRivals** and press **Play**, or run `./build/Release/Nova2D_Runtime.exe Games/StickmanRivals`. You control Tide on the left. Win two rounds against Ember by knockout or by having more health when the 60-second clock runs out. Tied rounds replay without awarding a point.

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Move | A/D or arrows | Left stick |
| Jump | Space | Bottom face |
| Quick jab | J | Left face |
| Long kick | K | Top face |
| Guard | Hold L | Right bumper |
| Restart match | R | Start |

Tap once per attack. Kicks reach further and leave a longer opening. Guard reduces damage on the ground. Jump over your opponent to switch sides. The scene's Lua director owns combat, timing, and drawing. Its position records the round score for replay tests. The PNG is an editor preview captured from the game.

## Windows bundle

Extract Nova2D-Windows-x64.zip to a writable folder, run Nova2D_Editor.exe, and open SkySteps or StickmanRivals. The bundle includes both samples. For a standalone run from that folder use `./Nova2D_Runtime.exe Games/SkySteps`. A matching Microsoft Visual C++ x64 runtime may be required. To package a local Release build, run `./Tools/Package.ps1 -Build build` from the repository root.

## Build and test

Use CMake 3.20 or later and a C++17 toolchain. On Windows, run these commands from an x64 Visual Studio Developer PowerShell with Ninja installed. The first configure downloads SHA-256 checked archives for raylib, Dear ImGui, rlImGui, nlohmann/json and Lua. Reuse a populated build directory with `-DFETCHCONTENT_FULLY_DISCONNECTED=ON` for offline work.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DNOVA_GRAPHICS_TESTS=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
.\build\Release\Nova2D_Editor.exe
```

For Visual Studio generators omit `-G Ninja`, build with `--config Release` and pass `-C Release` to CTest. The editor and player live in the configuration folder alongside `Plugins/`. The editor uses an adjacent Games folder if present and falls back to the source tree in development. Use `-DNOVA_SANITIZE=ON` to instrument first-party targets with AddressSanitizer, plus UBSan on GCC or Clang. Graphics tests need an OpenGL display even though their windows are hidden. Leave them off for headless hosts.

## Work in the editor

- Open SkySteps, press Play, move with A/D or the arrows and jump with Space. A gamepad's left stick and bottom face button also work. Stop restores the edit scene. All motion presets currently share input.
- Use the wheel to zoom, middle-drag to pan and F over the viewport to frame a selection. Enable Snap 32 to align movement. Set **Follow with game camera** on one entity to center the game view on it.
- Ctrl+S saves. Ctrl+Z and Ctrl+Y undo and redo scene changes. An asterisk marks unsaved changes. Snapshot history is bounded and resets when opening a different scene. Imports, script file creation and moves to trash are separate filesystem operations.
- Missing images draw in magenta. Restore their original filenames in Assets/Imported and click Refresh. Restore PNG copies an item back from .AssetTrash without overwriting an existing file. The last successful replacement leaves the prior JSON in a sibling .bak file. To recover manually, close the editor, preserve the damaged file separately and copy the backup to the original filename.
- F8 opens native modules. Disable a module before rebuilding it. The optional exported `extern "C" void NovaShutdown()` runs before unload. Keep the binary and plugin directory trusted. The two bundled module names autoload on discovery. Other modules require explicit enabling. Native callbacks run synchronously and have full process access.
- F9 opens the rolling frame-time graph.

## Script a scene

Add a Script attachment, enter a simple filename such as Runner.lua, and choose Create starter Lua file. Edit the file under Scripts and restart Play to reload it. Each enabled entity gets an independent Lua 5.4 state. The editor reports script errors and stops the offending instance.

```lua
function on_start()
    elapsed = 0
end

function on_update(dt)
    elapsed = elapsed + dt
    x = x + 60 * dt
    if jump then play_sound("lift.wav", 0.35) end
end

function on_trigger(other)
    -- Receives the overlapping entity ID on each tick after contact.
end
```

Updates run before physics at 60 Hz. Scripts may change x and y, and vx and vy on bodies. Input supplies direction and jump. Bodies also expose grounded. Controller speed adds to horizontal body velocity. A trigger reports overlap from the previous physics step and does not block motion. Movement uses axis-aligned boxes. Sprite rotation affects artwork and picking only.

Place short WAV effects in Audio. Playback accepts gain from 0 to 1. Use mono or stereo, 8–96 kHz, at most ten seconds and 4 MiB per file. The mixer loads up to 64 clips with a 32 MiB source budget. The last sound requested by each instance in a tick plays. Replaying a clip restarts it.

The optional `on_draw()` callback runs in screen coordinates after scene rendering. Keep simulation changes in `on_update` because headless runs skip drawing. Primitives use 0xRRGGBB colors and include `line(x1,y1,x2,y2,width,color)`, `disc(x,y,radius,color)`, `rect(x,y,w,h,color)`, `gradient(x,y,w,h,top,bottom)`, and `label(x,y,text,size,color,centered)`. The draw budget is 2048 calls per instance per frame. Lua and replay inputs also support punch, kick, block and restart as held booleans.

Scripts have a 256 KiB file limit, a 4 MiB Lua allocator budget per instance, and an instruction hook. Up to 64 instances run. The VM exposes selected base functions and math, with no package loader or filesystem APIs. Treat projects as trusted content. Resource controls are not process isolation.

## Run, replay and export

```powershell
.\build\Release\Nova2D_Runtime.exe Games/SkySteps
.\build\Release\Nova2D_Runtime.exe Games/SkySteps --headless 120
.\build\Release\Nova2D_Runtime.exe Games/SkySteps --replay Tests/Run.json
.\build\Release\Nova2D_Runtime.exe Games/SkySteps --export
```

Headless runs skip graphics and audio and print final scene JSON. Replay input is an array of objects with numeric direction in [-1,1] and boolean jump, one per tick. With both flags, the tick count controls duration and absent inputs are neutral. The replay test compares repeated runs on the same build. Floating point results can vary across platforms.

**Export game** saves the current scene and creates a fresh Dist/Build-* directory in the project. The CLI exports the saved project. Keep the player beside its Game folder and Nova2D-Notices.txt. Exports include the manifest, scenes, referenced PNGs, enabled Lua scripts and project WAVs. The startup scene is the last scene saved in the manifest. The exporter skips editor modules, backups, and trash. Assets remain loose files. Check target-machine runtime libraries and the licenses of any additional project assets before public distribution.

## Release scope

This is a development release. The swept box solver handles initial penetration and simple dynamic contacts. It is order-dependent, scans colliders linearly per moving body and lacks a general impulse or joint solver. The registry still exposes component maps. Saves replace individual JSON files on the same filesystem. A scene and its project manifest are separate writes. No power-loss durability guarantee is made.

The integration roadmap also describes future work including hierarchy and prefabs, tilemaps, lighting, streaming music, remappable input, UI layout tools, compressed packaging and web export. Those systems are outside this release.
