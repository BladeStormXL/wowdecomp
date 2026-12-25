# ScriptedWorld64: the client itself, with a scripted server in place of its connection. It enters a world, receives
# made-up packets through its real handlers, leaves, and gives a verdict, with no server and no person. Off by default
# (WOWDECOMP_SCRIPTED_WORLD); no source file of the client knows it.
file(GLOB PRIVATE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

# Scene files kept in another folder: -DSCRIPTED_WORLD_EXTRA_SCENES=<file.cpp>[;<file.cpp>...]. Each one enters its scenes
# with a SceneEntry and includes tools/scripted-world/ScriptedWorld.h.
set(SCRIPTED_WORLD_EXTRA_SCENES "" CACHE STRING "Scene files of ScriptedWorld kept outside the repository")

add_executable(ScriptedWorld WIN32 ${PRIVATE_SOURCES} ${SCRIPTED_WORLD_EXTRA_SCENES})

set_target_properties(ScriptedWorld PROPERTIES
    OUTPUT_NAME ScriptedWorld64
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/Win
)

# The linker's --wrap sends these to the files of the tool: the three functions of the connection that touch a socket,
# the clock, the start of the glue (where the tool's frame handler is registered), the client's main (the exit code)
# the error display (an assertion is logged, with no message box), the entry of a message handler (Handlers.cpp), the
# two passes over the name plates (PlateScenes.cpp, which times them), the end of all objects (PlateScenes.cpp too), and
# the sounds and the texts over heads that are asked for (RareScenes.cpp, which writes them down).
target_link_options(ScriptedWorld PRIVATE
    "-Wl,--entry=start"
    "-Wl,--wrap=_ZN13WowConnection7ConnectEPKcti"
    "-Wl,--wrap=_ZN13WowConnection10SendPacketEP10CDataStorei"
    "-Wl,--wrap=_ZN13WowConnection10DisconnectEv"
    "-Wl,--wrap=_Z16OsGetAsyncTimeMsv"
    "-Wl,--wrap=_ZN8CGlueMgr10InitializeEv"
    "-Wl,--wrap=_Z10CommonMainv"
    "-Wl,--wrap=_Z16SErrDisplayErrorjPKciS0_ijj"
    "-Wl,--wrap=_ZN9NetClient17SetMessageHandlerE10NETMESSAGEPFiPvS0_jP10CDataStoreES1_"
    "-Wl,--wrap=_ZN8CGUnit_C11PostAnimateEP12CGWorldFrame"
    "-Wl,--wrap=_ZN8CGUnit_C24UnitNameplatesRepositionEP12CGWorldFrame"
    "-Wl,--wrap=_Z17ClntObjMgrDestroyv"
    "-Wl,--wrap=_ZN3SI212PlaySoundKitEiPK8C3VectorP14SI2SoundHandleP21SE2SoundKitPropertiesjPjii"
    "-Wl,--wrap=_ZN3SI211PlayUISoundEi"
    "-Wl,--wrap=_ZN3SI212PlayHitSoundEPK17CGUnitVirtualItemiiPK8C3Vectori"
    "-Wl,--wrap=_ZN3SI215PlayMissedSoundEbPK8C3Vectori"
    "-Wl,--wrap=_ZN3SI221PlayWeaponSwooshSoundE22WEAPONSWING_SOUNDTYPESiPK8C3Vectorii"
    "-Wl,--wrap=_Z20PlayerNameCreateTextP14PLAYERNAMEDESCjPKcPK9CImVectorPKi"
)

target_link_libraries(ScriptedWorld
    PRIVATE
        WowClientMain
        dbghelp
)

# The ways out of the computer (Network.cpp). The function of the client that opens an address, then the functions
# of the system that would reach another computer or start a program, by their name and by the name of
# their import.
target_link_options(ScriptedWorld PRIVATE
    "-Wl,--wrap=_Z11OsLaunchURLPKc"
)
set(SCRIPTED_WORLD_WRAPPED_IMPORTS
    connect sendto bind listen gethostbyname WSAAsyncGetHostByName
    InternetOpenA InternetConnectA HttpSendRequestA
    ShellExecuteA CreateProcessA CreateProcessW
)
if (WOWDECOMP_PROFILING)
    list(APPEND SCRIPTED_WORLD_WRAPPED_IMPORTS getaddrinfo)
endif ()
foreach (name IN LISTS SCRIPTED_WORLD_WRAPPED_IMPORTS)
    target_link_options(ScriptedWorld PRIVATE "-Wl,--wrap=${name}" "-Wl,--wrap=__imp_${name}")
endforeach ()

# After the link: an import that is a way out and is not in the list above fails the build.
list(JOIN SCRIPTED_WORLD_WRAPPED_IMPORTS "," SCRIPTED_WORLD_WRAPPED_ARGUMENT)
add_custom_command(TARGET ScriptedWorld POST_BUILD
    COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:ScriptedWorld>" "-DOBJDUMP=${CMAKE_OBJDUMP}" "-DWRAPPED=${SCRIPTED_WORLD_WRAPPED_ARGUMENT}" -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckImports.cmake
    VERBATIM
)

if (WOWCLIENT_CRASH_LOG)
    target_link_libraries(ScriptedWorld PRIVATE CrashLog)
endif ()

# The names of the opcodes, for the logs: taken from the client's own list.
file(STRINGS ${CMAKE_SOURCE_DIR}/game/network/Types.h OPCODE_LINES REGEX "^    [A-Z]*MSG_[A-Z0-9_]+ = ")
set(OPCODE_TABLE "")
foreach (line IN LISTS OPCODE_LINES)
    string(REGEX REPLACE "^ +([A-Z0-9_]+) = .*$" "\\1" name "${line}")
    string(APPEND OPCODE_TABLE "    { ${name}, \"${name}\" },\n")
endforeach ()
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/include/tools/scripted-world/OpcodeNames.h CONTENT
"#include \"game/network/Types.h\"\n\nstruct OpcodeNameEntry {\n    uint32_t value;\n    const char* name;\n};\n\nstatic const OpcodeNameEntry s_opcodeNames[] = {\n${OPCODE_TABLE}};\n" @ONLY)
target_include_directories(ScriptedWorld PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/include)

# run.sh plays the program through the launcher built next to it.
add_dependencies(ScriptedWorld HiddenRun)
