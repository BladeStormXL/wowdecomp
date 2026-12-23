# x64 Windows with clang for mingw-w64 (llvm-mingw): from LLVM_MINGW_ROOT, the PATH, or the usual install folders.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
set(LLVM_MINGW_ROOT "$ENV{LLVM_MINGW_ROOT}" CACHE PATH "Root of an llvm-mingw install (its bin/ holds x86_64-w64-mingw32-clang++)")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES LLVM_MINGW_ROOT)

set(_hints "")
if (LLVM_MINGW_ROOT)
    set(_hints "${LLVM_MINGW_ROOT}/bin")
endif ()
# HINTS come before the PATH, PATHS after it.
find_program(LLVM_MINGW_CC NAMES x86_64-w64-mingw32-clang
    HINTS ${_hints}
    PATHS "$ENV{LOCALAPPDATA}/Programs/llvm-mingw/bin" "$ENV{HOME}/.local/opt/llvm-mingw/bin"
    REQUIRED)
get_filename_component(_bin "${LLVM_MINGW_CC}" DIRECTORY)

set(CMAKE_C_COMPILER "${LLVM_MINGW_CC}")
find_program(LLVM_MINGW_CXX NAMES x86_64-w64-mingw32-clang++ HINTS "${_bin}" REQUIRED)
set(CMAKE_CXX_COMPILER "${LLVM_MINGW_CXX}")
find_program(LLVM_MINGW_RC NAMES x86_64-w64-mingw32-windres HINTS "${_bin}" REQUIRED)
set(CMAKE_RC_COMPILER "${LLVM_MINGW_RC}")
