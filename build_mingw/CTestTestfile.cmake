# CMake generated Testfile for 
# Source directory: E:/Nova2D
# Build directory: E:/Nova2D/build_mingw
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test("Nova2D_CoreTests" "E:/Nova2D/build_mingw/Nova2D_CoreTests.exe")
set_tests_properties("Nova2D_CoreTests" PROPERTIES  _BACKTRACE_TRIPLES "E:/Nova2D/CMakeLists.txt;79;add_test;E:/Nova2D/CMakeLists.txt;0;")
add_test("Nova2D_TextureTests" "E:/Nova2D/build_mingw/Nova2D_TextureTests.exe")
set_tests_properties("Nova2D_TextureTests" PROPERTIES  _BACKTRACE_TRIPLES "E:/Nova2D/CMakeLists.txt;92;add_test;E:/Nova2D/CMakeLists.txt;0;")
add_test("Nova2D_ReviewTests" "E:/Nova2D/build_mingw/Nova2D_ReviewTests.exe")
set_tests_properties("Nova2D_ReviewTests" PROPERTIES  _BACKTRACE_TRIPLES "E:/Nova2D/CMakeLists.txt;98;add_test;E:/Nova2D/CMakeLists.txt;0;")
subdirs("_deps/raylib-build")
subdirs("_deps/nlohmann_json-build")
subdirs("Engine/Scripting")
