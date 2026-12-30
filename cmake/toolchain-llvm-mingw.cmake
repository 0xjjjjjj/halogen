# Cross toolchain: llvm-mingw clang (UCRT, native TLS) -> x86_64 Windows exe.
# Round 6 item 39b: same sources and flags as hosts/windows/mingw-w64-gcc.cmake,
# but clang's native thread_local avoids __emutls_get_address/pthread_getspecific.
# Override the toolchain root with -DLLVM_MINGW_ROOT=... or $LLVM_MINGW_ROOT.
if(NOT LLVM_MINGW_ROOT)
    if(DEFINED ENV{LLVM_MINGW_ROOT})
        set(LLVM_MINGW_ROOT "$ENV{LLVM_MINGW_ROOT}")
    else()
        set(LLVM_MINGW_ROOT "$ENV{HOME}/opt/llvm-mingw-20261215-ucrt-ubuntu-22.04-x86_64")
    endif()
endif()
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER ${LLVM_MINGW_ROOT}/bin/x86_64-w64-mingw32-clang)
set(CMAKE_CXX_COMPILER ${LLVM_MINGW_ROOT}/bin/x86_64-w64-mingw32-clang++)
set(CMAKE_RC_COMPILER ${LLVM_MINGW_ROOT}/bin/x86_64-w64-mingw32-windres)
set(CMAKE_FIND_ROOT_PATH ${LLVM_MINGW_ROOT}/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
# Static libc++/libunwind/winpthread/CRT so the exe needs no DLL beyond SDL2.dll,
# matching the gcc-mingw build's -static link (clang has no libstdc++ to go static).
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
