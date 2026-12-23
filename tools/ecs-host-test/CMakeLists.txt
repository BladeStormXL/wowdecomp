# EcsHostTest: drives the world of entities and the extension host (game/ecs) as the client does, without the game. It
# compiles the sources of the library and flecs itself, with the assertions of flecs and their text, so that
# -DECS_HOST_TEST_SANITIZE=ON can check them for bad addresses and undefined behaviour. probe.dll uses every function
# of the table rightly and wrongly; sample.dll is the sample of the interface, loaded and unloaded 200 times.
#
#   cmake --build <dir> --target EcsHostTest && <dir>/bin/ecs-host-test/EcsHostTest.exe
option(ECS_HOST_TEST_SANITIZE "Build EcsHostTest with the address and undefined behaviour checks" OFF)

set(ECS_HOST_TEST_OUTPUT ${CMAKE_BINARY_DIR}/bin/ecs-host-test)
file(GLOB ECS_HOST_TEST_ECS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/game/ecs/*.cpp")

add_executable(EcsHostTest EXCLUDE_FROM_ALL
    EcsHostTest.cpp
    ${ECS_HOST_TEST_ECS}
    ${CMAKE_SOURCE_DIR}/third-party/flecs/flecs.c
)

target_include_directories(EcsHostTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/third-party/flecs
)

target_compile_definitions(EcsHostTest
    PRIVATE
        FLECS_CUSTOM_BUILD
        FLECS_SYSTEM
        FLECS_QUERY_PLANS
        FLECS_OS_API_IMPL
        FLECS_NDEBUG
        FLECS_KEEP_ASSERT
        FLECS_LOG
        FLECS_NO_REST
        FLECS_NO_HTTP
)

set_source_files_properties(${CMAKE_SOURCE_DIR}/third-party/flecs/flecs.c PROPERTIES COMPILE_OPTIONS "-w")

target_link_libraries(EcsHostTest
    PRIVATE
        dbghelp
        psapi
)

if (ECS_HOST_TEST_SANITIZE)
    target_compile_options(EcsHostTest PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -fno-lto -g)
    target_link_options(EcsHostTest PRIVATE -fsanitize=address,undefined -fno-lto)
endif ()

add_library(EcsProbe MODULE EXCLUDE_FROM_ALL probe.c)
add_library(EcsSample MODULE EXCLUDE_FROM_ALL sample.c)

target_include_directories(EcsProbe PRIVATE ${CMAKE_SOURCE_DIR})
target_include_directories(EcsSample PRIVATE ${CMAKE_SOURCE_DIR}/game/ecs)

set_target_properties(EcsProbe PROPERTIES PREFIX "" OUTPUT_NAME probe)
set_target_properties(EcsSample PROPERTIES PREFIX "" OUTPUT_NAME sample)
set_target_properties(EcsHostTest EcsProbe EcsSample PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${ECS_HOST_TEST_OUTPUT}
    LIBRARY_OUTPUT_DIRECTORY ${ECS_HOST_TEST_OUTPUT}
)

add_dependencies(EcsHostTest EcsProbe EcsSample)
