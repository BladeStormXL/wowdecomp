# ExtHostTest: drives the loading of the extension host DLL (game/ecs/ExtensionHost.cpp) as the client does, without the
# game. It compiles the sources of the library and flecs itself. Its DLLs are never shipped: host_sample.dll is the sample
# of the interface, host_looks.dll is one that gives a character its choices with the table "looks", here one of the test,
# host_probe.dll uses every function of the table, refuses to start or faults on demand,
# host_no_export.dll has no ext_host_start and host_needs.dll imports from a DLL that is not found.
#
#   cmake --build <dir> --target ExtHostTest && <dir>/bin/ext-host-test/ExtHostTest.exe
set(EXT_HOST_TEST_OUTPUT ${CMAKE_BINARY_DIR}/bin/ext-host-test)
file(GLOB EXT_HOST_TEST_ECS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/game/ecs/*.cpp")

add_executable(ExtHostTest EXCLUDE_FROM_ALL
    ExtHostTest.cpp
    ${EXT_HOST_TEST_ECS}
    ${CMAKE_SOURCE_DIR}/third-party/flecs/flecs.c
)

target_include_directories(ExtHostTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/third-party/flecs
)

target_compile_definitions(ExtHostTest
    PRIVATE
        FLECS_CUSTOM_BUILD
        FLECS_SYSTEM
        FLECS_QUERY_PLANS
        FLECS_OS_API_IMPL
        FLECS_NDEBUG
        FLECS_KEEP_ASSERT
        FLECS_NO_REST
        FLECS_NO_HTTP
)

set_source_files_properties(${CMAKE_SOURCE_DIR}/third-party/flecs/flecs.c PROPERTIES COMPILE_OPTIONS "-w")

target_link_libraries(ExtHostTest
    PRIVATE
        dbghelp
)

# The option of EcsHostTest: the address and undefined behaviour checks, for the program and not for its DLLs.
if (ECS_HOST_TEST_SANITIZE)
    target_compile_options(ExtHostTest PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -fno-lto -g)
    target_link_options(ExtHostTest PRIVATE -fsanitize=address,undefined -fno-lto)
endif ()

add_library(ExtHostSample MODULE EXCLUDE_FROM_ALL host_sample.c)
add_library(ExtHostLooks MODULE EXCLUDE_FROM_ALL host_looks.c)
add_library(ExtHostProbe MODULE EXCLUDE_FROM_ALL host_probe.c)
add_library(ExtHostNoExport MODULE EXCLUDE_FROM_ALL host_other.c)
add_library(ExtHostNeeds MODULE EXCLUDE_FROM_ALL host_other.c)
add_library(ExtHostGone SHARED EXCLUDE_FROM_ALL host_gone.c)

# The sample sees the two headers alone, as an extension host out of this tree does.
target_include_directories(ExtHostSample PRIVATE ${CMAKE_SOURCE_DIR}/game/ecs)
target_include_directories(ExtHostLooks PRIVATE ${CMAKE_SOURCE_DIR}/game/ecs ${CMAKE_SOURCE_DIR}/game/extensions)
target_include_directories(ExtHostProbe PRIVATE ${CMAKE_SOURCE_DIR})
target_include_directories(ExtHostNoExport PRIVATE ${CMAKE_SOURCE_DIR})
target_include_directories(ExtHostNeeds PRIVATE ${CMAKE_SOURCE_DIR})
target_compile_definitions(ExtHostNeeds PRIVATE HOST_NEEDS)
target_link_libraries(ExtHostNeeds PRIVATE ExtHostGone)

set_target_properties(ExtHostSample PROPERTIES PREFIX "" OUTPUT_NAME host_sample)
set_target_properties(ExtHostLooks PROPERTIES PREFIX "" OUTPUT_NAME host_looks C_STANDARD 99 C_EXTENSIONS OFF)
set_target_properties(ExtHostProbe PROPERTIES PREFIX "" OUTPUT_NAME host_probe)
set_target_properties(ExtHostNoExport PROPERTIES PREFIX "" OUTPUT_NAME host_no_export)
set_target_properties(ExtHostNeeds PROPERTIES PREFIX "" OUTPUT_NAME host_needs)
set_target_properties(ExtHostTest ExtHostSample ExtHostLooks ExtHostProbe ExtHostNoExport ExtHostNeeds PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${EXT_HOST_TEST_OUTPUT}
    LIBRARY_OUTPUT_DIRECTORY ${EXT_HOST_TEST_OUTPUT}
)
# Beside, where the search for the imports of host_needs.dll never goes.
set_target_properties(ExtHostGone PROPERTIES
    PREFIX ""
    OUTPUT_NAME host_gone
    RUNTIME_OUTPUT_DIRECTORY ${EXT_HOST_TEST_OUTPUT}/gone
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

add_dependencies(ExtHostTest ExtHostSample ExtHostLooks ExtHostProbe ExtHostNoExport ExtHostNeeds)
