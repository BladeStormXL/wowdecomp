# Run after the link of ScriptedWorld: cmake -DEXE=<program> -DOBJDUMP=<objdump> -DWRAPPED=<a,b> -P CheckImports.cmake
#
# Reads the imports of the program. A function of a library of the network, or one that starts a program or opens a
# document, must be either harmless by itself or wrapped by Network.cpp (WRAPPED). Any other one is a way out of the
# computer that nobody closed: the program is deleted and the build fails.

# Harmless without the wrapped ones: nothing here reaches another computer unless a wrapped function allowed it first.
set(HARMLESS
    WSACancelAsyncRequest WSACleanup WSACloseEvent WSACreateEvent WSAEnumNetworkEvents WSAEventSelect WSAGetLastError
    WSASetLastError WSAStartup WSAPoll __WSAFDIsSet accept closesocket freeaddrinfo gethostname getpeername getsockname
    getsockopt htonl htons inet_addr inet_ntoa inet_ntop inet_pton ioctlsocket ntohl ntohs recv recvfrom select send
    setsockopt shutdown socket
    HttpOpenRequestA HttpQueryInfoA InternetCloseHandle InternetCrackUrlA InternetReadFileExA InternetSetCookieA
    InternetSetOptionA InternetSetStatusCallback InternetSetStatusCallbackA
)

string(REPLACE "," ";" WRAPPED "${WRAPPED}")

set(NETWORK_LIBRARIES "^(ws2_32|wsock32|mswsock|wininet|winhttp|urlmon|dnsapi|iphlpapi|rasapi32|netapi32|websocket|httpapi|wldap32|mpr|rpcrt4|bitsperf|webio|msxml[0-9]*)\\.dll$")
set(PROGRAM_STARTERS "^(ShellExecute.*|CreateProcess.*|WinExec|URLDownloadToFile.*|URLOpen.*)$")

execute_process(COMMAND "${OBJDUMP}" -p "${EXE}" OUTPUT_VARIABLE dump RESULT_VARIABLE result)

if (NOT result EQUAL 0)
    file(REMOVE "${EXE}")
    message(FATAL_ERROR "ScriptedWorld: the imports of ${EXE} cannot be read")
endif ()

string(REPLACE ";" "," dump "${dump}")
string(REGEX REPLACE "\r?\n" ";" lines "${dump}")
set(library "")
set(libraries 0)
set(unknown "")

foreach (line IN LISTS lines)
    if (line MATCHES "DLL Name: (.+)$")
        string(TOLOWER "${CMAKE_MATCH_1}" library)
        string(STRIP "${library}" library)
        math(EXPR libraries "${libraries} + 1")
    elseif (library AND line MATCHES "^ +[0-9]+ +([A-Za-z_][A-Za-z0-9_@?$]*) *$")
        set(name "${CMAKE_MATCH_1}")

        if (library MATCHES "${NETWORK_LIBRARIES}" OR name MATCHES "${PROGRAM_STARTERS}")
            if (NOT name IN_LIST HARMLESS AND NOT name IN_LIST WRAPPED)
                list(APPEND unknown "${library}:${name}")
            endif ()
        endif ()
    elseif (line MATCHES "^ *$")
        set(library "")
    endif ()
endforeach ()

if (libraries EQUAL 0)
    file(REMOVE "${EXE}")
    message(FATAL_ERROR "ScriptedWorld: no import was found in ${EXE}: the check cannot say anything")
endif ()

if (unknown)
    file(REMOVE "${EXE}")
    message(FATAL_ERROR "ScriptedWorld: ways out of the computer that are not closed: ${unknown}. Wrap each one in tools/scripted-world/Network.cpp and name it in CMakeLists.txt, or list it as harmless in CheckImports.cmake.")
endif ()

message(STATUS "ScriptedWorld: the imports of ${libraries} libraries were read, every way out is closed")
