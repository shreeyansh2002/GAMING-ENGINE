cmake_minimum_required(VERSION 3.20)
project(Nova2D VERSION 0.4.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include(FetchContent)
include(CTest)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(JSON_BuildTests OFF CACHE INTERNAL "")
option(NOVA_SANITIZE "Enable address sanitizer" OFF)
if(MSVC)
    add_compile_options(/utf-8)
endif()

FetchContent_Declare(raylib
    URL https://codeload.github.com/raysan5/raylib/tar.gz/refs/tags/5.5
    URL_HASH SHA256=aea98ecf5bc5c5e0b789a76de0083a21a70457050ea4cc2aec7566935f5e258e
)
FetchContent_Declare(imgui
    URL https://codeload.github.com/ocornut/imgui/tar.gz/refs/tags/v1.92.7
    URL_HASH SHA256=b21b14ce1ef6dd4d85fa54f68f8449a9be94f3b453aba7fe4ea2a9764e43a5ef
)
FetchContent_Declare(rlimgui
    URL https://codeload.github.com/raylib-extras/rlImGui/tar.gz/refs/tags/Raylib_5_5
    URL_HASH SHA256=bd17efbc416b9c21ade60c32a59bbcc692b953c94623d49ba0e98eb2a93a0ad7
)
FetchContent_Declare(json
    URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.11.3
    URL_HASH SHA256=0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406
)
FetchContent_Declare(lua
    URL https://www.lua.org/ftp/lua-5.4.8.tar.gz
    URL_HASH SHA256=4f18ddae154e793e46eeab727c59ef1c0c0c2b744e7b94219710d76f530629ae
)
FetchContent_MakeAvailable(raylib imgui rlimgui json lua)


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


file(GLOB lua_sources "${lua_SOURCE_DIR}/src/*.c")
list(REMOVE_ITEM lua_sources "${lua_SOURCE_DIR}/src/lua.c" "${lua_SOURCE_DIR}/src/luac.c")
add_library(NovaLua STATIC ${lua_sources})
target_include_directories(NovaLua PUBLIC ${lua_SOURCE_DIR}/src)

function(nova_target name)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR})
    if(MSVC)
        target_compile_options(${name} PRIVATE /W4 /permissive-)
        if(NOVA_SANITIZE)
            target_compile_options(${name} PRIVATE /fsanitize=address)
        endif()
    else()
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
        if(NOVA_SANITIZE)
            target_compile_options(${name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
            target_link_options(${name} PRIVATE -fsanitize=address,undefined)
        endif()
    endif()
endfunction()

add_library(NovaCore STATIC Engine/Game.cpp Engine/Scripts.cpp)
target_link_libraries(NovaCore PUBLIC raylib nlohmann_json::nlohmann_json PRIVATE NovaLua)
nova_target(NovaCore)
add_executable(Nova2D_Runtime Runtime/main.cpp)
target_link_libraries(Nova2D_Runtime PRIVATE NovaCore)
nova_target(Nova2D_Runtime)

# Keep notices next to the player for both development and standalone exports.
set(notices "${CMAKE_CURRENT_BINARY_DIR}/Nova2D-Notices.txt")
file(WRITE "${notices}" "Nova2D desktop player dependencies\n")
function(nova_notice name path)
    file(READ "${path}" license)
    file(APPEND "${notices}" "\n--- ${name} ---\n${license}\n")
endfunction()
nova_notice(raylib "${raylib_SOURCE_DIR}/LICENSE")
nova_notice(GLFW "${raylib_SOURCE_DIR}/src/external/glfw/LICENSE.md")
nova_notice(nlohmann_json "${json_SOURCE_DIR}/LICENSE.MIT")
file(READ "${lua_SOURCE_DIR}/src/lua.h" lua_header)
string(FIND "${lua_header}" "* Copyright (C) 1994-" license_offset REVERSE)
if(license_offset LESS 0)
    message(FATAL_ERROR "Lua notice missing")
endif()
string(SUBSTRING "${lua_header}" ${license_offset} -1 lua_license)
string(REGEX REPLACE "\n[*]+/.*" "" lua_license "${lua_license}")
file(APPEND "${notices}" "\n--- Lua ---\n${lua_license}\n")
add_custom_command(TARGET Nova2D_Runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${notices}" "$<TARGET_FILE_DIR:Nova2D_Runtime>/Nova2D-Notices.txt"
    VERBATIM)

add_executable(Nova2D_Editor Editor/main.cpp Editor/Modules/PluginManager.cpp)
target_link_libraries(Nova2D_Editor PRIVATE NovaCore NovaGUI ${CMAKE_DL_LIBS})
target_compile_definitions(Nova2D_Editor PRIVATE NOVA_EXE_SUFFIX="${CMAKE_EXECUTABLE_SUFFIX}" NOVA_PLUGIN_SUFFIX="${CMAKE_SHARED_MODULE_SUFFIX}" NOVA_SOURCE_ROOT="${PROJECT_SOURCE_DIR}")
nova_target(Nova2D_Editor)
add_dependencies(Nova2D_Editor Nova2D_Runtime)
foreach(plugin HelloPlugin AssetContextMenu)
    add_library(${plugin} MODULE Modules/${plugin}/${plugin}.cpp)
    nova_target(${plugin})
    set_target_properties(${plugin} PROPERTIES PREFIX ""
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/Plugins"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/Plugins")
    add_dependencies(Nova2D_Editor ${plugin})
endforeach()
set_target_properties(Nova2D_Editor Nova2D_Runtime PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>")
if(BUILD_TESTING)
    add_executable(Nova2D_CoreTests Tests/CoreTests_v03.cpp)
    nova_target(Nova2D_CoreTests)
    target_link_libraries(Nova2D_CoreTests PRIVATE NovaCore)
    add_test(NAME core COMMAND Nova2D_CoreTests)
    add_executable(Nova2D_Regression Tests/Regression.cpp)
    target_link_libraries(Nova2D_Regression PRIVATE NovaCore)
    nova_target(Nova2D_Regression)
    add_dependencies(Nova2D_Regression Nova2D_Runtime)
    foreach(suite physics editing persistence scripting)
        add_test(NAME ${suite} COMMAND Nova2D_Regression ${suite} $<TARGET_FILE:Nova2D_Runtime>)
        set_tests_properties(${suite} PROPERTIES TIMEOUT 15)
    endforeach()
    add_test(NAME headless COMMAND Nova2D_Runtime "${PROJECT_SOURCE_DIR}/Games/ForestAdventure" --headless 120)
    add_test(NAME replay COMMAND ${CMAKE_COMMAND} -DPLAYER=$<TARGET_FILE:Nova2D_Runtime> -P Tests/Replay.cmake)
    set_tests_properties(replay PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    add_test(NAME rivals COMMAND ${CMAKE_COMMAND} -DPLAYER=$<TARGET_FILE:Nova2D_Runtime>
        -DGAME=${PROJECT_SOURCE_DIR}/Games/StickmanRivals -P ${PROJECT_SOURCE_DIR}/Tests/Rivals.cmake)
    option(NOVA_GRAPHICS_TESTS "Run hidden-window GPU smoke test" OFF)
    if(NOVA_GRAPHICS_TESTS)
        add_test(NAME rivals_graphics COMMAND Nova2D_Runtime "${PROJECT_SOURCE_DIR}/Games/StickmanRivals" --smoke-test)
        add_test(NAME editor COMMAND Nova2D_Editor --smoke-test)
        add_test(NAME graphics COMMAND Nova2D_Regression graphics $<TARGET_FILE:Nova2D_Runtime>)
        set_tests_properties(editor graphics PROPERTIES TIMEOUT 30)
    endif()
endif()
