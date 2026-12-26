# Checks the reader of program containers and the translation to SPIR-V: "ninja ModernProgramsTest", then
# "ModernProgramsTest" for the checks on what the test makes and compiles itself, or "ModernProgramsTest <folder>" to translate
# every program of a player's files as well. ModernProgramsTest.cpp lists the other arguments.
add_executable(ModernProgramsTest EXCLUDE_FROM_ALL
    Allocations.cpp
    Bending.cpp
    Blocks.cpp
    Bones.cpp
    Building.cpp
    Compiled.cpp
    Compiler.cpp
    Damaged.cpp
    Decal.cpp
    EdgeSmoothing.cpp
    FarGround.cpp
    Grass.cpp
    Ground.cpp
    Made.cpp
    Model.cpp
    ModernProgramsTest.cpp
    Passes.cpp
    ProgramList.cpp
    ScreenFog.cpp
    Sky.cpp
    Threads.cpp
    Validator.cpp
    Water.cpp
)

target_link_libraries(ModernProgramsTest
    PRIVATE
        ModernPrograms
        spirv-headers
        zlib
)

target_compile_features(ModernProgramsTest PRIVATE cxx_std_20)

target_compile_options(ModernProgramsTest PRIVATE -Wall -Wextra)

# The validator is the SDK's SPIRV-Tools DLL, loaded when the test runs: its static libraries are for another compiler.
# The small programs of the test are compiled when it runs, by the compiler of DXC_EXECUTABLE.
get_filename_component(SDK_BIN "${DXC_EXECUTABLE}" DIRECTORY)
target_compile_definitions(ModernProgramsTest PRIVATE SPIRV_TOOLS_DLL="${SDK_BIN}/SPIRV-Tools-shared.dll" DXC_EXECUTABLE="${DXC_EXECUTABLE}")
