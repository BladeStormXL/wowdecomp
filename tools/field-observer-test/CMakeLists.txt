# Checks the sorted tables of field observers against the lists of handlers they replace: "ninja FieldObserverTest", then
# "FieldObserverTest fuzz <rounds> <seed>". The tables are compiled here rather than taken from the game library, which
# needs the whole client.
add_executable(FieldObserverTest EXCLUDE_FROM_ALL
    FieldObserverTest.cpp
    ${CMAKE_SOURCE_DIR}/game/entities/manager/FieldObservers.cpp
)

target_include_directories(FieldObserverTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_compile_features(FieldObserverTest PRIVATE cxx_std_17)
