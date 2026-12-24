# Checks the reader of program containers and the translation to SPIR-V: "ninja ModernProgramsTest", then
# "ModernProgramsTest" for the checks on what the test makes itself, or "ModernProgramsTest <folder>" to translate
# every program of a player's files as well. ModernProgramsTest.cpp lists the other arguments.
add_executable(ModernProgramsTest EXCLUDE_FROM_ALL
    Damaged.cpp
    Ground.cpp
    Made.cpp
    ModernProgramsTest.cpp
    Validator.cpp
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
get_filename_component(SDK_BIN "${DXC_EXECUTABLE}" DIRECTORY)
target_compile_definitions(ModernProgramsTest PRIVATE SPIRV_TOOLS_DLL="${SDK_BIN}/SPIRV-Tools-shared.dll")
