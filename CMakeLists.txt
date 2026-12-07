cmake_minimum_required(VERSION 3.20)

project(Nova2D VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG 5.5
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.92.7
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR _nova_no_cmake
)

FetchContent_Declare(
    rlimgui
    GIT_REPOSITORY https://github.com/raylib-extras/rlImGui.git
    GIT_TAG Raylib_5_5
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR _nova_no_cmake
)

FetchContent_MakeAvailable(raylib imgui rlimgui)

add_library(NovaGUI STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${rlimgui_SOURCE_DIR}/rlImGui.cpp
)

target_include_directories(NovaGUI PUBLIC
    ${imgui_SOURCE_DIR}
    ${rlimgui_SOURCE_DIR}
)

target_compile_definitions(NovaGUI PRIVATE NO_FONT_AWESOME)

target_link_libraries(NovaGUI PUBLIC raylib)

add_executable(Nova2D_Editor Editor/main.cpp)

target_include_directories(Nova2D_Editor PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(Nova2D_Editor PRIVATE
    raylib
    NovaGUI
)

# Nova2D v0.3: pinned JSON dependency and core acceptance tests.
set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
)
FetchContent_MakeAvailable(nlohmann_json)
target_link_libraries(Nova2D_Editor PRIVATE nlohmann_json::nlohmann_json)
enable_testing()
add_executable(Nova2D_CoreTests Tests/CoreTests_v03.cpp)
target_include_directories(Nova2D_CoreTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Nova2D_CoreTests PRIVATE raylib nlohmann_json::nlohmann_json)
add_test(NAME Nova2D_CoreTests COMMAND Nova2D_CoreTests)

# Modular editor foundation (native plugins use the versioned host ABI).
target_sources(Nova2D_Editor PRIVATE Editor/Modules/PluginManager.cpp)

# Independent Lua scripting runtime and acceptance test.
add_subdirectory(Engine/Scripting)
target_link_libraries(Nova2D_Editor PRIVATE NovaScripting)

# Texture attachment acceptance tests (same permanent build).
add_executable(Nova2D_TextureTests Tests/TextureTests.cpp)
target_include_directories(Nova2D_TextureTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Nova2D_TextureTests PRIVATE raylib nlohmann_json::nlohmann_json)
add_test(NAME Nova2D_TextureTests COMMAND Nova2D_TextureTests)

# Synopsis review tests - permanent build only.
add_executable(Nova2D_ReviewTests Tests/ReviewTests.cpp)
target_include_directories(Nova2D_ReviewTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Nova2D_ReviewTests PRIVATE NovaScripting nlohmann_json::nlohmann_json)
add_test(NAME Nova2D_ReviewTests COMMAND Nova2D_ReviewTests)
