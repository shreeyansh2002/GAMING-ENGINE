# CMake generated Testfile for 
# Source directory: C:/Users/bhupa/Downloads/GAMING-ENGINE-Dragon
# Build directory: C:/Users/bhupa/Downloads/GAMING-ENGINE-Dragon/build_mingw
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test("Nova2D_CoreTests" "C:/Users/bhupa/Downloads/GAMING-ENGINE-Dragon/build_mingw/Nova2D_CoreTests.exe")
set_tests_properties("Nova2D_CoreTests" PROPERTIES  _BACKTRACE_TRIPLES "C:/Users/bhupa/Downloads/GAMING-ENGINE-Dragon/CMakeLists.txt;79;add_test;C:/Users/bhupa/Downloads/GAMING-ENGINE-Dragon/CMakeLists.txt;0;")
add_test("Nova2D_TextureTests" "C:/Users/bhupa/Downloads/GAMING-ENGINE-Dragon/build_mingw/Nova2D_TextureTests.exe")
set_tests_properties("Nova2D_TextureTests" PROPERTIES  _BACKTRACE_TRIPLES "C:/Users/bhupa/Downloads/GAMING-ENGINE-Dragon/CMakeLists.txt;92;add_test;C:/Users/bhupa/Downloads/GAMING-ENGINE-Dragon/CMakeLists.txt;0;")
add_test("Nova2D_ReviewTests" "C:/Users/bhupa/Downloads/GAMING-ENGINE-Dragon/build_mingw/Nova2D_ReviewTests.exe")
set_tests_properties("Nova2D_ReviewTests" PROPERTIES  _BACKTRACE_TRIPLES "C:/Users/bhupa/Downloads/GAMING-ENGINE-Dragon/CMakeLists.txt;98;add_test;C:/Users/bhupa/Downloads/GAMING-ENGINE-Dragon/CMakeLists.txt;0;")
subdirs("_deps/raylib-build")
subdirs("_deps/nlohmann_json-build")
subdirs("Engine/Scripting")
