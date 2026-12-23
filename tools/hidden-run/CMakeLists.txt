# hidden-run: starts a program on a desktop that is never shown, with a limit of time and of memory. The scripts that
# play a test program use it, so that no window, focus or message box reaches the screen. "ninja HiddenRun".
add_executable(HiddenRun EXCLUDE_FROM_ALL HiddenRun.cpp)

set_target_properties(HiddenRun PROPERTIES
    OUTPUT_NAME hidden-run
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/Win
)

target_compile_features(HiddenRun PRIVATE cxx_std_17)
