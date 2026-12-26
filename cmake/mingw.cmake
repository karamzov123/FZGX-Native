# Builds for Windows on Linux with llvm-mingw (https://github.com/mstorsjo/llvm-mingw), unpacked in the folder that MINGW_ROOT names:
#   MINGW_ROOT=... cmake -B build/windows -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo \
#     -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON -DFETCHCONTENT_BASE_DIR=$PWD/build/windows-deps
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
set(_tool $ENV{MINGW_ROOT}/bin/x86_64-w64-mingw32-)
set(CMAKE_C_COMPILER ${_tool}clang)
set(CMAKE_CXX_COMPILER ${_tool}clang++)
set(CMAKE_RC_COMPILER ${_tool}windres)
set(_deps ${FETCHCONTENT_BASE_DIR})
set(CMAKE_FIND_ROOT_PATH $ENV{MINGW_ROOT}/x86_64-w64-mingw32 ${_deps}/nod_prebuilt-src ${_deps}/dawn_prebuilt-src ${_deps}/sdl3_prebuilt-src)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
