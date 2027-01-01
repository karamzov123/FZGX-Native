cmake_minimum_required(VERSION 3.25)
project(FZGX-Native LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)          # nothing here has any, and a build for Android would find those of the PC
set(CMAKE_CXX_MODULE_STD OFF)
set(AURORA_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
set(AURORA_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(CMAKE_FIND_PACKAGE_TARGETS_GLOBAL ON)     # nod::nod, for first_start.cpp
if(MINGW)       # the libraries that Aurora downloads for Windows have Microsoft's names
  set(CMAKE_SHARED_LIBRARY_PREFIX "")
  set(CMAKE_IMPORT_LIBRARY_PREFIX "")
  set(CMAKE_IMPORT_LIBRARY_SUFFIX ".lib")
endif()
if(ANDROID)
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fexperimental-library>)          # std::jthread
  add_link_options(-fexperimental-library)
  set(AURORA_SDL3_PROVIDER vendor CACHE STRING "" FORCE)
  set(CMAKE_DISABLE_FIND_PACKAGE_PkgConfig ON)          # it knows the PC's libraries, not Android's
endif()
add_subdirectory(extern/aurora EXCLUDE_FROM_ALL)

set(FZGX ${CMAKE_SOURCE_DIR}/extern/fzgx)
# The game differs a little in each region, so there is a program for each: fzgx, fzgx-europe, fzgx-japan. They stand in one folder, and
# whichever is started goes on in the one for the player's disc (first_start.cpp).
set(FZGX_REGION GFZE01 CACHE STRING "GFZE01 (USA), GFZP01 (Europe) or GFZJ01 (Japan)")
set(_regions GFZE01 GFZP01 GFZJ01)          # in the order of the decomp's BUILD_VERSION
set(_programs fzgx fzgx-europe fzgx-japan)
list(FIND _regions ${FZGX_REGION} FZGX_VERSION)
if(FZGX_VERSION LESS 0)
  message(FATAL_ERROR "FZGX_REGION: ${FZGX_REGION}?")
endif()
# sdk_addresses.h, which the decomp's configure.py makes from its linker script.
set(FZGX_GENERATED ${CMAKE_BINARY_DIR}/generated)
file(STRINGS ${FZGX}/config/${FZGX_REGION}/ldscript.tpl _lines REGEX "^[ \t]*[A-Za-z0-9_]+[ \t]*=[ \t]*0x[0-9A-Fa-f]+[ \t]*;")
set(_header "/* Generated from ldscript.tpl by CMakeLists.txt. */\n")
foreach(_line IN LISTS _lines)
  string(REGEX REPLACE "^[ \t]*([A-Za-z0-9_]+)[ \t]*=[ \t]*(0x[0-9A-Fa-f]+).*" "#define FZGX_ADDR_\\1 \\2" _line "${_line}")
  string(APPEND _header "${_line}\n")
endforeach()
file(CONFIGURE OUTPUT ${FZGX_GENERATED}/sdk_addresses.h CONTENT "${_header}" @ONLY)

# VS Battle keeps the totals of four cars, and counts them for every car of the race. A mod may let more take part (game.c).
file(READ ${FZGX}/include/game/race_state.h _header)
string(REPLACE "vs_win_counts[4]" "vs_win_counts[30]" _header "${_header}")
string(REPLACE "vs_points[4]" "vs_points[30]" _header "${_header}")
if(NOT _header MATCHES "vs_win_counts\\[30\\].*vs_points\\[30\\]")
  message(FATAL_ERROR "race_state.h has no vs_win_counts[4] and vs_points[4]")
endif()
file(GENERATE OUTPUT ${FZGX_GENERATED}/changed/game/race_state.h CONTENT "${_header}")

# Flags every game file needs: it is C11 for MWCC's memory model, with its own C library headers.
add_library(game_flags INTERFACE)
target_include_directories(game_flags INTERFACE $<$<BOOL:${ANDROID}>:${CMAKE_SOURCE_DIR}/src/android/include> ${FZGX_GENERATED}/changed ${FZGX}/include ${FZGX_GENERATED})
target_compile_definitions(game_flags INTERFACE BUILD_VERSION=${FZGX_VERSION} VERSION_${FZGX_REGION}
  # Its own sort and mathematics: C libraries differ in the order of equal entries, such as the starting grid, and in last digits.
  # And its kinds of letters, which would stand in the way of the C library's own on Windows.
  acos=game_acos copysign=game_copysign cos=game_cos cosf=game_cosf errno=game_errno floor=game_floor frexp=game_frexp ldexp=game_ldexp
  isalpha=game_isalpha isdigit=game_isdigit isspace=game_isspace isupper=game_isupper isxdigit=game_isxdigit tolower=game_tolower toupper=game_toupper
  log=game_log log10=game_log10 pow=game_pow powf=game_powf qsort=game_qsort sin=game_sin sinf=game_sinf tan=game_tan tanf=game_tanf)
option(FZGX_CHECK "report divisions by zero, NULL accesses and indexes out of bounds in the game's code" OFF)
if(FZGX_CHECK)
  add_compile_options($<$<COMPILE_LANGUAGE:C>:-fsanitize=integer-divide-by-zero,null,bounds>)
  add_link_options(-fsanitize=undefined)
endif()
target_compile_options(game_flags INTERFACE -ffreestanding -fno-strict-aliasing -fno-math-errno -fno-common -fwrapv $<$<C_COMPILER_ID:GNU>:-fno-aggressive-loop-optimizations> -w
  # The same numbers on every processor, for races online: ARM would join a product and a sum, and has another char.
  -ffp-contract=off -fsigned-char
  # Android wants code that runs at any address, and its checks of buffers need its own limits.h.
  $<IF:$<BOOL:${ANDROID}>,-fPIC;-U_FORTIFY_SOURCE;-fno-data-sections,-fno-pie>
  $<$<BOOL:${MINGW}>:-mno-ms-bitfields>
  -include ${CMAKE_SOURCE_DIR}/src/platform/game_prefix.h)

add_library(game_gfx OBJECT
  ${FZGX}/src/dol/av/avdisp.c ${FZGX}/src/dol/av/avmaterial.c ${FZGX}/src/dol/av/avload.c ${FZGX}/src/dol/av/avsupport.c
  ${FZGX}/src/dol/av/avframe.c ${FZGX}/src/dol/av/avcopy.c ${FZGX}/src/dol/av/gxutil.c ${FZGX}/src/dol/av/gxcache.c
  ${FZGX}/src/dol/av/mathutil.c ${FZGX}/src/dol/av/mathutil_vec.c
  ${FZGX}/src/dol/av/mathutil_quat.c ${FZGX}/src/dol/mtx/mtx44.c)
target_link_libraries(game_gfx PRIVATE game_flags)
set_source_files_properties(${FZGX}/src/dol/av/gxutil.c PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/src/platform/gxutil_prefix.h")
# gx_bridge.cpp has its own versions of these two; calls inside avdisp.c have to reach them.
set_source_files_properties(${FZGX}/src/dol/av/avframe.c PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/src/platform/avframe_prefix.h")
set_source_files_properties(${FZGX}/src/dol/av/avdisp.c PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/src/platform/avdisp_prefix.h")

add_library(gx_bridge STATIC src/platform/gx_bridge.cpp)
target_include_directories(gx_bridge PRIVATE extern/aurora/lib)
target_link_libraries(gx_bridge PUBLIC aurora::core aurora::gx)

# Game headers and Aurora headers declare the same names: a file uses one set or the other, never both.
add_library(carview_game OBJECT src/tools_gfx/carview_game.c)
target_link_libraries(carview_game PRIVATE game_flags)
add_executable(carview EXCLUDE_FROM_ALL src/tools_gfx/carview.cpp src/tools_gfx/carview_stubs.c $<TARGET_OBJECTS:carview_game> $<TARGET_OBJECTS:game_gfx>)
target_link_libraries(carview PRIVATE gx_bridge aurora::core aurora::gx aurora::vi aurora::os aurora::pad)

# ---- the game ----
file(GLOB_RECURSE GAME_DOL RELATIVE ${FZGX} CONFIGURE_DEPENDS ${FZGX}/src/dol/*.c)
# Replaced by Aurora, src/platform or the C library.
list(FILTER GAME_DOL EXCLUDE REGEX "^src/dol/(os|gx|dvd|card|pad|si|exi|vi|ai|ar|dsp|perf|db|base|trk|odemuexi2|amcstubs|odenotstub|runtime)/")
list(FILTER GAME_DOL EXCLUDE REGEX "^src/dol/(__mem|__start|__va_arg|fstload|misc_io|nubinit|av/mmu|ax/AXOut|adx/ax_rna)\\.c$")
list(APPEND GAME_DOL src/dol/os/heap.c src/dol/ar/arq.c src/dol/runtime/rand.c
  src/dol/runtime/ctype.c src/dol/runtime/float.c src/dol/runtime/ansi_fp.c
  src/dol/runtime/mbstring.c)
foreach(_f e_acos e_log e_log10 e_pow e_rem_pio2 k_cos k_rem_pio2 k_sin k_tan s_copysign s_cos s_floor s_frexp
    s_ldexp s_sin s_tan w_acos w_log w_log10 w_pow math_ppc errno)
  list(APPEND GAME_DOL src/dol/runtime/${_f}.c)
endforeach()
if(FZGX_REGION STREQUAL GFZJ01)
  list(APPEND GAME_DOL src/dol/runtime/math_api.c)      # __fpclassifyd is a function of its own there
endif()
file(GLOB GAME_MAIN RELATIVE ${FZGX} CONFIGURE_DEPENDS ${FZGX}/src/rel/main_rel/*.c)
list(REMOVE_ITEM GAME_MAIN src/rel/main_rel/relocation.c)
list(TRANSFORM GAME_DOL PREPEND ${FZGX}/)
list(TRANSFORM GAME_MAIN PREPEND ${FZGX}/)

# The boot picture is read from the disc folder at start-up (game.c), so the build holds no game data.
file(CONFIGURE OUTPUT ${FZGX_GENERATED}/assets/boot_picture_image.inc CONTENT "0\n")
add_library(game_core OBJECT ${GAME_DOL} src/platform/music.c)
add_library(game_main OBJECT ${GAME_MAIN})
target_compile_definitions(game_main PRIVATE _prolog=main_rel_prolog _epilog=main_rel_epilog)
add_library(platform_game OBJECT src/platform/os.c src/platform/disc.c src/platform/modules.c src/platform/game.c src/platform/stubs.c src/platform/sound.c src/platform/card.c src/platform/gx_game.c src/platform/hud.c src/platform/stats.c src/platform/views.c)
add_library(host OBJECT $<IF:$<BOOL:${WIN32}>,src/platform/host_windows.c,src/platform/host_linux.c>)
foreach(_lib game_core game_main platform_game)
  target_link_libraries(${_lib} PRIVATE game_flags)
endforeach()
target_compile_definitions(platform_game PRIVATE PORT_PLATFORM)
target_compile_options(game_core PRIVATE -ffunction-sections)
set_source_files_properties(${FZGX}/src/dol/av/game_main.c PROPERTIES COMPILE_DEFINITIONS main=game_console_main)
target_compile_options(game_main PRIVATE -ffunction-sections)
# functions that src/platform has its own versions of
set_source_files_properties(${FZGX}/src/rel/main_rel/_prolog.c PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/src/platform/prolog_prefix.h")

set_source_files_properties(${FZGX}/src/rel/main_rel/load.c PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/src/platform/load_prefix.h")
set_source_files_properties(${FZGX}/src/rel/main_rel/game.c PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/src/platform/room_prefix.h")

set_source_files_properties(${FZGX}/src/rel/main_rel/camera.c PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/src/platform/camera_prefix.h")

# the shape of the picture (settings.cpp)
set(SCREEN_PREFIX "-include;${CMAKE_SOURCE_DIR}/src/platform/screen_prefix.h")
set_source_files_properties(${FZGX}/src/rel/main_rel/prog.c ${FZGX}/src/rel/main_rel/prog_b.c PROPERTIES COMPILE_OPTIONS "-DSCREEN_OWN_VERSIONS;${SCREEN_PREFIX}")
# vertices that the game computes itself (smooth.cpp)
set(SMOOTH_PREFIX "-include;${CMAKE_SOURCE_DIR}/src/platform/smooth_prefix.h")
set_source_files_properties(${FZGX}/src/rel/main_rel/sprite.c PROPERTIES COMPILE_OPTIONS "${SCREEN_PREFIX};-DGXGetViewportv=port_get_viewport;-DSMOOTH_SCREEN=sprite_packet;${SMOOTH_PREFIX}")
set_source_files_properties(${FZGX}/src/rel/main_rel/font.c PROPERTIES COMPILE_OPTIONS "${SCREEN_PREFIX};-DSMOOTH_SCREEN=sprite;${SMOOTH_PREFIX}")
foreach(_f avline background_d bg_aur bg_cas_d spline_b)
  set_source_files_properties(${FZGX}/src/rel/main_rel/${_f}.c PROPERTIES COMPILE_OPTIONS "-DSMOOTH_WORLD;${SMOOTH_PREFIX}")
endforeach()
set_source_files_properties(${FZGX}/src/rel/main_rel/effect.c PROPERTIES COMPILE_OPTIONS "-DSMOOTH_EFFECTS;${SMOOTH_PREFIX}")
set_source_files_properties(${FZGX}/src/rel/main_rel/ptclput.c PROPERTIES COMPILE_OPTIONS "-DSMOOTH_COLLECTED;${SMOOTH_PREFIX}")

# "Unlock all" in the settings
set(UNLOCK_PREFIX "-include;${CMAKE_SOURCE_DIR}/src/platform/unlock_prefix.h")
foreach(_f main_rel/car main_rel/bg_aur_b main_rel/live_camera main_rel/sel_static main_rel/sel_static_disp main_rel/sel_static_disp_c sel/sel sel/sel_b
    sel/record profile/profile profile/profile_b customize/customize customize/emblem customize/toolkit_b customize/emb_paste_editor)
  if(NOT EXISTS ${FZGX}/src/rel/${_f}.c)
    message(FATAL_ERROR "no ${_f}.c")
  endif()
  set_source_files_properties(${FZGX}/src/rel/${_f}.c PROPERTIES COMPILE_OPTIONS "${UNLOCK_PREFIX}")
endforeach()
set_source_files_properties(${FZGX}/src/rel/main_rel/car.c PROPERTIES COMPILE_OPTIONS "${UNLOCK_PREFIX};-Dcar_phys_init=port_init_car")     # game.c: a mod may change the handling
set_source_files_properties(${FZGX}/src/rel/sel/sel.c PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/src/platform/sel_prefix.h")
set_source_files_properties(${FZGX}/src/rel/sel/sel_b.c PROPERTIES COMPILE_OPTIONS "${UNLOCK_PREFIX};-include;${CMAKE_SOURCE_DIR}/src/platform/selb_prefix.h")
set_source_files_properties(${FZGX}/src/rel/main_rel/enemy_ctrl.c PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/src/platform/class_prefix.h")
set_source_files_properties(${FZGX}/src/rel/story/story_mode.c PROPERTIES COMPILE_OPTIONS "-DUNLOCK_CHAPTERS;${UNLOCK_PREFIX}")

# One object per module, its data in sections of its own, so that modules.c can make it fresh.
set(MODULE_OBJECTS)
set(MODULE_ARCHIVES)
set(_number 10)
if(WIN32)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
endif()
# Three modules of the European game have tables of these names, which are never in memory together on the console.
set(NAME_ENTRY_TABLES)
if(FZGX_REGION STREQUAL GFZP01)
  file(STRINGS ${FZGX}/src/rel/option/name_entry.c _lines REGEX "^(const char|NameEntryPage|s32) .*name_entry_(german|french|spanish|italian|page).*=")
  foreach(_line IN LISTS _lines)
    string(REGEX MATCH " \\*?(name_entry_[a-z_]+)\\[" _ "${_line}")
    if(CMAKE_MATCH_1)
      list(APPEND NAME_ENTRY_TABLES ${CMAKE_MATCH_1})
    endif()
  endforeach()
endif()
foreach(_m car_colchg customize interview movie movie_module option pilotpoint profile replay sel story title winning)
  file(GLOB _src CONFIGURE_DEPENDS ${FZGX}/src/rel/${_m}/*.c)
  add_library(module_${_m} OBJECT ${_src})
  target_link_libraries(module_${_m} PRIVATE game_flags)
  target_compile_definitions(module_${_m} PRIVATE _prolog=${_m}_prolog _epilog=${_m}_epilog
    mot_light_calc=${_m}_mot_light_calc mot_light_disp=${_m}_mot_light_disp)
  foreach(_name IN LISTS NAME_ENTRY_TABLES)
    target_compile_definitions(module_${_m} PRIVATE ${_name}=${_m}_${_name})
  endforeach()
  if(WIN32)
    math(EXPR _number "${_number} + 1")
    add_custom_command(OUTPUT ${_m}.module.a
      COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/cmake/split_module.py ${_number} ${_m}.module.a ${CMAKE_AR} $<TARGET_OBJECTS:module_${_m}>
      DEPENDS module_${_m} $<TARGET_OBJECTS:module_${_m}> cmake/split_module.py COMMAND_EXPAND_LISTS VERBATIM)
    list(APPEND MODULE_ARCHIVES ${CMAKE_CURRENT_BINARY_DIR}/${_m}.module.a)
    continue()
  endif()
  add_custom_command(OUTPUT ${_m}.module.o
    COMMAND ${CMAKE_LINKER} -r -o ${_m}.linked.o $<TARGET_OBJECTS:module_${_m}>
    COMMAND ${CMAKE_OBJCOPY} --rename-section .data=${_m}_data --rename-section .bss=${_m}_bss
      --rename-section .data.rel=${_m}_data --rename-section .data.rel.local=${_m}_data ${_m}.linked.o ${_m}.module.o
    DEPENDS module_${_m} $<TARGET_OBJECTS:module_${_m}> COMMAND_EXPAND_LISTS VERBATIM)
  list(APPEND MODULE_OBJECTS ${CMAKE_CURRENT_BINARY_DIR}/${_m}.module.o)
endforeach()

set_source_files_properties(src/platform/smooth.cpp PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_SOURCE_DIR}/extern/aurora/lib)
if(ANDROID)
  add_library(fzgx SHARED src/android/android.cpp src/android/saves.cpp)
  add_library(loader SHARED src/android/loader.c src/platform/host_linux.c)
  target_link_libraries(loader PRIVATE dl log)
  add_executable(python src/android/python.c)
  target_compile_definitions(python PRIVATE PYTHON_LIBRARY="libpython3.14.so")
else()
  add_executable(fzgx)
endif()
target_sources(fzgx PRIVATE src/platform/main.cpp src/platform/online.cpp src/platform/router.cpp src/platform/first_start.cpp src/platform/game_files.cpp src/platform/settings.cpp src/platform/menu.cpp src/platform/mods.cpp src/platform/machines.cpp src/platform/lobby_page.cpp src/platform/controls.cpp src/platform/smooth.cpp src/platform/touch.cpp src/platform/sound_out.cpp $<TARGET_OBJECTS:game_core> $<TARGET_OBJECTS:game_main> $<TARGET_OBJECTS:platform_game> $<TARGET_OBJECTS:host> ${MODULE_OBJECTS})
target_compile_definitions(fzgx PRIVATE FZGX_SOURCE_DIR="${CMAKE_SOURCE_DIR}" FZGX_REGION="${FZGX_REGION}")
# Players online need games that do the same, which is so when these files are the same; the rest of the port may differ. Raise the first
# number when something else changes how a race goes: a flag of the compiler, or how tools/import_disc.py writes a file.
set(_rules 1)
file(GLOB_RECURSE _files RELATIVE ${CMAKE_SOURCE_DIR} CONFIGURE_DEPENDS ${FZGX}/src/*.c ${FZGX}/src/*.h ${FZGX}/include/*.h ${FZGX}/include/*.inc src/platform/*_prefix.h)
foreach(_f os disc modules game stubs sound card music)
  list(APPEND _files src/platform/${_f}.c)
endforeach()
list(SORT _files)
foreach(_f IN LISTS _files)
  file(SHA256 ${CMAKE_SOURCE_DIR}/${_f} _sum)
  string(APPEND _rules "${_f} ${_sum}\n")
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_files})
string(SHA256 _rules "${_rules}")
string(SUBSTRING ${_rules} 0 12 _rules)
message(STATUS "Online play: rules ${_rules}")
set_source_files_properties(src/platform/online.cpp PROPERTIES COMPILE_DEFINITIONS FZGX_RULES="${_rules}")
# The host's router opens a port for the others.
include(FetchContent)
foreach(_o UPNPC_BUILD_SHARED UPNPC_BUILD_TESTS UPNPC_BUILD_SAMPLE)
  set(${_o} OFF CACHE BOOL "" FORCE)
endforeach()
set(UPNPC_NO_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(miniupnpc
  URL https://github.com/miniupnp/miniupnp/archive/refs/tags/miniupnpc_2_3_5.tar.gz
  URL_HASH SHA256=62858cfe25077481f53c54de51006f0e4eeb4528ddc81396d5fd37d5b664c9e2
  SOURCE_SUBDIR miniupnpc
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE
  EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(miniupnpc)
target_link_libraries(fzgx PRIVATE libminiupnpc-static)
if(WIN32)
  target_link_libraries(fzgx PRIVATE ws2_32)
endif()
list(GET _programs ${FZGX_VERSION} _program)
set_target_properties(fzgx PROPERTIES OUTPUT_NAME ${_program})
# Every shader the game was seen to need. They are compiled at the first start, so that no picture waits for one later.
configure_file(data/initial_pipeline_cache.db initial_pipeline_cache.db COPYONLY)
target_link_libraries(fzgx PRIVATE nod::nod gx_bridge aurora::core aurora::gx aurora::vi aurora::pad)
if(WIN32)
  # Below 4 GB like on Linux: the game keeps some pointers in 32 bits.
  target_link_options(fzgx PRIVATE -static -Wl,--image-base=0x10000000,--disable-dynamicbase,--disable-high-entropy-va,--stack=0x800000)
  add_custom_target(module_archives DEPENDS ${MODULE_ARCHIVES})
  add_dependencies(fzgx module_archives)
  target_link_libraries(fzgx PRIVATE -Wl,--whole-archive ${MODULE_ARCHIVES} -Wl,--no-whole-archive)
  target_sources(fzgx PRIVATE src/platform/fzgx.rc)
  include(extern/aurora/cmake/AuroraCopyRuntimeDLLs.cmake)
  aurora_copy_runtime_dlls(fzgx)
elseif(ANDROID)
  # src/android/loader.c puts it below 4 GB.
  target_link_options(fzgx PRIVATE -Wl,--gc-sections,-Bsymbolic,--version-script=${CMAKE_SOURCE_DIR}/src/android/exports.txt)
else()
  target_link_options(fzgx PRIVATE -no-pie -Wl,--gc-sections)
endif()

# What players download: it makes a game of its own from their disc image, out of the folder "parts" beside it (tools/package.sh).
if(NOT ANDROID)
  add_executable(maker src/maker/maker.cpp src/platform/game_files.cpp)
  target_compile_definitions(maker PRIVATE FZGX_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  target_link_libraries(maker PRIVATE nod::nod SDL3::SDL3)
  set_target_properties(maker PROPERTIES OUTPUT_NAME make-fzero-gx)
  if(WIN32)
    target_link_options(maker PRIVATE -static)
  else()
    set_target_properties(maker PROPERTIES BUILD_RPATH "$ORIGIN/parts")
  endif()
endif()
