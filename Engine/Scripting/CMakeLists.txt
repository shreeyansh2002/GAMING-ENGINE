# Pinned official Lua source; only this target is compiled on first installation.
include(FetchContent)
FetchContent_Declare(nova_lua_src
    URL https://www.lua.org/ftp/lua-5.4.9.tar.gz
    URL_HASH SHA256=2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR _nova_no_cmake
)
FetchContent_MakeAvailable(nova_lua_src)
set(LUA_SRC "${nova_lua_src_SOURCE_DIR}/src")
file(GLOB LUA_C CONFIGURE_DEPENDS "${LUA_SRC}/*.c")
list(REMOVE_ITEM LUA_C "${LUA_SRC}/lua.c" "${LUA_SRC}/luac.c" "${LUA_SRC}/onelua.c")
add_library(NovaLua STATIC ${LUA_C})
target_include_directories(NovaLua PUBLIC "${LUA_SRC}")
if(UNIX)
    target_link_libraries(NovaLua PUBLIC m ${CMAKE_DL_LIBS})
endif()
add_library(NovaScripting STATIC ScriptEngine.cpp)
target_include_directories(NovaScripting PUBLIC "${PROJECT_SOURCE_DIR}")
target_link_libraries(NovaScripting PUBLIC raylib PRIVATE NovaLua)
add_executable(Nova2D_ScriptTests "${PROJECT_SOURCE_DIR}/Tests/ScriptTests.cpp")
target_link_libraries(Nova2D_ScriptTests PRIVATE NovaScripting)
add_test(NAME Nova2D_ScriptTests COMMAND Nova2D_ScriptTests)
