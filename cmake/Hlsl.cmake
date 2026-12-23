# HLSL compiled to SPIR-V when the client is built, and embedded in it as arrays of words: nothing is compiled when the
# game runs.
#
#   wowdecomp_add_hlsl(<target> <file.hlsl> ENTRY <entry> PROFILE <vs_6_6, ps_6_6, cs_6_6...> [NAME <name>]
#                      [DEFINITIONS <A=1>...])
#
# compiles one entry point into <Shaders/name.h> on the target's include path: "constexpr uint32_t GxVk::Shaders::<name>[]".
# The name is the entry's unless NAME gives another. Includes are looked for from the repository's root and beside the file;
# a change in any of them compiles the shader again.
#
# DXC is DXC_EXECUTABLE when set, else the one of the Vulkan SDK (VULKAN_SDK, then the newest in C:/VulkanSDK), else the
# one on the PATH. It has to know vk::BufferPointer: release 1.9.2602 is the oldest that compiles our programs right (1.8.2505,
# the first that has the type, gives SPIR-V the validator refuses).

file(GLOB _dxc_hints "C:/VulkanSDK/*/Bin")
list(SORT _dxc_hints COMPARE NATURAL ORDER DESCENDING)
if (DEFINED ENV{VULKAN_SDK})
    file(TO_CMAKE_PATH "$ENV{VULKAN_SDK}" _dxc_sdk)
    list(PREPEND _dxc_hints "${_dxc_sdk}/Bin" "${_dxc_sdk}/bin")
endif ()
find_program(DXC_EXECUTABLE NAMES dxc HINTS ${_dxc_hints} DOC "The DirectX shader compiler, with its SPIR-V back end")

if (NOT DXC_EXECUTABLE)
    message(FATAL_ERROR "The client's shaders are compiled with DXC, which was not found: install the Vulkan SDK (https://vulkan.lunarg.com), or pass -DDXC_EXECUTABLE=<path to dxc>.")
endif ()

execute_process(
    COMMAND "${DXC_EXECUTABLE}" -spirv -fspv-target-env=vulkan1.3 -HV 2021 -Zpr -O3 -T vs_6_6 -E Check
        -Fo "${CMAKE_BINARY_DIR}/CheckDxc.spv" "${CMAKE_CURRENT_LIST_DIR}/CheckDxc.hlsl"
    RESULT_VARIABLE _dxc_result OUTPUT_VARIABLE _dxc_output ERROR_VARIABLE _dxc_output)

if (NOT _dxc_result EQUAL 0)
    execute_process(COMMAND "${DXC_EXECUTABLE}" --version OUTPUT_VARIABLE _dxc_version ERROR_VARIABLE _dxc_version OUTPUT_STRIP_TRAILING_WHITESPACE)
    message(FATAL_ERROR "This DXC does not compile the pointers (vk::BufferPointer) of the client's shaders:\n"
        "  ${DXC_EXECUTABLE}\n  ${_dxc_version}\n"
        "Version 1.9.2602 or a later one is needed: install a newer Vulkan SDK (https://vulkan.lunarg.com) or a release of https://github.com/microsoft/DirectXShaderCompiler, or pass -DDXC_EXECUTABLE=<path to dxc>.\n"
        "It says:\n${_dxc_output}")
endif ()

set(_WOWDECOMP_COMPILE_HLSL "${CMAKE_CURRENT_LIST_DIR}/CompileHlsl.cmake")

# The dependency file has absolute paths: CMake translates them for the generator.
cmake_policy(SET CMP0116 NEW)

function(wowdecomp_add_hlsl target source)
    cmake_parse_arguments(ARG "" "ENTRY;PROFILE;NAME" "DEFINITIONS" ${ARGN})
    if (NOT ARG_ENTRY OR NOT ARG_PROFILE)
        message(FATAL_ERROR "wowdecomp_add_hlsl(${target} ${source}): ENTRY and PROFILE are needed.")
    endif ()
    if (NOT ARG_NAME)
        set(ARG_NAME ${ARG_ENTRY})
    endif ()

    get_filename_component(source "${source}" ABSOLUTE)
    set(include_dir "${CMAKE_CURRENT_BINARY_DIR}/hlsl/${target}")
    set(header "${include_dir}/Shaders/${ARG_NAME}.h")
    set(depfile "${include_dir}/${ARG_NAME}.d")

    add_custom_command(
        OUTPUT "${header}"
        COMMAND "${CMAKE_COMMAND}"
            "-DDXC=${DXC_EXECUTABLE}"
            "-DSOURCE=${source}"
            "-DENTRY=${ARG_ENTRY}"
            "-DPROFILE=${ARG_PROFILE}"
            "-DNAME=${ARG_NAME}"
            "-DDEFINITIONS=${ARG_DEFINITIONS}"
            "-DINCLUDE_DIR=${CMAKE_SOURCE_DIR}"
            "-DHEADER=${header}"
            "-DDEPFILE=${depfile}"
            -P "${_WOWDECOMP_COMPILE_HLSL}"
        DEPENDS "${source}" "${_WOWDECOMP_COMPILE_HLSL}" "${DXC_EXECUTABLE}"
        DEPFILE "${depfile}"
        COMMENT "Compiling HLSL ${ARG_NAME} (${ARG_PROFILE})"
        VERBATIM
    )

    target_sources(${target} PRIVATE "${header}")
    target_include_directories(${target} PRIVATE "${include_dir}")
endfunction()
