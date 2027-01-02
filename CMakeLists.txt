cmake_minimum_required(VERSION 3.20)
project(halogen LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# SSE4.1 for ps2_runtime_macros.h (_mm_extract_epi32)
if(NOT MSVC AND NOT CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64|ARM64")
    add_compile_options(-msse4.1)
endif()

# --- ARM64: sse2neon shim (item 39c, mirrors vendor/PS2Recomp/CMakeLists.txt) ---
# halogen adds ps2xIOP/ps2xRuntime as subdirectories directly, so the vendor top-level
# CMakeLists (FetchContent sse2neon v1.9.1, USE_SSE2NEON, NEON flags) never runs in this
# build graph; reproduce that wiring here for ARM targets. x86 path is unchanged.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64|ARM64")
    message(STATUS "ARM target detected, fetching sse2neon (halogen root wiring)")
    include(FetchContent)
    FetchContent_Declare(
        sse2neon
        GIT_REPOSITORY https://github.com/DLTcollab/sse2neon.git
        GIT_TAG v1.9.1
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(sse2neon)

    include_directories(${sse2neon_SOURCE_DIR})
    add_compile_definitions(USE_SSE2NEON)
    # x86 parity for det: MINPS/MAXPS NaN and signed-zero rules, and no a*b+c fused into FMA
    add_compile_definitions(SSE2NEON_PRECISE_MINMAX=1)
    if(NOT MSVC)
        add_compile_options(-ffp-contract=off)
    endif()

    if(NOT APPLE AND NOT MSVC)
        # Linux/other ARM64: NEON flags (Apple and Windows-ARM64 use compiler defaults,
        # same as the vendor wiring)
        add_compile_options(-march=armv8-a+fp+simd)
        include(CheckCXXCompilerFlag)
        check_cxx_compiler_flag("-march=armv8-a+fp+simd+crypto+crc" HALOGEN_ARM_CRYPTO_CRC)
        if(HALOGEN_ARM_CRYPTO_CRC)
            add_compile_options(-march=armv8-a+fp+simd+crypto+crc)
            message(STATUS "Crypto and CRC extensions enabled")
        endif()
    endif()
endif()

# ld64 searches archives repeatedly and rejects GNU --start-group/--end-group.
if(APPLE)
    set(HALOGEN_LINK_GROUP_BEGIN "")
    set(HALOGEN_LINK_GROUP_END "")
else()
    set(HALOGEN_LINK_GROUP_BEGIN -Wl,--start-group)
    set(HALOGEN_LINK_GROUP_END -Wl,--end-group)
endif()

# --- PGO (item 43, gcc): gen instruments, use reads HALOGEN_PGO_DIR (build-dir-relative names) ---
set(HALOGEN_PGO "" CACHE STRING "Profile-guided build: empty (off), gen or use")
set(HALOGEN_PGO_DIR "${CMAKE_SOURCE_DIR}/pgo-data/profile" CACHE PATH "gcda dir read by HALOGEN_PGO=use")
set(HALOGEN_PGO_USE_FLAGS "-fprofile-partial-training" CACHE STRING "Extra flags for HALOGEN_PGO=use")
# Only halogen's own targets (end of file): atomic counters in paraLLEl-GS's worker pool stall the GS.
if(HALOGEN_PGO STREQUAL "gen")
    set(HALOGEN_PGO_FLAGS -fprofile-generate -fprofile-update=atomic -fprofile-dir=pgo-data
                          -fprofile-prefix-path=${CMAKE_BINARY_DIR})
    add_link_options(-fprofile-generate)
elseif(HALOGEN_PGO STREQUAL "use")
    separate_arguments(HALOGEN_PGO_USE_LIST UNIX_COMMAND "${HALOGEN_PGO_USE_FLAGS}")
    set(HALOGEN_PGO_FLAGS -fprofile-use -fprofile-dir=${HALOGEN_PGO_DIR}
                          -fprofile-prefix-path=${CMAKE_BINARY_DIR} -Wno-missing-profile
                          -Wno-error=coverage-mismatch ${HALOGEN_PGO_USE_LIST})
elseif(NOT HALOGEN_PGO STREQUAL "")
    message(FATAL_ERROR "HALOGEN_PGO must be empty, gen or use (got '${HALOGEN_PGO}')")
endif()

# --- Vendor: ps2_runtime static library ---
# Build ps2xRuntime as a subdirectory (brings in raylib via FetchContent)
add_subdirectory(vendor/PS2Recomp/ps2xIOP)
add_subdirectory(vendor/PS2Recomp/ps2xRuntime)

# --- Vendor: parallel-gs (Vulkan GS emulator, LGPL-3.0+) ---
# Consumed as a library via PARALLEL_GS_STANDALONE=ON. Provides targets:
#   parallel-gs, granite-vulkan, granite-util, granite-application-global,
#   granite-application-global-init, granite-volk.
# Optional: skip if vendor tree isn't checked out (headless build still works).
if(EXISTS "${CMAKE_SOURCE_DIR}/vendor/parallel-gs/CMakeLists.txt")
    set(PARALLEL_GS_STANDALONE ON CACHE BOOL "" FORCE)
    add_subdirectory(vendor/parallel-gs EXCLUDE_FROM_ALL)
    set(HALOGEN_HAVE_PARALLEL_GS TRUE)
    find_package(SDL2 REQUIRED)
    if(APPLE) # Granite's timer uses clock_nanosleep, which macOS lacks (item 53)
        target_compile_options(granite-util PRIVATE
            "SHELL:-include ${CMAKE_SOURCE_DIR}/hosts/desktop/macos_granite_compat.h")
    endif()
endif()

# --- Recompiled game code ---
# All 9,395 PS2Recomp-generated .cpp files
# RECOMP_DIR: override for short paths on Windows (e.g. -DRECOMP_DIR=C:/CoN)
if(NOT RECOMP_DIR)
    set(RECOMP_DIR "${CMAKE_SOURCE_DIR}/output/champions-of-norrath-upstream")
endif()
file(GLOB RECOMP_SOURCES CONFIGURE_DEPENDS "${RECOMP_DIR}/*.cpp")

# Item 47: ON builds the generated code as halogen-game.dll/.so/.dylib (README "Bring your own disc").
option(HALOGEN_GAME_MODULE "Build the recompiled game code as a separately loaded module" OFF)
set(HALOGEN_GAME_MODULE_FALLBACK_DIR "${CMAKE_BINARY_DIR}" CACHE PATH
    "Directory searched for the game module after the executable's own (empty: none)")
set(HALOGEN_GAME_ELF_SHA1 "" CACHE STRING "SHA-1 of the ELF the module's code came from (reported only)")

# HALOGEN_RECOMP_PREBUILT=path/librecompiled_game.a: link a library built from the same RECOMP_DIR,
# flags and runtime headers in another tree instead of compiling the 9K files again.
set(HALOGEN_RECOMP_PREBUILT "" CACHE FILEPATH "Prebuilt librecompiled_game.a (empty: build it)")
if(HALOGEN_RECOMP_PREBUILT AND HALOGEN_GAME_MODULE)
    message(FATAL_ERROR "HALOGEN_RECOMP_PREBUILT is a static library; it cannot be the game module")
endif()
if(HALOGEN_RECOMP_PREBUILT)
    add_library(recompiled_game STATIC IMPORTED)
    set_target_properties(recompiled_game PROPERTIES IMPORTED_LOCATION ${HALOGEN_RECOMP_PREBUILT})
else()
# Build as a static library (avoids re-linking 9K objects every time), or as the game module
if(HALOGEN_GAME_MODULE)
    add_library(recompiled_game SHARED ${RECOMP_SOURCES} src/game_module/module_entry.cpp)
else()
    add_library(recompiled_game STATIC ${RECOMP_SOURCES})
endif()
target_include_directories(recompiled_game PRIVATE
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/include
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xIOP/include
    ${RECOMP_DIR}
)

# Unity build: batch files per TU to reduce compiler invocations
# PS2Recomp output is ideal for unity: no static vars, no anonymous namespaces
# GCC handles 50/batch fine; MSVC needs smaller batches (memory pressure)
if(MSVC)
    set(UNITY_BATCH 10)  # 9,395 -> 940 TUs (MSVC memory-hungry with generated code)
else()
    set(UNITY_BATCH 50)  # 9,395 -> 188 TUs
endif()
set_target_properties(recompiled_game PROPERTIES
    UNITY_BUILD ON
    UNITY_BUILD_BATCH_SIZE ${UNITY_BATCH}
)

# Suppress warnings in generated code
if(MSVC)
    target_compile_options(recompiled_game PRIVATE /W0 /Z7 /Od /bigobj)
else()
    # Generated code opt level; wrapv/no-strict-aliasing keep guest integer and aliasing semantics
    set(HALOGEN_RECOMP_OPT "-O1" CACHE STRING "Optimization flags for the recompiled game code (was -O0)")
    separate_arguments(HALOGEN_RECOMP_OPT_LIST UNIX_COMMAND "${HALOGEN_RECOMP_OPT}")
    if(NOT HALOGEN_RECOMP_OPT STREQUAL "-O0")
        list(APPEND HALOGEN_RECOMP_OPT_LIST -fwrapv -fno-strict-aliasing)
    endif()
    target_compile_options(recompiled_game PRIVATE -w ${HALOGEN_RECOMP_OPT_LIST})
endif()
endif() # HALOGEN_RECOMP_PREBUILT

if(HALOGEN_GAME_MODULE)
    # Source-level settings only, so the generated TUs compile exactly as in the static build.
    set_source_files_properties(src/game_module/module_entry.cpp PROPERTIES
        SKIP_UNITY_BUILD_INCLUSION ON
        INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/include"
        COMPILE_DEFINITIONS "HALOGEN_GAME_NAME=\"SLUS_205.65\";HALOGEN_GAME_ELF_SHA1=\"${HALOGEN_GAME_ELF_SHA1}\"")
    set_target_properties(recompiled_game PROPERTIES PREFIX "" OUTPUT_NAME halogen-game DEFINE_SYMBOL "")
    if(APPLE)
        set_target_properties(recompiled_game PROPERTIES SUFFIX ".dylib")
        target_link_options(recompiled_game PRIVATE -undefined dynamic_lookup
            "LINKER:-exported_symbol,_halogen_game_module_info")
    elseif(WIN32)
        target_link_options(recompiled_game PRIVATE -static)
    else()
        set_target_properties(recompiled_game PROPERTIES SUFFIX ".so")
        # Only the entry is exported, so calls between generated functions bind directly.
        target_link_options(recompiled_game PRIVATE
            "LINKER:--version-script=${CMAKE_SOURCE_DIR}/src/game_module/halogen-game.map")
        if(NOT MSVC)
            target_compile_options(recompiled_game PRIVATE -fno-semantic-interposition)
        endif()
    endif()

    add_library(halogen_game_loader STATIC src/game_module/loader.cpp src/game_module/forwarders.cpp)
    target_include_directories(halogen_game_loader PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/include
        ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel
        ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xIOP/include
    )
    target_compile_definitions(halogen_game_loader PRIVATE PS2X_GAME_MODULE_HOST=1
        "HALOGEN_GAME_MODULE_FALLBACK_DIR=\"${HALOGEN_GAME_MODULE_FALLBACK_DIR}\"")
    target_link_libraries(halogen_game_loader PUBLIC ${CMAKE_DL_LIBS})
    # Every host-side TU sees the table through g_ps2GeneratedFunctionTable.
    target_compile_definitions(ps2_runtime PUBLIC PS2X_GAME_MODULE_HOST=1)
    set(HALOGEN_GAME_LIB halogen_game_loader)
else()
    set(HALOGEN_GAME_LIB recompiled_game)
endif()

# [tmp] round 3 item 1 tracker definitions REMOVED by item 3 (they add a check to every
# recompiled call and distort speed measurement). Re-add only for trace runs.

# halogen and halogen-headless call generated functions by name: static builds only.
if(NOT HALOGEN_GAME_MODULE)
# --- Halogen executable ---
add_executable(halogen
    vendor/PS2Recomp/ps2xRuntime/src/main.cpp

    
    
)
target_include_directories(halogen PRIVATE
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/include
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xIOP/include
    ${RECOMP_DIR}
)
target_link_libraries(halogen PRIVATE
    ${HALOGEN_LINK_GROUP_BEGIN}
    recompiled_game
    ps2_runtime
    ${HALOGEN_LINK_GROUP_END}
    raylib
)

if(MSVC)
    target_compile_options(halogen PRIVATE /Z7)
endif()

# --- Halogen headless executable (no Raylib / no window) ---
# For crash-driven development: runs the dispatch loop on the main thread
# with function tracing, crash dumps, and call limits.
add_executable(halogen-headless
    src/main_headless.cpp
    src/register_functions_gen.cpp
    src/native/profile.cpp
    

    
    
)
target_include_directories(halogen-headless PRIVATE
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/include
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xIOP/include
    ${RECOMP_DIR}
)
# Link ps2_runtime (for dispatchLoop, loadELF, memory, etc.) and
# recompiled_game, but NOT raylib -- raylib_stubs_headless.cpp provides
# no-op stubs for the raylib symbols that ps2_runtime.a references.
target_link_libraries(halogen-headless PRIVATE
    recompiled_game
    ps2_runtime
)
if(MSVC)
    target_compile_options(halogen-headless PRIVATE /Z7)
endif()
endif() # NOT HALOGEN_GAME_MODULE

# --- Halogen GUI executable (Vulkan window via SDL2 + parallel-gs) ---
# Task #3320: live paraLLEl-GS integration. Renders real GIF DMA to a Vulkan
# window instead of dumping to .gs files. M1: identical to headless (proves
# CMake wiring). M2+: swap main_headless.cpp for main_gui.cpp with SDL2 window
# + Vulkan swapchain + GSInterface init.
if(HALOGEN_HAVE_PARALLEL_GS)
    add_executable(halogen-gui
        src/main_gui.cpp
        src/native/profile.cpp
    )
    target_include_directories(halogen-gui PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/include
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xIOP/include
        ${RECOMP_DIR}
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/gs
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/dump
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/Granite/vulkan
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/Granite/util
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/Granite/math
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/Granite/third_party/volk
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/Granite/third_party/khronos/vulkan-headers/include
    )
    target_link_libraries(halogen-gui PRIVATE
        ${HALOGEN_LINK_GROUP_BEGIN}
        ${HALOGEN_GAME_LIB}
        ps2_runtime
        ${HALOGEN_LINK_GROUP_END}
        parallel-gs
        parallel-gs-dump
        granite-vulkan
        granite-util
        granite-volk
        SDL2::SDL2
    )
    if(MSVC)
        target_compile_options(halogen-gui PRIVATE /Z7)
    endif()
endif()


# --- Halogen render executable (GS rendering + null platform EGL) ---
# Like headless but with real GS command processing. Uses latchHostPresentationFrame()
# to extract the framebuffer every frame and blit it via the Platform API.
# On Linux: uses EGL surfaceless configless context (no display server needed).
# On Windows/macOS: would use native window platform via platform_raylib.cpp.
# Item 56: the CoN profile compiled into profile.cpp, so hosts without profiles/ still resolve.
set(HALOGEN_PROFILE_JSON "${CMAKE_SOURCE_DIR}/profiles/SLUS_205.65.json")
set(HALOGEN_PROFILE_INC "${CMAKE_BINARY_DIR}/generated/profile_embed.inc")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${HALOGEN_PROFILE_JSON}")
file(READ "${HALOGEN_PROFILE_JSON}" _halo_profile_text)
file(WRITE "${HALOGEN_PROFILE_INC}.tmp"
    "constexpr char kEmbeddedProfile[] = R\"HALOGENJSON(${_halo_profile_text})HALOGENJSON\";\n")
configure_file("${HALOGEN_PROFILE_INC}.tmp" "${HALOGEN_PROFILE_INC}" COPYONLY)
set_source_files_properties(src/native/profile.cpp PROPERTIES
    COMPILE_DEFINITIONS "HALOGEN_PROFILE_EMBED=\"${HALOGEN_PROFILE_INC}\""
    OBJECT_DEPENDS "${HALOGEN_PROFILE_INC}")

# Hand-written game functions (function grind); compiled into executables so registrars run.
file(GLOB HALOGEN_GAME_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/game/*.cpp")

add_executable(halogen-render
    src/main_headless_render.cpp
    hosts/shared/halogen_gs_dump.cpp  # r6.39h: shared PCSX2-format GS dump writer
    src/load_save.cpp  # --load-save CARD:SLOT
    src/savestate.cpp  # --save-state/--load-state (item 39n)
    ${HALOGEN_GAME_SOURCES}
    src/core/halogen_display.cpp  # shared display decode (round 5 item 5)
    $<IF:$<PLATFORM_ID:Darwin>,src/platform_cpu.cpp,src/platform_null.cpp>
    src/native_raster.cpp
    src/native/vu_world.cpp  # native VU1 world programs (item 24)
    src/native/engine_draw.cpp  # engine-level draw list (item 25)
    src/native/engine_tex.cpp  # HALOGEN_GPU_DRAW texture tap
    src/native/cave_prof.cpp  # HALOGEN_CAVELOG (item 28)
    src/native/fps_mode.cpp  # HALOGEN_FPS_MODE (item 30)
    src/native/test_godmode.cpp  # HALOGEN_TEST_GODMODE (item 39g)
    src/native/draw_distance.cpp  # HALOGEN_DRAW_DISTANCE (item 34)
    src/native/tex_stream.cpp  # world texture streaming budget
    src/native/water.cpp  # HALOGEN_NATIVE_WATER (item 50)
    src/native/engine_fx.cpp  # GPU-frame effects (particles)
    src/native/engine_2d.cpp  # HUD capture for HALOGEN_GPU_DRAW
    src/native/engine_2d_classify.cpp
    src/native/ee_sampler.cpp  # [tmp] item 39d: HALOGEN_FPLOG=samp EE sampler (Linux port)
    src/native/native_iop.cpp  # HALOGEN_NATIVE_IOP / HALOGEN_IOPSTAT (item 26)
    src/native/profile.cpp  # HALOGEN_PROFILE hook comparison (item 31d)
    src/native/snd/spu2.cpp  # native SPU2 mixer (item 33)
    src/native/snd/native_sound.cpp  # HALOGEN_AUDIO: sdremote + HELLO on the mixer
    # Game-specific memory layout override for SLUS_205.65 (game_overrides):
    # compiled into the executable directly so its static AutoRegister runs;
    # a static-library member would be dropped at link time (no exported
    # symbols). Other executables booting CoN can add the same source.
    vendor/PS2Recomp/ps2xRuntime/src/lib/game_overrides_champions_of_norrath.cpp
)
target_include_directories(halogen-render PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/hosts/shared
    ${CMAKE_SOURCE_DIR}/src/game
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/include
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xIOP/include
    ${RECOMP_DIR}
)
target_link_libraries(halogen-render PRIVATE
    ${HALOGEN_LINK_GROUP_BEGIN}
    ${HALOGEN_GAME_LIB}
    ps2_runtime
    ${HALOGEN_LINK_GROUP_END}
    $<$<NOT:$<PLATFORM_ID:Darwin>>:EGL>
    $<$<NOT:$<PLATFORM_ID:Darwin>>:GL>
    dl
)
if(MSVC)
    target_compile_options(halogen-render PRIVATE /Z7)
endif()

# Replay test for the function grind: checks src/game overrides against recorded traces.
if(NOT WIN32)
add_executable(halogen-grind-replay tools/grind_replay.cpp ${HALOGEN_GAME_SOURCES}
    src/native/profile.cpp)  # grind.cpp resolves override addresses through the profile
target_include_directories(halogen-grind-replay PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src/game
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/include
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xIOP/include
    ${RECOMP_DIR}
)
target_link_libraries(halogen-grind-replay PRIVATE
    ${HALOGEN_LINK_GROUP_BEGIN}
    ${HALOGEN_GAME_LIB}
    ps2_runtime
    ${HALOGEN_LINK_GROUP_END}
    dl
)
if(APPLE)
    # ld64 rejects an undefined weak reference unless told; vu_world.cpp is not in this tool.
    target_link_options(halogen-grind-replay PRIVATE
        "LINKER:-U,__Z16HalogenNativeVu0jR8VU1StatePhjPKh"
        "LINKER:-U,__Z16HalogenNativeVu1jR8VU1StatePhjRNSt3__16vectorIhNS2_9allocatorIhEEEE")
endif()
endif()

# --- Halogen platform hosts (round 5 item 5) ---
# The core (include/halogen_platform.h + src/core/) is free of OS and graphics
# headers; hosts may use whatever their platform gives them.
add_library(halogen_core STATIC
    src/core/halogen_core.cpp
    src/core/halogen_display.cpp
    src/load_save.cpp  # config load_save_card / load_save_slot
    src/native/profile.cpp  # hook profile lookup (items 31d/31e)
    src/native/native_iop.cpp  # sound RPC routing, installed only with HALOGEN_AUDIO
    src/native/snd/spu2.cpp  # native SPU2 mixer (item 33)
    src/native/snd/native_sound.cpp
)
target_include_directories(halogen_core PUBLIC
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/include
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel
    ${CMAKE_SOURCE_DIR}/vendor/PS2Recomp/ps2xIOP/include
    ${RECOMP_DIR}
)

# The reference host needs zlib; Windows cross builds only ship the Windows host.
if(NOT WIN32)
find_package(ZLIB REQUIRED)

add_executable(halogen-reference-host
    hosts/reference/main.cpp
    hosts/shared/halogen_gs_dump.cpp
    src/native/vu_world.cpp  # strong HalogenNativeVu1: HALOGEN_NATIVE_VU works in this host
    src/native/engine_draw.cpp  # draw list (item 25); the core installs it
    src/native/engine_tex.cpp  # HALOGEN_GPU_DRAW texture tap
    src/native/cave_prof.cpp  # HALOGEN_CAVELOG (item 28)
    src/native/fps_mode.cpp  # HALOGEN_FPS_MODE (item 30)
    src/native/test_godmode.cpp  # HALOGEN_TEST_GODMODE (item 39g)
    src/native/draw_distance.cpp  # HALOGEN_DRAW_DISTANCE (item 34)
    src/native/tex_stream.cpp  # world texture streaming budget
    src/native/water.cpp  # HALOGEN_NATIVE_WATER (item 50)
    src/native/engine_fx.cpp
    src/native/engine_2d.cpp  # HUD capture for HALOGEN_GPU_DRAW
    src/native/engine_2d_classify.cpp
    # CoN memory-layout override: compiled into the executable so its static
    # AutoRegister runs (same reason halogen-render lists it).
    vendor/PS2Recomp/ps2xRuntime/src/lib/game_overrides_champions_of_norrath.cpp
)
target_include_directories(halogen-reference-host PRIVATE
    ${CMAKE_SOURCE_DIR}/hosts/shared
)
target_link_libraries(halogen-reference-host PRIVATE
    ${HALOGEN_LINK_GROUP_BEGIN}
    halogen_core
    ${HALOGEN_GAME_LIB}
    ps2_runtime
    ${HALOGEN_LINK_GROUP_END}
    ZLIB::ZLIB
)
endif()

if(HALOGEN_HAVE_PARALLEL_GS AND NOT WIN32)
    # HALOGEN_GPU_DRAW renderer on Linux Vulkan, fed by record-mode files (docs/native-render.md 5)
    add_executable(halogen-ed-gpu tools/enginedraw/ed_gpu.cpp hosts/desktop/gpu_draw.cpp hosts/desktop/gpu_draw_fx.cpp
        hosts/desktop/gpu_draw_tex.cpp
        hosts/desktop/gpu_draw_2d.cpp src/native/engine_2d_classify.cpp)
    target_include_directories(halogen-ed-gpu PRIVATE
        ${CMAKE_SOURCE_DIR}/hosts/desktop
        ${CMAKE_SOURCE_DIR}/src/native
    )
    target_link_libraries(halogen-ed-gpu PRIVATE granite-vulkan granite-util granite-volk)
endif()

if(HALOGEN_HAVE_PARALLEL_GS)
    # Item 39i: one desktop host for Windows, Linux and macOS. Windows keeps the
    # target name halogen-windows-host (launchers, winbridge and regress build it
    # by name); Linux/macOS build the same sources as halogen-desktop. The OS
    # boundary is platform_win.cpp / platform_posix.cpp plus the two EE sampler
    # ports: Windows' thread-suspend sampler here, src/native's signal-based one
    # on Linux (macOS takes its no-op arm).
    if(WIN32)
        set(HALOGEN_DESKTOP_TARGET halogen-windows-host)
        set(HALOGEN_DESKTOP_PLATFORM hosts/desktop/platform_win.cpp hosts/desktop/ee_sampler.cpp)
    else()
        set(HALOGEN_DESKTOP_TARGET halogen-desktop)
        set(HALOGEN_DESKTOP_PLATFORM hosts/desktop/platform_posix.cpp src/native/ee_sampler.cpp)
    endif()
    add_executable(${HALOGEN_DESKTOP_TARGET}
        hosts/desktop/main.cpp
        ${HALOGEN_DESKTOP_PLATFORM}
        hosts/desktop/gpu_draw.cpp
        hosts/desktop/gpu_draw_tex.cpp
        hosts/desktop/gpu_draw_fx.cpp
        hosts/desktop/gpu_draw_2d.cpp  # HUD pass
        hosts/shared/halogen_gs_dump.cpp
        src/native/vu_world.cpp  # strong HalogenNativeVu1: HALOGEN_NATIVE_VU works in this host
    src/native/engine_draw.cpp  # draw list (item 25); the core installs it
    src/native/engine_tex.cpp  # HALOGEN_GPU_DRAW texture tap
    src/native/cave_prof.cpp  # HALOGEN_CAVELOG (item 28)
    src/native/fps_mode.cpp  # HALOGEN_FPS_MODE (item 30)
    src/native/test_godmode.cpp  # HALOGEN_TEST_GODMODE (item 39g)
    src/native/draw_distance.cpp  # HALOGEN_DRAW_DISTANCE (item 34)
    src/native/tex_stream.cpp  # world texture streaming budget
    src/native/water.cpp  # HALOGEN_NATIVE_WATER (item 50)
    src/native/engine_fx.cpp
    src/native/engine_2d.cpp  # HUD capture for HALOGEN_GPU_DRAW
    src/native/engine_2d_classify.cpp
        vendor/PS2Recomp/ps2xRuntime/src/lib/game_overrides_champions_of_norrath.cpp
    )
    target_include_directories(${HALOGEN_DESKTOP_TARGET} PRIVATE
        ${CMAKE_SOURCE_DIR}/hosts/shared
        ${CMAKE_SOURCE_DIR}/src/native
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/gs
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/dump
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/Granite/vulkan
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/Granite/util
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/Granite/math
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/Granite/third_party/volk
        ${CMAKE_SOURCE_DIR}/vendor/parallel-gs/Granite/third_party/khronos/vulkan-headers/include
    )
    # Item 39m: build id in the pipeline-cache filename (the blob itself validates the
    # driver UUID). Configured once: re-run cmake after new commits to rotate the id.
    execute_process(COMMAND git -C "${CMAKE_SOURCE_DIR}" rev-parse --short HEAD
                    OUTPUT_VARIABLE HALOGEN_GIT_HASH OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(NOT HALOGEN_GIT_HASH)
        set(HALOGEN_GIT_HASH "nogit")
    endif()
    target_compile_definitions(${HALOGEN_DESKTOP_TARGET} PRIVATE
        HALOGEN_BUILD_ID="${HALOGEN_GIT_HASH}-${CMAKE_CXX_COMPILER_ID}")
    target_link_libraries(${HALOGEN_DESKTOP_TARGET} PRIVATE
        ${HALOGEN_LINK_GROUP_BEGIN}
        halogen_core
        ${HALOGEN_GAME_LIB}
        ps2_runtime
        ${HALOGEN_LINK_GROUP_END}
        parallel-gs
        parallel-gs-dump
        granite-vulkan
        granite-util
        granite-volk
        SDL2::SDL2
    )
endif()


# [tmp] item 39e: hot-function link order. Default off. Configure with
# HALOGEN_SYMBOL_ORDERING=<file> (make winhost-llvm-configure HALOGEN_SYMBOL_ORDERING=...)
# to compile the big code targets with -ffunction-sections and let lld place the symbols
# listed in <file> first, hottest first. tools/hot_order.py emits that list from an
# [eesamp] sampler log (mangled names). The Linux and gcc-mingw builds never set it.
set(HALOGEN_SYMBOL_ORDERING "" CACHE FILEPATH
    "symbol order file for halogen-windows-host /order: (empty = off)")
if(HALOGEN_SYMBOL_ORDERING AND TARGET halogen-windows-host)
    foreach(_halo_order_tgt recompiled_game ps2_runtime halogen_core)
        if(TARGET ${_halo_order_tgt})
            target_compile_options(${_halo_order_tgt} PRIVATE -ffunction-sections)
        endif()
    endforeach()
    # lld-link's /order takes the file behind an '@' (MSVC convention); the COFF-mode
    # ld.lld clang invokes does not accept --symbol-ordering-file. Verified on a toy
    # link: -Wl,/order:@file with -ffunction-sections reorders COMDAT function sections.
    target_link_options(halogen-windows-host PRIVATE
        "-Wl,/order:@${HALOGEN_SYMBOL_ORDERING}")
    # relink automatically when the order file is regenerated
    set_property(TARGET halogen-windows-host APPEND
        PROPERTY LINK_DEPENDS ${HALOGEN_SYMBOL_ORDERING})
endif()

# --- Game module hosts (item 47) ---
if(HALOGEN_GAME_MODULE)
    foreach(t halogen-render halogen-gui halogen-grind-replay halogen-reference-host ${HALOGEN_DESKTOP_TARGET})
        if(TARGET ${t})
            set_target_properties(${t} PROPERTIES ENABLE_EXPORTS ON)
            if(NOT WIN32)
                add_dependencies(${t} recompiled_game)
            endif()
        endif()
    endforeach()
    if(TARGET halogen_core)
        target_compile_definitions(halogen_core PRIVATE PS2X_GAME_MODULE_HOST=1)
    endif()
    if(WIN32 AND TARGET halogen-windows-host)
        # The exe exports the runtime API the generated code calls; the module links its import library.
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        set(HALOGEN_HOST_DEF ${CMAKE_BINARY_DIR}/halogen-host-exports.def)
        add_custom_command(OUTPUT ${HALOGEN_HOST_DEF}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/byod/gen_exports.py
                    --nm ${CMAKE_NM} --out ${HALOGEN_HOST_DEF} $<TARGET_FILE:ps2_runtime>
            DEPENDS ps2_runtime ${CMAKE_SOURCE_DIR}/tools/byod/gen_exports.py
            COMMENT "Exporting the runtime API from halogen-windows-host")
        add_custom_target(halogen_host_exports DEPENDS ${HALOGEN_HOST_DEF})
        add_dependencies(halogen-windows-host halogen_host_exports)
        target_link_options(halogen-windows-host PRIVATE ${HALOGEN_HOST_DEF})
        set_property(TARGET halogen-windows-host APPEND PROPERTY LINK_DEPENDS ${HALOGEN_HOST_DEF})
        target_link_libraries(recompiled_game PRIVATE halogen-windows-host)
    endif()
endif()

if(HALOGEN_PGO_FLAGS)
    foreach(t recompiled_game ps2_runtime ps2_iop halogen_core halogen-windows-host)
        if(TARGET ${t})
            target_compile_options(${t} PRIVATE ${HALOGEN_PGO_FLAGS})
            if(HALOGEN_PGO STREQUAL "use" AND NOT t STREQUAL "recompiled_game") # threads race value counters
                target_compile_options(${t} PRIVATE -fprofile-correction)
            endif()
        endif()
    endforeach()
    if(HALOGEN_PGO STREQUAL "use" AND TARGET recompiled_game) # postreload gcse: hours on register_functions
        target_compile_options(recompiled_game PRIVATE -fno-gcse-after-reload)
    endif()
    if(HALOGEN_PGO STREQUAL "gen" AND TARGET halogen-windows-host)
        target_compile_definitions(halogen-windows-host PRIVATE HALOGEN_PGO_GEN=1)
    endif()
endif()
