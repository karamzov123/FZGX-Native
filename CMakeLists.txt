cmake_minimum_required(VERSION 3.25)
project(fzgx-pc LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(AURORA_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
set(AURORA_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(extern/aurora EXCLUDE_FROM_ALL)

set(FZGX ${CMAKE_SOURCE_DIR}/extern/fzgx)
# sdk_addresses.h, which the decomp's configure.py makes from its linker script.
set(FZGX_GENERATED ${CMAKE_BINARY_DIR}/generated)
file(STRINGS ${FZGX}/config/GFZE01/ldscript.tpl _lines REGEX "^[ \t]*[A-Za-z0-9_]+[ \t]*=[ \t]*0x[0-9A-Fa-f]+[ \t]*;")
set(_header "/* Generated from ldscript.tpl by CMakeLists.txt. */\n")
foreach(_line IN LISTS _lines)
  string(REGEX REPLACE "^[ \t]*([A-Za-z0-9_]+)[ \t]*=[ \t]*(0x[0-9A-Fa-f]+).*" "#define FZGX_ADDR_\\1 \\2" _line "${_line}")
  string(APPEND _header "${_line}\n")
endforeach()
file(CONFIGURE OUTPUT ${FZGX_GENERATED}/sdk_addresses.h CONTENT "${_header}" @ONLY)

# Flags every game file needs: it is C11 for MWCC's memory model, with its own C library headers.
add_library(game_flags INTERFACE)
target_include_directories(game_flags INTERFACE ${FZGX}/include ${FZGX_GENERATED})
target_compile_definitions(game_flags INTERFACE BUILD_VERSION=0 VERSION_GFZE01)
target_compile_options(game_flags INTERFACE -ffreestanding -fno-strict-aliasing -fno-common -fwrapv -w
  -include ${CMAKE_SOURCE_DIR}/src/platform/game_prefix.h)

add_library(game_gfx OBJECT
  ${FZGX}/src/dol/av/avdisp.c ${FZGX}/src/dol/av/avmaterial.c ${FZGX}/src/dol/av/avload.c ${FZGX}/src/dol/av/avsupport.c
  ${FZGX}/src/dol/av/avframe.c ${FZGX}/src/dol/av/avcopy.c ${FZGX}/src/dol/av/gxutil.c ${FZGX}/src/dol/av/gxcache.c
  ${FZGX}/src/dol/av/mathutil.c ${FZGX}/src/dol/av/mathutil_vec.c
  ${FZGX}/src/dol/av/mathutil_quat.c ${FZGX}/src/dol/mtx/mtx44.c)
target_link_libraries(game_gfx PRIVATE game_flags)
# gx_bridge.cpp has its own versions of these two; calls inside avdisp.c have to reach them.
set_source_files_properties(${FZGX}/src/dol/av/avdisp.c PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/src/platform/avdisp_prefix.h")

add_library(gx_bridge STATIC src/platform/gx_bridge.cpp)
target_include_directories(gx_bridge PRIVATE extern/aurora/lib)
target_link_libraries(gx_bridge PUBLIC aurora::core aurora::gx)

# Game headers and Aurora headers declare the same names: a file uses one set or the other, never both.
add_library(carview_game OBJECT src/tools_gfx/carview_game.c)
target_link_libraries(carview_game PRIVATE game_flags)
add_executable(carview src/tools_gfx/carview.cpp src/tools_gfx/carview_stubs.c $<TARGET_OBJECTS:carview_game> $<TARGET_OBJECTS:game_gfx>)
target_link_libraries(carview PRIVATE gx_bridge aurora::core aurora::gx aurora::vi aurora::os aurora::pad)
