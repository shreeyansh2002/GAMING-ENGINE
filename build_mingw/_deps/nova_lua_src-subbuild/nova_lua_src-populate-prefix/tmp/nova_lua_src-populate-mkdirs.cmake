# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file LICENSE.rst or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION ${CMAKE_VERSION}) # this file comes with cmake

# If CMAKE_DISABLE_SOURCE_CHANGES is set to true and the source directory is an
# existing directory in our source tree, calling file(MAKE_DIRECTORY) on it
# would cause a fatal error, even though it would be a no-op.
if(NOT EXISTS "E:/Nova2D/build_mingw/_deps/nova_lua_src-src")
  file(MAKE_DIRECTORY "E:/Nova2D/build_mingw/_deps/nova_lua_src-src")
endif()
file(MAKE_DIRECTORY
  "E:/Nova2D/build_mingw/_deps/nova_lua_src-build"
  "E:/Nova2D/build_mingw/_deps/nova_lua_src-subbuild/nova_lua_src-populate-prefix"
  "E:/Nova2D/build_mingw/_deps/nova_lua_src-subbuild/nova_lua_src-populate-prefix/tmp"
  "E:/Nova2D/build_mingw/_deps/nova_lua_src-subbuild/nova_lua_src-populate-prefix/src/nova_lua_src-populate-stamp"
  "E:/Nova2D/build_mingw/_deps/nova_lua_src-subbuild/nova_lua_src-populate-prefix/src"
  "E:/Nova2D/build_mingw/_deps/nova_lua_src-subbuild/nova_lua_src-populate-prefix/src/nova_lua_src-populate-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "E:/Nova2D/build_mingw/_deps/nova_lua_src-subbuild/nova_lua_src-populate-prefix/src/nova_lua_src-populate-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "E:/Nova2D/build_mingw/_deps/nova_lua_src-subbuild/nova_lua_src-populate-prefix/src/nova_lua_src-populate-stamp${cfgdir}") # cfgdir has leading slash
endif()
