# Compiles one HLSL entry point to SPIR-V and writes it as a header, with the dependency file of its includes. Run by
# wowdecomp_add_hlsl (Hlsl.cmake).

get_filename_component(directory "${HEADER}" DIRECTORY)
file(MAKE_DIRECTORY "${directory}")
set(spirv "${HEADER}.spv")

# HLSL's rules for Vulkan 1.3, row-major matrices like the C++ side, optimised, warnings as errors.
set(arguments -spirv -fspv-target-env=vulkan1.3 -HV 2021 -Zpr -O3 -WX -T ${PROFILE} -E ${ENTRY} -I "${INCLUDE_DIR}")
foreach (definition IN LISTS DEFINITIONS)
    list(APPEND arguments -D ${definition})
endforeach ()

execute_process(COMMAND "${DXC}" ${arguments} -Fo "${spirv}" "${SOURCE}" RESULT_VARIABLE result ERROR_VARIABLE output OUTPUT_VARIABLE output)
if (NOT result EQUAL 0)
    message(FATAL_ERROR "${SOURCE}: ${ENTRY} (${PROFILE}) does not compile:\n${output}")
endif ()

# Asked for its dependencies, DXC only lists them: "<output>: <file> \<newline> <file>...", with spaces and backslashes as
# they are. The rule is written again as the generators read it.
execute_process(COMMAND "${DXC}" ${arguments} -M "${SOURCE}" RESULT_VARIABLE result OUTPUT_VARIABLE listing ERROR_VARIABLE output)
if (NOT result EQUAL 0)
    message(FATAL_ERROR "${SOURCE}: the includes of ${ENTRY} cannot be listed:\n${output}")
endif ()

string(REPLACE "\r" "" listing "${listing}")
string(REGEX REPLACE " \\\\\n *" ";" files "${listing}")
string(REPLACE " " "\\ " rule "${HEADER}")
string(APPEND rule ":")
set(first TRUE)
foreach (file IN LISTS files)
    if (first)
        # The source, after the rule's target; the build knows it already.
        set(first FALSE)
        continue()
    endif ()
    string(STRIP "${file}" file)
    string(REPLACE "\\" "/" file "${file}")
    string(REPLACE " " "\\ " file "${file}")
    if (file)
        string(APPEND rule " \\\n  ${file}")
    endif ()
endforeach ()
file(WRITE "${DEPFILE}" "${rule}\n")

# The words are little-endian in the file.
file(READ "${spirv}" bytes HEX)
string(REGEX REPLACE "(..)(..)(..)(..)" "0x\\4\\3\\2\\1," words "${bytes}")
string(REPEAT "0x........," 10 line)
string(REGEX REPLACE "(${line})" "\\1\n    " words "${words}")
file(WRITE "${HEADER}" "// Generated from ${SOURCE}. Do not edit.\n#pragma once\n\n#include <cstdint>\n\nnamespace GxVk::Shaders {\n\ninline constexpr uint32_t ${NAME}[] = {\n    ${words}\n};\n\n} // namespace GxVk::Shaders\n")
file(REMOVE "${spirv}")
