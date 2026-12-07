# Nova2D — review feature pack

## Engine modules
- Registry stores entities, Transform, SpriteRenderer, Rigidbody, Controller, BoxCollider, ScriptComponent and CameraComponent separately. JSON keeps scene data external. Camera/trigger fields are optional for older scenes.
- Physics runs at 1/60 s; dynamic bodies collide with static solids. Trigger colliders do not block. CollisionEvents performs an X-axis sweep-and-prune broad phase and tracks enter/stay/exit after each physics step. It does not implement dynamic-to-dynamic solid response.
- Camera2D follows an entity's center with offset, zoom and rotation, only during Play. Disable vertical following for a side-scroller. First enabled camera by entity ID wins. Scene view remains unscrolled in Edit mode.
- Audio caches up to 128 sound effects per session and streams one music track. Put local WAV/OGG/MP3 in the project Audio folder; availability depends on Raylib audio support/device. Stop unloads resources, Pause pauses tracks, and Reload Lua restarts the session.
- Texture loader reads PNG bytes using native filesystem paths (Unicode support); texture atlas via sheet columns/rows and frame index. Existing Raylib rendering batches compatible quads internally; no custom batcher or arbitrary atlas packer is added.

## Lua public API
Existing entity methods: move(dx,dy), get_position(), set_position(x,y), get_velocity(), set_velocity(vx,vy), is_grounded(), jump(force), get_id(), get_name(), is_mouse_over(), set_rotation(degrees). Call as `entity:move(...)`. Use No controller and a Dynamic Rigidbody for scripted velocity.

New functions (dot notation):
- `input.bind_action("jump","SPACE")` — per-script named action; `input.is_action_down`, `input.is_action_pressed`, `input.is_action_released`. Existing `input.is_down`, `input.is_pressed`, `input.mouse_down`, `input.mouse_pressed`, `input.mouse_position` remain; new `input.is_released`, `input.mouse_released`.
- `scene.find("Coin 1")` gives first matching entity ID or nil; `scene.get_position(id)` and `scene.set_position(id,x,y)`.
- `hud.set(slot,text)` sets one of four screen-space lines (slots 1..4). Empty text clears that line.
- `audio.play("jump.wav",0.7)`; `audio.music("music.wav",0.25,true)`; `audio.stop_music()`. Playback calls return true/false. A missing file or audio device does not terminate gameplay.
- `function on_collision_enter(other_id,other_name) ... end` (also `on_collision_stay`, `on_collision_exit`). Events require colliders and a script on at least one of the entities. Touching AABBs count as contact. A fast trigger can be skipped between fixed steps; no continuous trigger detection yet.

## Acceptance evidence
1. Open Panel Review Adventure in Menu. Save Scene, reopen, verify textures, Camera 2D and trigger properties.
2. Play; A/D or Left/Right, Space to jump, R to restart. Collect three coins and touch the flag. Fall into pit to test restart. Verify audible SFX and background loop; Lua Console reports any unavailable music.
3. Stop: original objects/coins and scene transforms return. Edit the Lua speed, save, Reload Lua, verify. No C++ build for gameplay changes.
4. Test existing project drag and drop, PNG import, asset deletion protection, F10/F11 (if installed), script reload and physics separately. Run `ctest --test-dir build-v03 --output-on-failure`.
5. For the panel: explain ECS, fixed timestep, AABB, broad-phase sweep, texture atlas, Raylib batching, audio ownership, camera world/screen transforms and JSON. Show actual test output. This is an API guide, not a full Doxygen reference or final report.
