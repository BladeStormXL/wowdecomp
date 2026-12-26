# ExtTablesTest: drives the tables of game/extensions/ext_tables.h without the game, with the script engine, the Lua
# and the network client of the client itself. tables_probe.dll is the extension host DLL it loads; the same DLL,
# renamed WarcraftXL64.dll next to the client, checks the tables in the real client (see glue-check.sh). Neither is
# ever shipped.
#
#   cmake --build <dir> --target ExtTablesTest && <dir>/bin/ext-tables-test/ExtTablesTest.exe
set(EXT_TABLES_TEST_OUTPUT ${CMAKE_BINARY_DIR}/bin/ext-tables-test)

add_executable(ExtTablesTest EXCLUDE_FROM_ALL
    ExtTablesTest.cpp
    EmoteCases.cpp
    LooksCases.cpp
    ProgressCases.cpp
    ShaderCases.cpp
    XmlCases.cpp
    # The files the cases of the emotes read are made in code.
    ${CMAKE_SOURCE_DIR}/tools/formats-test/Built.cpp
    $<TARGET_OBJECTS:WowClientMain>
    # The icon of the client, which its windows load.
    ${CMAKE_SOURCE_DIR}/resources/warcraftxl.rc
)

target_include_directories(ExtTablesTest PRIVATE ${CMAKE_SOURCE_DIR})
# The whole client is linked in, its start left unused: the network client and the script engine do not link apart.
target_link_libraries(ExtTablesTest PRIVATE $<TARGET_PROPERTY:WowClientMain,INTERFACE_LINK_LIBRARIES>)

add_library(ExtTablesProbe MODULE EXCLUDE_FROM_ALL tables_probe.c)
# The probe sees the public headers alone, as an extension host out of this tree does, and is plain C99.
target_include_directories(ExtTablesProbe PRIVATE ${CMAKE_SOURCE_DIR}/game/ecs ${CMAKE_SOURCE_DIR}/game/extensions)
set_target_properties(ExtTablesProbe PROPERTIES PREFIX "" OUTPUT_NAME tables_probe C_STANDARD 99 C_EXTENSIONS OFF)
target_compile_options(ExtTablesProbe PRIVATE -Wall -Wextra -pedantic)

# The small extension host of ExtHostTest that gives a character its choices, over the table of the client.
add_library(ExtTablesLooks MODULE EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/tools/ext-host-test/host_looks.c)
target_include_directories(ExtTablesLooks PRIVATE ${CMAKE_SOURCE_DIR}/game/ecs ${CMAKE_SOURCE_DIR}/game/extensions)
set_target_properties(ExtTablesLooks PROPERTIES PREFIX "" OUTPUT_NAME host_looks C_STANDARD 99 C_EXTENSIONS OFF)
target_compile_options(ExtTablesLooks PRIVATE -Wall -Wextra -pedantic)

set_target_properties(ExtTablesTest ExtTablesProbe ExtTablesLooks PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${EXT_TABLES_TEST_OUTPUT}
    LIBRARY_OUTPUT_DIRECTORY ${EXT_TABLES_TEST_OUTPUT}
)

add_dependencies(ExtTablesTest ExtTablesProbe ExtTablesLooks)

# The client imports its video decoder: the test needs it beside itself to start.
add_custom_command(TARGET ExtTablesTest POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:XvidDecoder> ${EXT_TABLES_TEST_OUTPUT}
)
add_dependencies(ExtTablesTest XvidDecoder)
target_link_options(ExtTablesTest PRIVATE -municode)

# The same probe as C++ and as C11: the headers must hold in each.
add_library(ExtTablesProbeCxx MODULE EXCLUDE_FROM_ALL tables_probe_cxx.cpp)
add_library(ExtTablesProbeC11 MODULE EXCLUDE_FROM_ALL tables_probe.c)
target_include_directories(ExtTablesProbeCxx PRIVATE ${CMAKE_SOURCE_DIR}/game/ecs ${CMAKE_SOURCE_DIR}/game/extensions)
target_include_directories(ExtTablesProbeC11 PRIVATE ${CMAKE_SOURCE_DIR}/game/ecs ${CMAKE_SOURCE_DIR}/game/extensions)
set_target_properties(ExtTablesProbeC11 PROPERTIES C_STANDARD 11 C_EXTENSIONS OFF)
target_compile_options(ExtTablesProbeCxx PRIVATE -Wall -Wextra -pedantic)
target_compile_options(ExtTablesProbeC11 PRIVATE -Wall -Wextra -pedantic)
set_target_properties(ExtTablesProbeCxx ExtTablesProbeC11 PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY ${EXT_TABLES_TEST_OUTPUT}/other
)
add_dependencies(ExtTablesTest ExtTablesProbeCxx ExtTablesProbeC11)
