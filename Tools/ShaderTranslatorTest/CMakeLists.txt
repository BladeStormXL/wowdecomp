# Translates the game's .bls files and validates the SPIR-V: "ninja ShaderTranslatorTest", then
# "ShaderTranslatorTest <files or folders>". The translator is compiled here rather than taken from Gx, which needs the
# whole client.
file(GLOB TRANSLATOR_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Engine/Source/Gx/Vulkan/Translator/*.cpp")

add_executable(ShaderTranslatorTest EXCLUDE_FROM_ALL
    ShaderTranslatorTest.cpp
    ${TRANSLATOR_SOURCES}
)

wowdecomp_add_hlsl(ShaderTranslatorTest ${CMAKE_SOURCE_DIR}/Engine/Source/Gx/Vulkan/Translator/Fixed.hlsl ENTRY FixedVs PROFILE vs_6_6)
wowdecomp_add_hlsl(ShaderTranslatorTest ${CMAKE_SOURCE_DIR}/Engine/Source/Gx/Vulkan/Translator/Fixed.hlsl ENTRY FixedPs PROFILE ps_6_6)

target_include_directories(ShaderTranslatorTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(ShaderTranslatorTest
    PRIVATE
        spirv-headers
        unordered_dense
)

target_compile_features(ShaderTranslatorTest PRIVATE cxx_std_20)

# The validator is the SDK's SPIRV-Tools DLL, loaded when the test runs: its static libraries are for another compiler.
get_filename_component(SDK_BIN "${DXC_EXECUTABLE}" DIRECTORY)
target_compile_definitions(ShaderTranslatorTest PRIVATE SPIRV_TOOLS_DLL="${SDK_BIN}/SPIRV-Tools-shared.dll")

wowdecomp_ide_layout()
